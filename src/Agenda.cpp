#include "Agenda.h"

#include <SD.h>

void Agenda::comprobarArchivos() const
{
  // Detectar avisos especiales que falten sin impedir el arranque.
  for (const auto &aviso : avisosEspeciales)
  {
    if (!SD.exists(aviso.ruta))
      Serial.printf("[AVISO] Falta %s\n", aviso.ruta);
  }
}

void Agenda::encolarAviso(const char *ruta, bool especial, bool hora)
{
  if (totalAvisos >= MAX_AVISOS)
  {
    Serial.println("[RTC] Cola de avisos llena.");
    return;
  }
  AvisoPendiente &aviso = colaAvisos[totalAvisos++];
  snprintf(aviso.ruta, sizeof(aviso.ruta), "%s", ruta);
  aviso.especial = especial;
  aviso.hora = hora;
}

bool Agenda::extraer(AvisoPendiente &aviso)
{
  if (!totalAvisos)
    return false;
  // Buscar primero un aviso especial, conservando el orden entre ellos.
  uint8_t elegido = 0;
  for (uint8_t i = 0; i < totalAvisos; ++i)
  {
    if (colaAvisos[i].especial)
    {
      elegido = i;
      break;
    }
  }
  aviso = colaAvisos[elegido];
  for (uint8_t i = elegido + 1; i < totalAvisos; ++i)
    colaAvisos[i - 1] = colaAvisos[i];
  --totalAvisos;

  return true;
}

Agenda::Evento Agenda::actualizar(const DateTime &fecha, bool puedeSonar)
{
  Evento resultado = Evento::Ninguno;
  const uint32_t evento = fecha.unixtime() / 60;
  // Revisar también los minutos 55 y 59, no solo las horas y medias horas.
  if (evento != ultimoMinutoEspecial)
  {
    ultimoMinutoEspecial = evento;
    for (size_t i = 0; i < sizeof(avisosEspeciales) / sizeof(avisosEspeciales[0]); ++i)
    {
      const auto &aviso = avisosEspeciales[i];
      if (fecha.month() == aviso.mes && fecha.day() == aviso.dia && fecha.hour() == aviso.hora &&
          fecha.minute() == aviso.minuto && ultimoDiaAvisoEspecial[i] != evento / 1440)
      {
        ultimoDiaAvisoEspecial[i] = evento / 1440;
        if (puedeSonar)
        {
          resultado = Evento::Aviso;
          encolarAviso(aviso.ruta, true, false);
        }
      }
    }
  }

  // Registrar cada evento normal una sola vez, incluso si está silenciado.
  if ((fecha.minute() == 0 || fecha.minute() == 30) && evento != ultimoEvento)
  {
    ultimoEvento = evento;
    if (puedeSonar)
    {
      if (fecha.minute() == 0)
      {
        resultado = Evento::Aviso;
        char ruta[64];
        snprintf(ruta, sizeof(ruta), "/audio/clock/hora_%02u.wav", static_cast<unsigned>(fecha.hour()));
        encolarAviso(ruta, false, true);
      }
      else
        resultado = Evento::MediaHora;
    }
  }
  return resultado;
}
