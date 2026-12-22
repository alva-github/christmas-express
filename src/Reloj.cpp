#include "Reloj.h"

#include <Wire.h>
#include <RTClib.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <atomic>
#include <time.h>

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#else
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
#endif

namespace
{
constexpr int RTC_SDA = 8;
constexpr int RTC_SCL = 9;
// Hora local de España peninsular. El RTC sigue guardando hora local,
// igual que antes; el cambio horario se aplica en cada sincronización NTP.
constexpr char ZONA_HORARIA[] = "CET-1CEST,M3.5.0/2,M10.5.0/3";
constexpr uint32_t LIMITE_WIFI_MS = 15000;
constexpr uint32_t LIMITE_NTP_MS = 12000;
constexpr uint32_t REINTENTO_NTP_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t REPASO_NTP_MS = 60UL * 60UL * 1000UL;

std::atomic<bool> horaNtpRecibida{false};
std::atomic<unsigned> motivoDesconexionWifi{0};
std::atomic<bool> wifiLlegoAAsociarse{false};

void registrarEventoWifi(WiFiEvent_t evento, WiFiEventInfo_t datos)
{
  if (evento == ARDUINO_EVENT_WIFI_STA_CONNECTED)
    wifiLlegoAAsociarse.store(true, std::memory_order_relaxed);
  else if (evento == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
    motivoDesconexionWifi.store(datos.wifi_sta_disconnected.reason, std::memory_order_relaxed);
}

void notificarHoraNtp(struct timeval *)
{
  // Esta llamada llega en otra tarea. El RTC solo se toca desde loop().
  horaNtpRecibida.store(true, std::memory_order_relaxed);
}

void mostrarHoraRTC(const DateTime &fecha, const char *prefijo = "[RTC]")
{
  Serial.printf("%s %02d/%02d/%04d - %02d:%02d:%02d\n", prefijo, fecha.day(), fecha.month(), fecha.year(),
                fecha.hour(), fecha.minute(), fecha.second());
}
} // namespace

void Reloj::iniciar()
{
  Wire.begin(RTC_SDA, RTC_SCL);
  rtcDisponible = rtc.begin();
  if (!rtcDisponible)
  {
    Serial.println("ERROR: RTC no detectado");
    return;
  }

  Serial.println("RTC DS3231M OK");
  const DateTime fecha = rtc.now();
  rtcHoraValida = !rtc.lostPower() && fecha.isValid();
  rtcAlArrancar = fecha;
  rtcValidoAlArrancar = rtcHoraValida;
  if (rtcHoraValida)
    mostrarHoraRTC(fecha);
  else
    Serial.println("[RTC] Hora no válida; los avisos horarios esperan a NTP.");

  if (WIFI_SSID[0] == '\0')
    Serial.println("[NTP] Wi-Fi sin configurar: se mantiene el RTC.");
  else
    WiFi.onEvent(registrarEventoWifi);
}

void Reloj::finalizarIntentoNtp(bool correcto)
{
  if (estadoNtp == EstadoNtp::ConsultandoHora)
    esp_sntp_stop();
  WiFi.mode(WIFI_OFF);
  cambioEstadoNtp = millis();
  esperaEntreIntentosNtp = correcto ? REPASO_NTP_MS : REINTENTO_NTP_MS;
  estadoNtp = EstadoNtp::EnEspera;
}

void Reloj::actualizarNtp()
{
  if (!rtcDisponible || WIFI_SSID[0] == '\0')
    return;

  const uint32_t ahora = millis();
  switch (estadoNtp)
  {
  case EstadoNtp::EnEspera:
    if (ahora - cambioEstadoNtp < esperaEntreIntentosNtp)
      return;

    motivoDesconexionWifi.store(0, std::memory_order_relaxed);
    wifiLlegoAAsociarse.store(false, std::memory_order_relaxed);
    Serial.println("[NTP] Conectando al Wi-Fi...");
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    cambioEstadoNtp = ahora;
    estadoNtp = EstadoNtp::ConectandoWifi;
    return;

  case EstadoNtp::ConectandoWifi:
    if (WiFi.status() == WL_CONNECTED)
    {
      horaNtpRecibida.store(false, std::memory_order_relaxed);
      esp_sntp_set_time_sync_notification_cb(notificarHoraNtp);
      Serial.println("[NTP] Wi-Fi conectado; consultando la hora.");
      configTzTime(ZONA_HORARIA, "pool.ntp.org", "time.cloudflare.com");
      cambioEstadoNtp = ahora;
      estadoNtp = EstadoNtp::ConsultandoHora;
    }
    else if (ahora - cambioEstadoNtp >= LIMITE_WIFI_MS)
    {
      Serial.printf("[NTP] Wi-Fi no disponible; asociado=%s, estado=%d, motivo=%u. RTC sin cambios.\n",
                    wifiLlegoAAsociarse.load(std::memory_order_relaxed) ? "si" : "no",
                    static_cast<int>(WiFi.status()), motivoDesconexionWifi.load(std::memory_order_relaxed));
      finalizarIntentoNtp(false);
    }
    return;

  case EstadoNtp::ConsultandoHora:
    if (horaNtpRecibida.exchange(false, std::memory_order_relaxed))
    {
      const time_t instante = time(nullptr);
      struct tm local = {};
      if (localtime_r(&instante, &local) != nullptr && local.tm_year >= (2026 - 1900) &&
          local.tm_year <= (2099 - 1900))
      {
        const DateTime nueva(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                             local.tm_min, local.tm_sec);
        const DateTime anterior = rtc.now();
        const int64_t desfase = nueva.unixtime() - static_cast<int64_t>(anterior.unixtime());
        if (mostrarPruebaPila)
        {
          mostrarPruebaPila = false;
          if (rtcAlArrancar.isValid())
            mostrarHoraRTC(rtcAlArrancar, "[PILA] RTC al arrancar:");
          const bool lecturaComparable = rtcValidoAlArrancar && anterior.isValid() && !rtc.lostPower();
          if (lecturaComparable)
          {
            mostrarHoraRTC(anterior, "[PILA] RTC antes del ajuste:");
            mostrarHoraRTC(nueva, "[PILA] Hora NTP:");
            Serial.printf("[PILA] Diferencia NTP menos RTC: %lld s.\n", static_cast<long long>(desfase));
          }
          else
            Serial.println("[PILA] RTC sin hora válida o con parada detectada al arrancar.");
        }
        if (!rtcHoraValida || !anterior.isValid() || desfase < -2 || desfase > 2)
          rtc.adjust(nueva);

        const DateTime comprobada = rtc.now();
        const int64_t diferencia = comprobada.unixtime() - static_cast<int64_t>(nueva.unixtime());
        rtcHoraValida = comprobada.isValid() && !rtc.lostPower();
        const bool correcto = rtcHoraValida && diferencia >= -2 && diferencia <= 2;
        Serial.println(correcto ? "[NTP] RTC sincronizado."
                                : "[NTP] No se pudo verificar el ajuste del RTC.");
        if (correcto)
          mostrarHoraRTC(comprobada);
        finalizarIntentoNtp(correcto);
        return;
      }
    }

    if (ahora - cambioEstadoNtp >= LIMITE_NTP_MS)
    {
      Serial.println("[NTP] Sin respuesta válida; no se cambia el RTC.");
      finalizarIntentoNtp(false);
    }
    return;
  }
}

uint32_t Reloj::minutoActual()
{
  return rtcDisponible ? rtc.now().unixtime() / 60 : UINT32_MAX;
}

bool Reloj::leer(DateTime &fecha)
{
  actualizarNtp();
  if (!rtcDisponible || !rtcHoraValida)
  {
    return false;
  }

  uint32_t ahora = millis();

  if (ahora - ultimaLecturaRTC < INTERVALO_RTC)
  {
    return false;
  }

  ultimaLecturaRTC = ahora;

  fecha = rtc.now();
  mostrarHoraRTC(fecha);
  return true;
}
