
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <ESP_I2S.h>
#include <esp_system.h>
#include <cstring>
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

// ========================================
// CONFIGURACIÓN DE PINES
// ========================================

// Tarjeta microSD
#define SD_CS 10
#define SD_MOSI 11
#define SD_SCK 12
#define SD_MISO 13

// Amplificador MAX98357A
#define I2S_BCLK 15
#define I2S_LRC 16
#define I2S_DOUT 17

// Iluminación
#define FAROLA_PIN 4
#define CHIMENEA_PIN 5
#define FARO_PIN 6
#define PULSADOR_PIN 7
// Reloj RTC DS3231M
#define RTC_SDA 8
#define RTC_SCL 9

RTC_DS3231 rtc;

bool rtcDisponible = false;
bool rtcHoraValida = false;
DateTime rtcAlArrancar;
bool rtcValidoAlArrancar = false;
bool mostrarPruebaPila = true;

uint32_t ultimaLecturaRTC = 0;
const uint32_t INTERVALO_RTC = 1000;

// ========================================
// CONFIGURACIÓN GENERAL
// ========================================

const bool MODO_DIAGNOSTICO = false;
const uint32_t PAUSA_DIAGNOSTICO = 2000;

int indiceDiagnostico = 0;
uint32_t ultimaPrueba = 0;

const bool PRUEBA_AL_ARRANCAR = true;
const float volumenHorario = 1.0f;
bool silencioManual = false;
bool pruebaActiva = false;
bool habitualPendiente = false;
uint32_t ultimoEvento = UINT32_MAX;
bool botonLectura = HIGH;
bool botonEstable = HIGH;
uint32_t ultimoCambioBoton = 0;
constexpr uint32_t ANTIRREBOTE_MS = 50;
constexpr uint32_t VENTANA_CLICS_MS = 400;
constexpr uint32_t PULSACION_LARGA_MS = 2000;
uint32_t inicioPulsacion = 0;
uint32_t ultimoClic = 0;
uint8_t numeroClics = 0;
bool pulsacionLargaDetectada = false;

// Estados independientes del reloj y de la iluminación.
enum class Modo
{
  Normal,
  Concurso,
  Chistes
};
enum class Fase
{
  EsperaRonda,
  Presentacion,
  Fragmento,
  Respuesta,
  Premio,
  Chiste,
  FinRonda
};
Modo modo = Modo::Normal;
Fase fase = Fase::EsperaRonda;
constexpr uint8_t TOTAL_CANCIONES = 15;
constexpr uint8_t TOTAL_CHISTES = 9;
constexpr uint32_t INTERVALO_RONDA_MS = 4UL * 60UL * 1000UL;
constexpr uint32_t TIEMPO_RESPUESTA_MS = 30UL * 1000UL;

uint8_t ordenPrincipal[TOTAL_CANCIONES];
uint8_t ordenEntradas[TOTAL_CANCIONES];
uint8_t ordenPremios[TOTAL_CANCIONES];
uint8_t ronda = 0;
uint32_t siguienteRonda = 0;
uint32_t momentoRespuesta = 0;
bool fragmentoEnCurso = false;
bool audioProgramado = false;
uint32_t inicioSilencio = 0;
uint32_t ultimoMinutoEspecial = UINT32_MAX;

struct AvisoEspecial
{
  uint8_t mes, dia, hora, minuto;
  const char *ruta;
};

// El nombre del archivo de Inocentes se conserva: solo cambia su horario.
const AvisoEspecial avisosEspeciales[] = {
    {12, 24, 22, 0, "/audio/special/nochebuena_2200.wav"},
    {12, 25, 0, 0, "/audio/special/navidad_0000.wav"},
    {12, 25, 9, 0, "/audio/special/navidad_0900.wav"},
    {12, 28, 15, 0, "/audio/special/inocentes_1200.wav"},
    {12, 31, 23, 55, "/audio/special/fin_de_ano_2355.wav"},
    {12, 31, 23, 59, "/audio/special/fin_de_ano_2359.wav"},
    {1, 1, 0, 0, "/audio/special/ano_nuevo_0000.wav"},
    {1, 5, 18, 0, "/audio/special/reyes_1800.wav"},
    {1, 5, 22, 0, "/audio/special/reyes_2200.wav"},
    {1, 6, 9, 0, "/audio/special/reyes_0900.wav"}};

uint32_t ultimoDiaAvisoEspecial[sizeof(avisosEspeciales) / sizeof(avisosEspeciales[0])] = {};

struct AvisoPendiente
{
  char ruta[80];
  bool especial;
  bool hora;
};
constexpr uint8_t MAX_AVISOS = 16;
AvisoPendiente colaAvisos[MAX_AVISOS];
uint8_t totalAvisos = 0;

struct PerfilAudio
{
  uint32_t fadeInMs;
  uint32_t fadeOutMs;
  float volumen;
};

const PerfilAudio PERFIL_TREN = {6000, 12000, 0.50f};
const PerfilAudio PERFIL_MUSICA = {2000, 3000, 0.50f};
const PerfilAudio PERFIL_AMBIENTE = {1000, 3000, 0.50f};
const PerfilAudio PERFIL_LOCUCION = {0, 0, 1.0f};
const PerfilAudio PERFIL_JINGLES = {2000, 3000, 0.85f};
const PerfilAudio PERFIL_NOEL = {0, 0, 0.50f};
// Fragmentos cortos: sin fundidos largos que oculten las pistas.
const PerfilAudio PERFIL_CONCURSO = {0, 1500, 0.50f};

PerfilAudio perfilActual = PERFIL_TREN;

PerfilAudio seleccionarPerfil(const char *ruta)
{
  if (strncmp(ruta, "/audio/concurso/canciones/", sizeof("/audio/concurso/canciones/") - 1) == 0)
    return PERFIL_CONCURSO;
  if (strncmp(ruta, "/audio/concurso/", sizeof("/audio/concurso/") - 1) == 0 ||
      strncmp(ruta, "/audio/special/", sizeof("/audio/special/") - 1) == 0)
    return PERFIL_LOCUCION;
  if (strcmp(ruta, "/audio/announcements/noel.wav") == 0)
    return PERFIL_NOEL;
  if (strncmp(ruta, "/audio/clock/", sizeof("/audio/clock/") - 1) == 0 ||
      strncmp(ruta, "/audio/announcements/", sizeof("/audio/announcements/") - 1) == 0)
    return PERFIL_LOCUCION;
  if (strncmp(ruta, "/audio/music/", sizeof("/audio/music/") - 1) == 0)
    return PERFIL_MUSICA;
  if (strncmp(ruta, "/audio/ambient/", sizeof("/audio/ambient/") - 1) == 0)
    return PERFIL_AMBIENTE;
  if (strcmp(ruta, "/audio/music/jingles_bells.wav") == 0)
    return PERFIL_JINGLES;
  return PERFIL_TREN;
}

const uint32_t SAMPLE_RATE = 44100;

// ========================================
// LISTADO DE ARCHIVOS DE AUDIO
// ========================================

const char *audioPaths[] = {

    // Sonidos ferroviarios
    "/audio/trains/locomotive.wav",
    "/audio/trains/trenmarcha.wav",

    // Locuciones
    "/audio/announcements/noel.wav",

    // Ambiente ferroviario
    "/audio/ambient/colmenar_viejo_corto.wav",

    // Música navideña
    "/audio/music/merry christmas.wav",
    "/audio/music/jingles_bells.wav"};

const int TOTAL_AUDIOS =
    sizeof(audioPaths) / sizeof(audioPaths[0]);

int ultimoAudio = -1;

// ========================================
// CONFIGURACIÓN ILUMINACIÓN
// ========================================

const uint32_t PWM_FREQ = 5000;
const uint8_t PWM_RESOLUTION = 8;

const uint8_t BRILLO_FAROLA = 255;

const uint8_t CHIMENEA_MIN = 30;
const uint8_t CHIMENEA_MAX = 220;

// ========================================
// OBJETOS Y VARIABLES DE ESTADO
// ========================================

I2SClass I2S;
File audioFile;

bool sistemaPreparado = false;
bool reproduciendo = false;

uint32_t ultimoParpadeo = 0;

uint32_t audioDataSize = 0;
uint32_t bytesReproducidos = 0;

uint32_t intervaloParpadeo = 60;

float gananciaActual = 0.0f;

int16_t audioBuffer[512];

// ========================================
// SELECCIÓN ALEATORIA
// ========================================

const char *seleccionarAudioAleatorio()
{

  int indice;

  do
  {
    indice = random(TOTAL_AUDIOS);
  } while (
      indice == ultimoAudio &&
      TOTAL_AUDIOS > 1);

  ultimoAudio = indice;

  return audioPaths[indice];
}

// ========================================
// LECTURA DE CABECERA WAV
// ========================================

uint16_t leerUInt16(File &file)
{

  uint8_t buffer[2];

  if (file.read(buffer, 2) != 2)
  {
    return 0;
  }

  return (uint16_t)buffer[0] |
         ((uint16_t)buffer[1] << 8);
}

uint32_t leerUInt32(File &file)
{

  uint8_t buffer[4];

  if (file.read(buffer, 4) != 4)
  {
    return 0;
  }

  return (uint32_t)buffer[0] |
         ((uint32_t)buffer[1] << 8) |
         ((uint32_t)buffer[2] << 16) |
         ((uint32_t)buffer[3] << 24);
}

bool localizarDatosWav(File &file)
{

  char id[4];

  if (file.read((uint8_t *)id, 4) != 4 ||
      memcmp(id, "RIFF", 4) != 0)
  {
    return false;
  }

  file.seek(8);

  if (file.read((uint8_t *)id, 4) != 4 ||
      memcmp(id, "WAVE", 4) != 0)
  {
    return false;
  }

  bool formatoValido = false;

  while (file.available() >= 8)
  {

    if (file.read((uint8_t *)id, 4) != 4)
    {
      return false;
    }

    uint32_t chunkSize = leerUInt32(file);
    uint32_t inicioChunk = file.position();

    if (chunkSize > file.size() - inicioChunk)
    {
      return false;
    }

    if (memcmp(id, "fmt ", 4) == 0)
    {

      if (chunkSize < 16)
      {
        return false;
      }

      uint16_t formato = leerUInt16(file);
      uint16_t canales = leerUInt16(file);
      uint32_t frecuencia = leerUInt32(file);

      leerUInt32(file); // Byte rate
      leerUInt16(file); // Block align

      uint16_t bits = leerUInt16(file);

      formatoValido =
          formato == 1 &&
          canales == 1 &&
          frecuencia == SAMPLE_RATE &&
          bits == 16;

      if (!formatoValido)
      {

        Serial.println(
            "ERROR: Formato WAV incompatible");

        Serial.printf(
            "Formato: %u, canales: %u, "
            "frecuencia: %lu, bits: %u\n",
            formato,
            canales,
            (unsigned long)frecuencia,
            bits);

        return false;
      }
    }

    if (memcmp(id, "data", 4) == 0)
    {

      if (!formatoValido)
      {
        return false;
      }

      audioDataSize = chunkSize & ~1UL;

      return audioDataSize > 0;
    }

    uint32_t siguiente =
        inicioChunk + chunkSize + (chunkSize % 2);

    if (siguiente > file.size() ||
        !file.seek(siguiente))
    {
      return false;
    }
  }

  return false;
}

// ========================================
// EFECTO CHIMENEA TIPO VELA
// ========================================

void actualizarChimenea()
{

  if (!reproduciendo)
  {

    ledcWrite(CHIMENEA_PIN, 0);

    return;
  }

  uint32_t ahora = millis();

  if (ahora - ultimoParpadeo >= intervaloParpadeo)
  {

    ultimoParpadeo = ahora;

    intervaloParpadeo = random(25, 100);

    int brillo = random(
        CHIMENEA_MIN,
        CHIMENEA_MAX + 1);

    brillo = (int)(brillo * gananciaActual);

    ledcWrite(CHIMENEA_PIN, brillo);
  }
}

// ========================================
// INICIAR REPRODUCCIÓN
// ========================================

bool iniciarAudio(const char *ruta)
{

  Serial.println();
  Serial.println("================================");
  Serial.print("Reproduciendo: ");
  Serial.println(ruta);
  Serial.println("================================");

  audioFile = SD.open(ruta, FILE_READ);

  if (!audioFile)
  {

    Serial.println(
        "ERROR: No se puede abrir el archivo");

    return false;
  }

  if (!localizarDatosWav(audioFile))
  {

    Serial.println(
        "ERROR: WAV incompatible o sin datos");

    audioFile.close();

    return false;
  }

  perfilActual = seleccionarPerfil(ruta);
  Serial.printf("Perfil: entrada %lu ms, salida %lu ms, volumen %.0f%%\n",
                (unsigned long)perfilActual.fadeInMs,
                (unsigned long)perfilActual.fadeOutMs,
                perfilActual.volumen * 100.0f);

  bytesReproducidos = 0;
  gananciaActual = perfilActual.fadeInMs == 0 ? 1.0f : 0.0f;

  reproduciendo = true;

  Serial.println("Audio iniciado correctamente");

  return true;
}

// ========================================
// FINALIZAR REPRODUCCIÓN
// ========================================

void finalizarAudio()
{

  audioFile.close();

  // La espera comienza al terminar (o detener) el fragmento, no al iniciarlo.
  if (fragmentoEnCurso)
  {
    momentoRespuesta = millis();
    fragmentoEnCurso = false;
  }
  audioProgramado = false;
  reproduciendo = false;

  gananciaActual = 0.0f;

  ledcWrite(CHIMENEA_PIN, 0);

  Serial.println("Reproducción finalizada");
}

// ========================================
// CÁLCULO DEL FUNDIDO
// ========================================

float calcularGanancia(uint32_t posicionBytes)
{

  const float bytesPorSegundo =
      SAMPLE_RATE * sizeof(int16_t);

  float transcurridoMs =
      posicionBytes * 1000.0f / bytesPorSegundo;

  float restanteMs =
      (audioDataSize - posicionBytes) *
      1000.0f / bytesPorSegundo;

  float ganancia = 1.0f;

  // Fade de entrada
  if (perfilActual.fadeInMs > 0 && transcurridoMs < perfilActual.fadeInMs)
  {

    ganancia = transcurridoMs / perfilActual.fadeInMs;
  }

  // Fade de salida
  if (perfilActual.fadeOutMs > 0 && restanteMs < perfilActual.fadeOutMs)
  {

    float fadeOut = restanteMs / perfilActual.fadeOutMs;

    ganancia = min(ganancia, fadeOut);
  }

  return constrain(ganancia, 0.0f, 1.0f);
}

// ========================================
// PROCESAR AUDIO
// ========================================

void procesarAudio()
{

  if (!reproduciendo)
  {
    return;
  }

  uint32_t restantes =
      audioDataSize - bytesReproducidos;

  if (restantes == 0)
  {

    finalizarAudio();

    return;
  }

  size_t cantidad = min(
      (uint32_t)sizeof(audioBuffer),
      restantes);

  int bytesLeidos = audioFile.read(
      (uint8_t *)audioBuffer,
      cantidad);

  if (bytesLeidos <= 0 || bytesLeidos % 2 != 0)
  {
    Serial.printf(
        "ERROR SD: %d bytes leidos. Posicion: %lu de %lu\n",
        bytesLeidos,
        (unsigned long)bytesReproducidos,
        (unsigned long)audioDataSize);

    finalizarAudio();
    return;
  }

  int muestras = bytesLeidos / sizeof(int16_t);

  for (int i = 0; i < muestras; i++)
  {

    uint32_t posicion =
        bytesReproducidos + i * sizeof(int16_t);

    gananciaActual = calcularGanancia(posicion);

    float ganancia = gananciaActual * perfilActual.volumen *
                     (silencioManual ? 0.0f : (pruebaActiva && volumenHorario == 0.0f ? 1.0f : volumenHorario));

    audioBuffer[i] = (int16_t)(audioBuffer[i] * ganancia);
  }

  size_t enviados = I2S.write(
      (uint8_t *)audioBuffer,
      bytesLeidos);

  if (enviados != (size_t)bytesLeidos)
  {

    Serial.println("ERROR: Escritura I2S incompleta");

    finalizarAudio();

    return;
  }

  bytesReproducidos += bytesLeidos;

  if (bytesReproducidos >= audioDataSize)
  {

    finalizarAudio();
  }
}

// ========================================
// ENTRETENIMIENTO Y COLA DE AVISOS
// ========================================

bool plazoCumplido(uint32_t ahora, uint32_t plazo)
{
  return static_cast<int32_t>(ahora - plazo) >= 0;
}

void barajar(uint8_t *orden, uint8_t total)
{
  for (uint8_t i = 0; i < total; ++i)
    orden[i] = i + 1;
  for (int i = total - 1; i > 0; --i)
  {
    int j = random(i + 1);
    uint8_t temporal = orden[i];
    orden[i] = orden[j];
    orden[j] = temporal;
  }
}

void encolarAviso(const char *ruta, bool especial, bool hora)
{
  if (totalAvisos >= MAX_AVISOS)
  {
    Serial.println("[RTC] Cola de avisos llena.");
    return;
  }
  AvisoPendiente &aviso = colaAvisos[totalAvisos++];
  snprintf(aviso.ruta, sizeof(aviso.ruta), "%s", ruta);
  aviso.especial = especial;
  aviso.hora = hora;
}

bool atenderAvisos()
{
  if (reproduciendo || totalAvisos == 0 || silencioManual)
    return false;

  // Buscar primero un aviso especial, conservando el orden entre ellos.
  uint8_t elegido = 0;
  for (uint8_t i = 0; i < totalAvisos; ++i)
  {
    if (colaAvisos[i].especial)
    {
      elegido = i;
      break;
    }
  }
  AvisoPendiente aviso = colaAvisos[elegido];
  for (uint8_t i = elegido + 1; i < totalAvisos; ++i)
    colaAvisos[i - 1] = colaAvisos[i];
  --totalAvisos;

  if (iniciarAudio(aviso.ruta))
  {
    audioProgramado = true;
    if (aviso.hora && modo == Modo::Normal)
      habitualPendiente = true;
  }
  else if (aviso.hora && modo == Modo::Normal)
    habitualPendiente = true;
  return true; // Incluso un archivo ausente se consume una sola vez.
}

void finalizarEspectaculo()
{
  fragmentoEnCurso = false;
  // No cortar una locución horaria/especial que ya esté sonando.
  if (reproduciendo && !audioProgramado)
    finalizarAudio();
  modo = Modo::Normal;
  fase = Fase::EsperaRonda;
  habitualPendiente = false;
  pruebaActiva = false;
  Serial.println("[SHOW] Modo normal.");
}

void iniciarEspectaculo(Modo nuevo)
{
  if (!sistemaPreparado)
    return;

  if (modo == nuevo)
  {
    Serial.println("[SHOW] Ya esta activo.");
    return;
  }

  finalizarEspectaculo();
  silencioManual = false;
  modo = nuevo;
  ronda = 0;
  uint8_t total = modo == Modo::Concurso ? TOTAL_CANCIONES : TOTAL_CHISTES;
  barajar(ordenPrincipal, total);
  barajar(ordenEntradas, total);
  if (modo == Modo::Concurso)
    barajar(ordenPremios, TOTAL_CANCIONES);

  fase = Fase::EsperaRonda;
  siguienteRonda = millis();
  Serial.println(modo == Modo::Concurso ? "[SHOW] Concurso musical." : "[SHOW] Ronda de chistes.");
}

bool reproducirNumerado(const char *carpeta, const char *prefijo, uint8_t numero)
{
  char ruta[80];
  snprintf(ruta, sizeof(ruta), "/audio/concurso/%s/%s_%02u.wav",
           carpeta, prefijo, static_cast<unsigned>(numero));
  return iniciarAudio(ruta);
}

void actualizarEspectaculo()
{
  if (modo == Modo::Normal || silencioManual || reproduciendo)
    return;

  const uint32_t ahora = millis();
  const bool musical = modo == Modo::Concurso;
  const uint8_t total = musical ? TOTAL_CANCIONES : TOTAL_CHISTES;

  switch (fase)
  {
  case Fase::EsperaRonda:
    if (!plazoCumplido(ahora, siguienteRonda))
      return;
    siguienteRonda = ahora + INTERVALO_RONDA_MS;
    Serial.printf("[SHOW] Ronda %u/%u\n", static_cast<unsigned>(ronda + 1), static_cast<unsigned>(total));
    fase = Fase::Presentacion;
    // Iniciar la presentación en la misma vuelta.
    break;

  case Fase::Presentacion:
    break;

  case Fase::Fragmento:
    fase = Fase::Respuesta;
    fragmentoEnCurso = reproducirNumerado("canciones", "cancion", ordenPrincipal[ronda]);
    if (!fragmentoEnCurso)
      fase = Fase::FinRonda; // No dar respuesta ni premio a una pista ausente.
    return;

  case Fase::Respuesta:
    if (ahora - momentoRespuesta < TIEMPO_RESPUESTA_MS)
      return;
    fase = Fase::Premio;
    reproducirNumerado("respuestas", "respuesta", ordenPrincipal[ronda]);
    return;

  case Fase::Premio:
    fase = Fase::FinRonda;
    reproducirNumerado("premios", "premio", ordenPremios[ronda]);
    return;

  case Fase::Chiste:
    fase = Fase::FinRonda;
    reproducirNumerado("chistes", "chiste", ordenPrincipal[ronda]);
    return;

  case Fase::FinRonda:
    ++ronda;
    if (ronda >= total)
      finalizarEspectaculo();
    else
      fase = Fase::EsperaRonda;
    return;
  }

  // Presentación y contenido tienen órdenes aleatorios independientes.
  if (musical)
  {
    fase = Fase::Fragmento;
    reproducirNumerado("presentaciones", "presentacion", ordenEntradas[ronda]);
  }
  else
  {
    fase = Fase::Chiste;
    reproducirNumerado("entradillas", "entrada", ordenEntradas[ronda]);
  }
}

void cambiarSilencio()
{
  uint32_t ahora = millis();
  silencioManual = !silencioManual;
  if (silencioManual)
  {
    inicioSilencio = ahora;
    if (reproduciendo)
      finalizarAudio();
    habitualPendiente = false;
    pruebaActiva = false;
    totalAvisos = 0; // No acumular avisos durante el silencio manual.
  }
  else if (modo != Modo::Normal)
  {
    uint32_t duracion = ahora - inicioSilencio;
    siguienteRonda += duracion;
    // Si estamos esperando la respuesta, conservar el tiempo pendiente.
    if (fase == Fase::Respuesta)
      momentoRespuesta += duracion;
  }

  Serial.println(silencioManual ? "[BOTON] Silencio activado." : "[BOTON] Silencio desactivado.");
}

// ========================================
// RELOJ RTC DS3231M
// ========================================

// Hora local de España peninsular. El RTC sigue guardando hora local,
// igual que antes; el cambio horario se aplica en cada sincronización NTP.
constexpr char ZONA_HORARIA[] = "CET-1CEST,M3.5.0/2,M10.5.0/3";
constexpr uint32_t LIMITE_WIFI_MS = 15000;
constexpr uint32_t LIMITE_NTP_MS = 12000;
constexpr uint32_t REINTENTO_NTP_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t REPASO_NTP_MS = 60UL * 60UL * 1000UL;

enum class EstadoNtp
{
  EnEspera,
  ConectandoWifi,
  ConsultandoHora
};
EstadoNtp estadoNtp = EstadoNtp::EnEspera;
uint32_t cambioEstadoNtp = 0;
uint32_t esperaEntreIntentosNtp = 0;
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
  Serial.printf(
      "%s %02d/%02d/%04d - %02d:%02d:%02d\n",
      prefijo, fecha.day(), fecha.month(), fecha.year(),
      fecha.hour(), fecha.minute(), fecha.second());
}

void inicializarRTC()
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

void finalizarIntentoNtp(bool correcto)
{
  if (estadoNtp == EstadoNtp::ConsultandoHora)
    esp_sntp_stop();
  WiFi.mode(WIFI_OFF);
  cambioEstadoNtp = millis();
  esperaEntreIntentosNtp = correcto ? REPASO_NTP_MS : REINTENTO_NTP_MS;
  estadoNtp = EstadoNtp::EnEspera;
}

void actualizarNtp()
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
                    static_cast<int>(WiFi.status()),
                    motivoDesconexionWifi.load(std::memory_order_relaxed));
      finalizarIntentoNtp(false);
    }
    return;

  case EstadoNtp::ConsultandoHora:
    if (horaNtpRecibida.exchange(false, std::memory_order_relaxed))
    {
      const time_t instante = time(nullptr);
      struct tm local = {};
      if (localtime_r(&instante, &local) != nullptr &&
          local.tm_year >= (2026 - 1900) && local.tm_year <= (2099 - 1900))
      {
        const DateTime nueva(local.tm_year + 1900, local.tm_mon + 1,
                             local.tm_mday, local.tm_hour,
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
            Serial.printf("[PILA] Diferencia NTP menos RTC: %lld s.\n",
                          static_cast<long long>(desfase));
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
        Serial.println(correcto ? "[NTP] RTC sincronizado." : "[NTP] No se pudo verificar el ajuste del RTC.");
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

void actualizarRTC()
{
  if (!rtcDisponible || !rtcHoraValida)
  {
    return;
  }

  uint32_t ahora = millis();

  if (ahora - ultimaLecturaRTC < INTERVALO_RTC)
  {
    return;
  }

  ultimaLecturaRTC = ahora;

  DateTime fecha = rtc.now();

  const uint32_t evento = fecha.unixtime() / 60;
  const bool puedeSonar = sistemaPreparado && !silencioManual && volumenHorario > 0.0f;

  // Revisar también los minutos 55 y 59, no solo las horas y medias horas.
  if (evento != ultimoMinutoEspecial)
  {
    ultimoMinutoEspecial = evento;
    for (size_t i = 0; i < sizeof(avisosEspeciales) / sizeof(avisosEspeciales[0]); ++i)
    {
      const auto &aviso = avisosEspeciales[i];
      if (fecha.month() == aviso.mes && fecha.day() == aviso.dia &&
          fecha.hour() == aviso.hora && fecha.minute() == aviso.minuto &&
          ultimoDiaAvisoEspecial[i] != evento / 1440)
      {
        ultimoDiaAvisoEspecial[i] = evento / 1440;
        if (puedeSonar)
        {
          if (modo == Modo::Normal && reproduciendo && !audioProgramado)
          {
            finalizarAudio();
            habitualPendiente = false;
            pruebaActiva = false;
          }
          encolarAviso(aviso.ruta, true, false);
        }
      }
    }
  }

  // Registrar cada evento normal una sola vez, incluso si está silenciado.
  if ((fecha.minute() == 0 || fecha.minute() == 30) && evento != ultimoEvento)
  {
    ultimoEvento = evento;
    if (puedeSonar)
    {
      if (fecha.minute() == 0)
      {
        if (modo == Modo::Normal && reproduciendo && !audioProgramado)
        {
          finalizarAudio();
          habitualPendiente = false;
          pruebaActiva = false;
        }
        char ruta[64];
        snprintf(ruta, sizeof(ruta), "/audio/clock/hora_%02u.wav",
                 static_cast<unsigned>(fecha.hour()));
        encolarAviso(ruta, false, true);
      }
      else if (modo == Modo::Normal)
      {
        // Durante el espectáculo no intercalar música o sonidos habituales.
        if (reproduciendo && !audioProgramado)
          finalizarAudio();
        pruebaActiva = false;
        habitualPendiente = true;
      }
    }
  }

  mostrarHoraRTC(fecha);
}

// ========================================
// SETUP
// ========================================

void setup()
{

  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("CHRISTMAS EXPRESS");
  Serial.println("Sistema de audio e iluminación");

  randomSeed(esp_random());

  // Inicializar reloj RTC
  inicializarRTC();
  pinMode(PULSADOR_PIN, INPUT_PULLUP);

  // Inicializar iluminación
  ledcAttach(
      FAROLA_PIN,
      PWM_FREQ,
      PWM_RESOLUTION);

  ledcAttach(
      CHIMENEA_PIN,
      PWM_FREQ,
      PWM_RESOLUTION);

  // Farola permanentemente encendida
  ledcWrite(FAROLA_PIN, BRILLO_FAROLA);
  ledcWrite(CHIMENEA_PIN, 0);

  // Encender permanentemente el faro delantero
  pinMode(FARO_PIN, OUTPUT);
  digitalWrite(FARO_PIN, HIGH);

  // Inicializar microSD
  SPI.begin(
      SD_SCK,
      SD_MISO,
      SD_MOSI,
      SD_CS);

  if (!SD.begin(SD_CS))
  {

    Serial.println("ERROR: Tarjeta SD");

    return;
  }

  Serial.println("Tarjeta SD OK");

  // Comprobar archivos disponibles
  for (int i = 0; i < TOTAL_AUDIOS; i++)
  {

    Serial.print(
        SD.exists(audioPaths[i]) ? "[OK] " : "[ERROR] ");

    Serial.println(audioPaths[i]);
  }

  // Detectar avisos especiales que falten sin impedir el arranque.
  for (const auto &aviso : avisosEspeciales)
  {
    if (!SD.exists(aviso.ruta))
      Serial.printf("[AVISO] Falta %s\n", aviso.ruta);
  }

  // Inicializar amplificador I2S
  I2S.setPins(
      I2S_BCLK,
      I2S_LRC,
      I2S_DOUT);

  if (!I2S.begin(
          I2S_MODE_STD,
          SAMPLE_RATE,
          I2S_DATA_BIT_WIDTH_16BIT,
          I2S_SLOT_MODE_MONO))
  {

    Serial.println("ERROR: Inicialización I2S");

    return;
  }

  Serial.println("Amplificador I2S OK");

  sistemaPreparado = true;

  Serial.println("Sistema preparado");

  // Leer el horario antes de la prueba de arranque.
  if (rtcDisponible)
  {
    DateTime fecha = rtc.now();

    // Si arrancamos durante un minuto programado, no duplicarlo.
    if (PRUEBA_AL_ARRANCAR)
      ultimoEvento = fecha.unixtime() / 60;
  }
  if (PRUEBA_AL_ARRANCAR && !MODO_DIAGNOSTICO)
    pruebaActiva = iniciarAudio(seleccionarAudioAleatorio());
}

void ejecutarClics(uint8_t clics)
{
  switch (clics)
  {
  case 1:
    if (reproduciendo)
      finalizarAudio();
    pruebaActiva = false;
    habitualPendiente = false;
    Serial.println("[BOTON] Audio detenido.");
    break;
  case 2:
    iniciarEspectaculo(Modo::Concurso);
    break;
  case 3:
    iniciarEspectaculo(Modo::Chistes);
    break;
  case 4:
    finalizarEspectaculo();
    break;
  default:
    break;
  }
}

void actualizarPulsador()
{
  bool lectura = digitalRead(PULSADOR_PIN);
  uint32_t ahora = millis();

  if (lectura != botonLectura)
  {
    botonLectura = lectura;
    ultimoCambioBoton = ahora;
  }

  if (lectura != botonEstable && ahora - ultimoCambioBoton >= ANTIRREBOTE_MS)
  {
    botonEstable = lectura;

    if (botonEstable == LOW)
    {
      inicioPulsacion = ahora;
      pulsacionLargaDetectada = false;
    }
    else if (!pulsacionLargaDetectada)
    {
      if (numeroClics < 5)
        ++numeroClics;
      ultimoClic = ahora;
    }
  }

  if (botonEstable == LOW && !pulsacionLargaDetectada &&
      ahora - inicioPulsacion >= PULSACION_LARGA_MS)
  {
    pulsacionLargaDetectada = true;
    numeroClics = 0;
    cambiarSilencio();
  }

  // Esperar al final de la secuencia para no confundir un doble/triple clic
  // con uno simple. No ejecutar mientras se mantenga el botón pulsado.
  if (botonEstable == HIGH && botonLectura == HIGH &&
      numeroClics && ahora - ultimoClic >= VENTANA_CLICS_MS)
  {
    const uint8_t clics = numeroClics;
    numeroClics = 0;
    ejecutarClics(clics);
  }
}

void ejecutarDiagnostico()
{
  procesarAudio();
  actualizarChimenea();

  if (reproduciendo)
  {
    ultimaPrueba = millis();
    return;
  }

  if (millis() - ultimaPrueba >= PAUSA_DIAGNOSTICO)
  {
    pruebaActiva = true;

    iniciarAudio(audioPaths[indiceDiagnostico]);

    indiceDiagnostico =
        (indiceDiagnostico + 1) % TOTAL_AUDIOS;

    ultimaPrueba = millis();
  }
}

void loop()
{

  if (MODO_DIAGNOSTICO && sistemaPreparado)
  {
    ejecutarDiagnostico();
    return;
  }

  actualizarPulsador();
  actualizarNtp();
  actualizarRTC();
  if (!sistemaPreparado)
    return;

  if (silencioManual || (!pruebaActiva && volumenHorario == 0.0f))
  {
    if (reproduciendo)
      finalizarAudio();
    habitualPendiente = false;
    pruebaActiva = false;
    actualizarChimenea();
    return;
  }

  procesarAudio();
  if (!reproduciendo)
  {
    pruebaActiva = false;

    // Los avisos se insertan entre archivos sin cortar canciones o chistes.
    if (!atenderAvisos())
    {
      if (modo != Modo::Normal)
      {
        habitualPendiente = false;
        actualizarEspectaculo();
      }
      else if (habitualPendiente)
      {
        habitualPendiente = false;
        iniciarAudio(seleccionarAudioAleatorio());
      }
    }
  }
  actualizarChimenea();
}
