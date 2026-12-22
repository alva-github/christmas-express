#pragma once
#include <Arduino.h>

class Iluminacion
{
public:
  void iniciar();
  void actualizar(bool reproduciendo, float gananciaActual);
  void apagarChimenea();

private:
  uint32_t ultimoParpadeo = 0;
  uint32_t intervaloParpadeo = 60;
};
