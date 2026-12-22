#include "AudioPlayer.h"

#include <cstring>

namespace
{
constexpr int I2S_BCLK = 15;
constexpr int I2S_LRC = 16;
constexpr int I2S_DOUT = 17;
const uint32_t SAMPLE_RATE = 44100;
const PerfilAudio PERFIL_TREN = {6000, 12000, 0.50f};
const PerfilAudio PERFIL_MUSICA = {2000, 3000, 0.50f};
const PerfilAudio PERFIL_AMBIENTE = {1000, 3000, 0.50f};
const PerfilAudio PERFIL_LOCUCION = {0, 0, 1.0f};
const PerfilAudio PERFIL_JINGLES = {2000, 3000, 0.85f};
const PerfilAudio PERFIL_NOEL = {0, 0, 0.50f};
// Fragmentos cortos: sin fundidos largos que oculten las pistas.
const PerfilAudio PERFIL_CONCURSO = {0, 1500, 0.50f};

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

} // namespace

bool AudioPlayer::begin()
{
  i2s.setPins(I2S_BCLK, I2S_LRC, I2S_DOUT);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO))
  {
    Serial.println("ERROR: Inicialización I2S");
    return false;
  }
  Serial.println("Amplificador I2S OK");
  return true;
}

bool AudioPlayer::play(const char *ruta)
{
  Serial.printf("Reproduciendo: %s\n", ruta);
  if (reproduciendo)
    stop();
  if (!decoder.open(ruta))
    return false;
  perfilActual = seleccionarPerfil(ruta);
  Serial.printf("Perfil: entrada %lu ms, salida %lu ms, volumen %.0f%%\n",
                (unsigned long)perfilActual.fadeInMs, (unsigned long)perfilActual.fadeOutMs,
                perfilActual.volumen * 100.0f);

  bytesReproducidos = 0;
  gananciaActual = perfilActual.fadeInMs == 0 ? 1.0f : 0.0f;

  reproduciendo = true;

  Serial.println("Audio iniciado correctamente");

  return true;
}

void AudioPlayer::stop()
{
  decoder.close();
  reproduciendo = false;
  gananciaActual = 0;
  Serial.println("Reproducción finalizada");
}

float AudioPlayer::calcularGanancia(uint32_t posicionBytes) const
{
  const float bytesPorSegundo = SAMPLE_RATE * sizeof(int16_t);

  float transcurridoMs = posicionBytes * 1000.0f / bytesPorSegundo;

  float restanteMs = (decoder.getInfo().dataSize - posicionBytes) * 1000.0f / bytesPorSegundo;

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

void AudioPlayer::update(float volumen)
{
  if (!reproduciendo)
    return;
  const size_t muestras = decoder.readSamples(audioBuffer, sizeof(audioBuffer) / sizeof(audioBuffer[0]));
  if (!muestras)
  {
    stop();
    return;
  }
  for (size_t i = 0; i < muestras; ++i)
  {
    gananciaActual = calcularGanancia(bytesReproducidos + i * sizeof(int16_t));
    float ganancia = gananciaActual * perfilActual.volumen * volumen;
    audioBuffer[i] = static_cast<int16_t>(audioBuffer[i] * ganancia);
  }
  const size_t bytes = muestras * sizeof(int16_t);
  if (i2s.write(reinterpret_cast<uint8_t *>(audioBuffer), bytes) != bytes)
  {
    Serial.println("ERROR: Escritura I2S incompleta");
    stop();
    return;
  }
  bytesReproducidos += bytes;
  if (!decoder.hasData())
    stop();
}
