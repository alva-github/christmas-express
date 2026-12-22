#pragma once
#include <Arduino.h>
#include "AudioPlayer.h"

class Espectaculo
{
public:
  enum class Modo
  {
    Normal,
    Concurso,
    Chistes
  };

  explicit Espectaculo(AudioPlayer &player) : audio(player) {}
  Modo actual() const { return modo; }
  bool activo() const { return modo != Modo::Normal; }
  void iniciar(Modo nuevo);
  void finalizar();
  void actualizar();
  void audioFinalizado();
  void reanudar(uint32_t duracion);

private:
  AudioPlayer &audio;
  bool reproducirNumerado(const char *carpeta, const char *prefijo, uint8_t numero);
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
  static constexpr uint8_t TOTAL_CANCIONES = 15;
  static constexpr uint8_t TOTAL_CHISTES = 9;
  static constexpr uint32_t INTERVALO_RONDA_MS = 4UL * 60UL * 1000UL;
  static constexpr uint32_t TIEMPO_RESPUESTA_MS = 30UL * 1000UL;

  uint8_t ordenPrincipal[TOTAL_CANCIONES];
  uint8_t ordenEntradas[TOTAL_CANCIONES];
  uint8_t ordenPremios[TOTAL_CANCIONES];
  uint8_t ronda = 0;
  uint32_t siguienteRonda = 0;
  uint32_t momentoRespuesta = 0;
  bool fragmentoEnCurso = false;
};
