#pragma once
#include <Arduino.h>
#include <RTClib.h>

class Agenda
{
public:
  struct AvisoPendiente
  {
    char ruta[80];
    bool especial;
    bool hora;
  };

  enum class Evento
  {
    Ninguno,
    Aviso,
    MediaHora
  };
  void comprobarArchivos() const;
  void omitirMinutoInicial(uint32_t minuto) { ultimoEvento = minuto; }
  Evento actualizar(const DateTime &fecha, bool puedeSonar);
  bool extraer(AvisoPendiente &aviso);
  void vaciar() { totalAvisos = 0; }

private:
  uint32_t ultimoEvento = UINT32_MAX;
  uint32_t ultimoMinutoEspecial = UINT32_MAX;

  struct AvisoEspecial
  {
    uint8_t mes, dia, hora, minuto;
    const char *ruta;
  };

  // El nombre del archivo de Inocentes se conserva: solo cambia su horario.
  static constexpr AvisoEspecial avisosEspeciales[] = {
      {12, 24, 22, 0, "/audio/special/nochebuena_2200.wav"},
      {12, 25, 0, 0, "/audio/special/navidad_0000.wav"},
      {12, 25, 9, 0, "/audio/special/navidad_0900.wav"},
      {12, 28, 15, 0, "/audio/special/inocentes_1200.wav"},
      {12, 31, 23, 55, "/audio/special/fin_de_ano_2355.wav"},
      {12, 31, 23, 59, "/audio/special/fin_de_ano_2359.wav"},
      {1, 1, 0, 0, "/audio/special/ano_nuevo_0000.wav"},
      {1, 5, 18, 0, "/audio/special/reyes_1800.wav"},
      {1, 5, 22, 0, "/audio/special/reyes_2200.wav"},
      {1, 6, 9, 0, "/audio/special/reyes_0900.wav"},
  };

  uint32_t ultimoDiaAvisoEspecial[sizeof(avisosEspeciales) / sizeof(avisosEspeciales[0])] = {};
  static constexpr uint8_t MAX_AVISOS = 16;
  AvisoPendiente colaAvisos[MAX_AVISOS];
  uint8_t totalAvisos = 0;
  void encolarAviso(const char *ruta, bool especial, bool hora);
};
