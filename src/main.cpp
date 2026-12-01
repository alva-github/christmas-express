#include <Arduino.h>
#include "StorageManager.h"

StorageManager storage;

void setup()
{
  Serial.begin(115200);
}

void loop()
{
  // Ejecutar la prueba una sola vez tras cinco segundos.
  static bool tested = false;

  if (!tested && millis() >= 5000)
  {
    tested = true;

    Serial.println("\n============================");
    Serial.println(" CHRISTMAS EXPRESS");
    Serial.println(" MicroSD Diagnostics");
    Serial.println("============================");

    if (storage.begin())
    {
      storage.readFile("/test.txt");
    }
  }
}