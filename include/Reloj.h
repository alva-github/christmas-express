#pragma once
#include <Arduino.h>
#include <RTClib.h>

class Reloj
{
public:
  void iniciar();
  bool leer(DateTime &fecha);
  uint32_t minutoActual();

private:
  RTC_DS3231 rtc;

  bool rtcDisponible = false;
  bool rtcHoraValida = false;
  DateTime rtcAlArrancar;
  bool rtcValidoAlArrancar = false;
  bool mostrarPruebaPila = true;

  uint32_t ultimaLecturaRTC = 0;
  static constexpr uint32_t INTERVALO_RTC = 1000;
  enum class EstadoNtp
  {
    EnEspera,
    ConectandoWifi,
    ConsultandoHora
  };
  EstadoNtp estadoNtp = EstadoNtp::EnEspera;
  uint32_t cambioEstadoNtp = 0;
  uint32_t esperaEntreIntentosNtp = 0;
  void actualizarNtp();
  void finalizarIntentoNtp(bool correcto);
};
