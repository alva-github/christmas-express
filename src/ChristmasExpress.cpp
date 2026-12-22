#include "ChristmasExpress.h"

#include <esp_system.h>

namespace
{
const bool MODO_DIAGNOSTICO = false;
const uint32_t PAUSA_DIAGNOSTICO = 2000;
const bool PRUEBA_AL_ARRANCAR = true;
const float volumenHorario = 1.0f;
const char *const audioPaths[] = {
    // Sonidos ferroviarios
    "/audio/trains/locomotive.wav",
    "/audio/trains/trenmarcha.wav",

    // Locuciones
    "/audio/announcements/noel.wav",

    // Ambiente ferroviario
    "/audio/ambient/colmenar_viejo_corto.wav",

    // Música navideña
    "/audio/music/merry christmas.wav",
    "/audio/music/jingles_bells.wav",
};

const int TOTAL_AUDIOS = sizeof(audioPaths) / sizeof(audioPaths[0]);
} // namespace

const char *ChristmasExpress::seleccionarAudioAleatorio()
{
  int indice;

  do
  {
    indice = random(TOTAL_AUDIOS);
  } while (indice == ultimoAudio && TOTAL_AUDIOS > 1);

  ultimoAudio = indice;

  return audioPaths[indice];
}

void ChristmasExpress::iniciar()
{
  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("CHRISTMAS EXPRESS");
  Serial.println("Sistema de audio e iluminación");

  randomSeed(esp_random());

  reloj.iniciar();
  pulsador.iniciar();
  luces.iniciar();
  if (!tarjeta.begin())
    return;
  // Comprobar archivos disponibles
  for (int i = 0; i < TOTAL_AUDIOS; i++)
  {
    Serial.print(SD.exists(audioPaths[i]) ? "[OK] " : "[ERROR] ");

    Serial.println(audioPaths[i]);
  }

  agenda.comprobarArchivos();
  if (!audio.begin())
    return;
  sistemaPreparado = true;
  Serial.println("Sistema preparado");
  if (PRUEBA_AL_ARRANCAR)
  {
    agenda.omitirMinutoInicial(reloj.minutoActual());
    if (!MODO_DIAGNOSTICO)
      pruebaActiva = audio.play(seleccionarAudioAleatorio());
  }
}

void ChristmasExpress::audioFinalizado()
{
  espectaculo.audioFinalizado();
  audioProgramado = false;
  luces.apagarChimenea();
}

void ChristmasExpress::detenerAudio()
{
  if (!audio.isPlaying())
    return;
  audio.stop();
  audioFinalizado();
}

void ChristmasExpress::procesarAudio()
{
  if (!audio.isPlaying())
    return;
  const float volumen = pruebaActiva && volumenHorario == 0.0f ? 1.0f : volumenHorario;
  audio.update(silencioManual ? 0.0f : volumen);
  if (!audio.isPlaying())
    audioFinalizado();
}

void ChristmasExpress::controlar(Pulsador::Evento evento)
{
  using Evento = Pulsador::Evento;
  if (evento == Evento::Ninguno)
    return;
  if (evento == Evento::Silencio)
  {
    cambiarSilencio();
    return;
  }
  if (evento == Evento::Detener)
  {
    detenerAudio();
    pruebaActiva = habitualPendiente = false;
    Serial.println("[BOTON] Audio detenido.");
    return;
  }
  if (!sistemaPreparado)
    return;
  using Modo = Espectaculo::Modo;
  Modo nuevo = Modo::Normal;
  if (evento == Evento::Concurso)
    nuevo = Modo::Concurso;
  if (evento == Evento::Chistes)
    nuevo = Modo::Chistes;
  if (nuevo != Modo::Normal && nuevo == espectaculo.actual())
  {
    Serial.println("[SHOW] Ya esta activo.");
    return;
  }
  espectaculo.finalizar();
  // Los cambios de modo respetan las locuciones ya iniciadas.
  if (!audioProgramado)
    detenerAudio();
  habitualPendiente = pruebaActiva = false;
  if (nuevo != Modo::Normal)
  {
    silencioManual = false;
    espectaculo.iniciar(nuevo);
  }
}

void ChristmasExpress::cambiarSilencio()
{
  uint32_t ahora = millis();
  silencioManual = !silencioManual;
  if (silencioManual)
  {
    inicioSilencio = ahora;
    detenerAudio();
    habitualPendiente = false;
    pruebaActiva = false;
    agenda.vaciar(); // No acumular avisos durante el silencio manual.
  }

  else if (espectaculo.activo())
    espectaculo.reanudar(ahora - inicioSilencio);
  Serial.println(silencioManual ? "[BOTON] Silencio activado." : "[BOTON] Silencio desactivado.");
}

void ChristmasExpress::atenderHorario()
{
  DateTime fecha;
  if (!reloj.leer(fecha))
    return;
  const bool puedeSonar = sistemaPreparado && !silencioManual && volumenHorario > 0.0f;
  auto evento = agenda.actualizar(fecha, puedeSonar);
  if (evento == Agenda::Evento::Ninguno || espectaculo.activo())
    return;
  if (audio.isPlaying() && !audioProgramado)
  {
    detenerAudio();
    habitualPendiente = pruebaActiva = false;
  }
  if (evento == Agenda::Evento::MediaHora)
  {
    pruebaActiva = false;
    habitualPendiente = true;
  }
}

void ChristmasExpress::siguienteAudio()
{
  pruebaActiva = false;
  Agenda::AvisoPendiente aviso;
  // Insertar avisos entre archivos sin cortar canciones ni chistes.
  if (agenda.extraer(aviso))
  {
    audioProgramado = audio.play(aviso.ruta);
    if (aviso.hora && !espectaculo.activo())
      habitualPendiente = true;
  }
  else if (espectaculo.activo())
  {
    habitualPendiente = false;
    espectaculo.actualizar();
  }
  else if (habitualPendiente)
  {
    habitualPendiente = false;
    audio.play(seleccionarAudioAleatorio());
  }
}

void ChristmasExpress::ejecutarDiagnostico()
{
  procesarAudio();
  luces.actualizar(audio.isPlaying(), audio.gain());

  if (audio.isPlaying())
  {
    ultimaPrueba = millis();
    return;
  }

  if (millis() - ultimaPrueba >= PAUSA_DIAGNOSTICO)
  {
    pruebaActiva = true;

    audio.play(audioPaths[indiceDiagnostico]);

    indiceDiagnostico = (indiceDiagnostico + 1) % TOTAL_AUDIOS;

    ultimaPrueba = millis();
  }
}

void ChristmasExpress::actualizar()
{
  if (MODO_DIAGNOSTICO && sistemaPreparado)
  {
    ejecutarDiagnostico();
    return;
  }

  controlar(pulsador.leer());
  atenderHorario();
  if (!sistemaPreparado)
    return;
  if (silencioManual || (!pruebaActiva && volumenHorario == 0.0f))
  {
    detenerAudio();
    habitualPendiente = pruebaActiva = false;
  }
  else
  {
    procesarAudio();
    if (!audio.isPlaying())
      siguienteAudio();
  }
  luces.actualizar(audio.isPlaying(), audio.gain());
}
