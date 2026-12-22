#include "Espectaculo.h"

namespace
{
bool plazoCumplido(uint32_t ahora, uint32_t plazo)
{
  return static_cast<int32_t>(ahora - plazo) >= 0;
}

void barajar(uint8_t *orden, uint8_t total)
{
  for (uint8_t i = 0; i < total; ++i)
    orden[i] = i + 1;
  for (int i = total - 1; i > 0; --i)
  {
    int j = random(i + 1);
    uint8_t temporal = orden[i];
    orden[i] = orden[j];
    orden[j] = temporal;
  }
}

} // namespace

void Espectaculo::audioFinalizado()
{
  // La espera comienza al terminar (o detener) el fragmento, no al iniciarlo.
  if (fragmentoEnCurso)
  {
    momentoRespuesta = millis();
    fragmentoEnCurso = false;
  }
}

void Espectaculo::reanudar(uint32_t duracion)
{
  siguienteRonda += duracion;
  // Si estamos esperando la respuesta, conservar el tiempo pendiente.
  if (fase == Fase::Respuesta)
    momentoRespuesta += duracion;
}

void Espectaculo::finalizar()
{
  fragmentoEnCurso = false;
  modo = Modo::Normal;
  fase = Fase::EsperaRonda;
  Serial.println("[SHOW] Modo normal.");
}

void Espectaculo::iniciar(Modo nuevo)
{
  modo = nuevo;
  ronda = 0;
  uint8_t total = modo == Modo::Concurso ? TOTAL_CANCIONES : TOTAL_CHISTES;
  barajar(ordenPrincipal, total);
  barajar(ordenEntradas, total);
  if (modo == Modo::Concurso)
    barajar(ordenPremios, TOTAL_CANCIONES);

  fase = Fase::EsperaRonda;
  siguienteRonda = millis();
  Serial.println(modo == Modo::Concurso ? "[SHOW] Concurso musical." : "[SHOW] Ronda de chistes.");
}

bool Espectaculo::reproducirNumerado(const char *carpeta, const char *prefijo, uint8_t numero)
{
  char ruta[80];
  snprintf(ruta, sizeof(ruta), "/audio/concurso/%s/%s_%02u.wav", carpeta, prefijo,
           static_cast<unsigned>(numero));
  return audio.play(ruta);
}

void Espectaculo::actualizar()
{
  if (modo == Modo::Normal || audio.isPlaying())
    return;

  const uint32_t ahora = millis();
  const bool musical = modo == Modo::Concurso;
  const uint8_t total = musical ? TOTAL_CANCIONES : TOTAL_CHISTES;

  switch (fase)
  {
  case Fase::EsperaRonda:
    if (!plazoCumplido(ahora, siguienteRonda))
      return;
    siguienteRonda = ahora + INTERVALO_RONDA_MS;
    Serial.printf("[SHOW] Ronda %u/%u\n", static_cast<unsigned>(ronda + 1), static_cast<unsigned>(total));
    fase = Fase::Presentacion;
    // Iniciar la presentación en la misma vuelta.
    break;

  case Fase::Presentacion:
    break;

  case Fase::Fragmento:
    fase = Fase::Respuesta;
    fragmentoEnCurso = reproducirNumerado("canciones", "cancion", ordenPrincipal[ronda]);
    if (!fragmentoEnCurso)
      fase = Fase::FinRonda; // No dar respuesta ni premio a una pista ausente.
    return;

  case Fase::Respuesta:
    if (ahora - momentoRespuesta < TIEMPO_RESPUESTA_MS)
      return;
    fase = Fase::Premio;
    reproducirNumerado("respuestas", "respuesta", ordenPrincipal[ronda]);
    return;

  case Fase::Premio:
    fase = Fase::FinRonda;
    reproducirNumerado("premios", "premio", ordenPremios[ronda]);
    return;

  case Fase::Chiste:
    fase = Fase::FinRonda;
    reproducirNumerado("chistes", "chiste", ordenPrincipal[ronda]);
    return;

  case Fase::FinRonda:
    ++ronda;
    if (ronda >= total)
      finalizar();
    else
      fase = Fase::EsperaRonda;
    return;
  }

  // Presentación y contenido tienen órdenes aleatorios independientes.
  if (musical)
  {
    fase = Fase::Fragmento;
    reproducirNumerado("presentaciones", "presentacion", ordenEntradas[ronda]);
  }
  else
  {
    fase = Fase::Chiste;
    reproducirNumerado("entradillas", "entrada", ordenEntradas[ronda]);
  }
}
