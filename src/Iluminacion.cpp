#include "Iluminacion.h"

constexpr int FAROLA_PIN = 4;
constexpr int CHIMENEA_PIN = 5;
constexpr int FARO_PIN = 6;
const uint32_t PWM_FREQ = 5000;
const uint8_t PWM_RESOLUTION = 8;

const uint8_t BRILLO_FAROLA = 255;

const uint8_t CHIMENEA_MIN = 30;
const uint8_t CHIMENEA_MAX = 220;

void Iluminacion::iniciar()
{
  ledcAttach(FAROLA_PIN, PWM_FREQ, PWM_RESOLUTION);

  ledcAttach(CHIMENEA_PIN, PWM_FREQ, PWM_RESOLUTION);

  // Farola permanentemente encendida
  ledcWrite(FAROLA_PIN, BRILLO_FAROLA);
  ledcWrite(CHIMENEA_PIN, 0);

  // Encender permanentemente el faro delantero
  pinMode(FARO_PIN, OUTPUT);
  digitalWrite(FARO_PIN, HIGH);
}

void Iluminacion::apagarChimenea()
{
  ledcWrite(CHIMENEA_PIN, 0);
}

void Iluminacion::actualizar(bool reproduciendo, float gananciaActual)
{
  if (!reproduciendo)
  {
    apagarChimenea();

    return;
  }

  uint32_t ahora = millis();

  if (ahora - ultimoParpadeo >= intervaloParpadeo)
  {
    ultimoParpadeo = ahora;

    intervaloParpadeo = random(25, 100);

    int brillo = random(CHIMENEA_MIN, CHIMENEA_MAX + 1);

    brillo = (int)(brillo * gananciaActual);

    ledcWrite(CHIMENEA_PIN, brillo);
  }
}
