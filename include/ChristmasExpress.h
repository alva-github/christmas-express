#pragma once
#include <Arduino.h>
#include "Agenda.h"
#include "AudioPlayer.h"
#include "Espectaculo.h"
#include "Iluminacion.h"
#include "Pulsador.h"
#include "Reloj.h"
#include "StorageManager.h"

class ChristmasExpress
{
public:
  void iniciar();
  void actualizar();

private:
  StorageManager tarjeta;
  AudioPlayer audio;
  Espectaculo espectaculo{audio};
  Iluminacion luces;
  Pulsador pulsador;
  Reloj reloj;
  Agenda agenda;
  int indiceDiagnostico = 0;
  uint32_t ultimaPrueba = 0;
  bool silencioManual = false;
  bool pruebaActiva = false;
  bool habitualPendiente = false;
  bool audioProgramado = false;
  uint32_t inicioSilencio = 0;
  int ultimoAudio = -1;
  bool sistemaPreparado = false;

  const char *seleccionarAudioAleatorio();
  void controlar(Pulsador::Evento evento);
  void cambiarSilencio();
  void atenderHorario();
  void detenerAudio();
  void audioFinalizado();
  void procesarAudio();
  void siguienteAudio();
  void ejecutarDiagnostico();
};
