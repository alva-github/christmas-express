#pragma once
#include <Arduino.h>

class Pulsador
{
public:
  enum class Evento
  {
    Ninguno,
    Detener,
    Concurso,
    Chistes,
    Normal,
    Silencio
  };
  void iniciar();
  Evento leer();

private:
  bool botonLectura = HIGH;
  bool botonEstable = HIGH;
  uint32_t ultimoCambioBoton = 0;
  static constexpr uint32_t ANTIRREBOTE_MS = 50;
  static constexpr uint32_t VENTANA_CLICS_MS = 400;
  static constexpr uint32_t PULSACION_LARGA_MS = 2000;
  uint32_t inicioPulsacion = 0;
  uint32_t ultimoClic = 0;
  uint8_t numeroClics = 0;
  bool pulsacionLargaDetectada = false;
};
