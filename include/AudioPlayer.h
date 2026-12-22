#pragma once
#include <Arduino.h>
#include <ESP_I2S.h>
#include "WavDecoder.h"
struct PerfilAudio
{
  uint32_t fadeInMs;
  uint32_t fadeOutMs;
  float volumen;
};

class AudioPlayer
{
public:
  bool begin();
  bool play(const char *ruta);
  void stop();
  void update(float volumen);
  bool isPlaying() const { return reproduciendo; }
  float gain() const { return gananciaActual; }

private:
  float calcularGanancia(uint32_t posicionBytes) const;
  I2SClass i2s;
  WavDecoder decoder;
  PerfilAudio perfilActual{};
  bool reproduciendo = false;
  uint32_t bytesReproducidos = 0;
  float gananciaActual = 0;
  int16_t audioBuffer[512];
};
