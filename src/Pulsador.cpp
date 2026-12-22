#include "Pulsador.h"

constexpr int PULSADOR_PIN = 7;
void Pulsador::iniciar()
{
  pinMode(PULSADOR_PIN, INPUT_PULLUP);
}

Pulsador::Evento Pulsador::leer()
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

  if (botonEstable == LOW && !pulsacionLargaDetectada && ahora - inicioPulsacion >= PULSACION_LARGA_MS)
  {
    pulsacionLargaDetectada = true;
    numeroClics = 0;
    return Evento::Silencio;
  }

  // Esperar al final de la secuencia para no confundir un doble/triple clic
  // con uno simple. No ejecutar mientras se mantenga el botón pulsado.
  if (botonEstable == HIGH && botonLectura == HIGH && numeroClics && ahora - ultimoClic >= VENTANA_CLICS_MS)
  {
    const uint8_t clics = numeroClics;
    numeroClics = 0;
    switch (clics)
    {
    case 1:
      return Evento::Detener;
    case 2:
      return Evento::Concurso;
    case 3:
      return Evento::Chistes;
    case 4:
      return Evento::Normal;
    }
  }
  return Evento::Ninguno;
}
