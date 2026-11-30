#include <Arduino.h>

/**
 * Christmas Express - Smart Railway Station
 *
 * Hardware diagnostic test.
 */

void printHardwareInfo()
{
  Serial.println("\n================================");
  Serial.println(" CHRISTMAS EXPRESS");
  Serial.println(" Hardware Diagnostics");
  Serial.println("================================");

  // Información del procesador
  Serial.printf("Chip: %s\n", ESP.getChipModel());
  Serial.printf("Revision: %u\n", ESP.getChipRevision());
  Serial.printf("CPU cores: %u\n", ESP.getChipCores());
  Serial.printf("CPU frequency: %u MHz\n", ESP.getCpuFreqMHz());

  // Memoria Flash
  Serial.printf("Flash: %.2f MB\n",
                ESP.getFlashChipSize() / 1048576.0);

  // Memoria RAM interna
  Serial.printf("Heap total: %.2f KB\n",
                ESP.getHeapSize() / 1024.0);

  Serial.printf("Heap free: %.2f KB\n",
                ESP.getFreeHeap() / 1024.0);

  // Memoria PSRAM
  if (psramFound())
  {
    Serial.println("PSRAM status: OK");

    Serial.printf("PSRAM total: %.2f MB\n",
                  ESP.getPsramSize() / 1048576.0);

    Serial.printf("PSRAM free: %.2f MB\n",
                  ESP.getFreePsram() / 1048576.0);
  }
  else
  {
    Serial.println("ERROR: PSRAM not detected");
  }

  Serial.println("================================");
}

void setup()
{
  Serial.begin(115200);
}

void loop()
{
  // Mostrar el diagnóstico cada cinco segundos
  // sin bloquear la ejecución del programa.
  static unsigned long lastReport = 0;

  if (millis() - lastReport >= 5000)
  {
    lastReport = millis();
    printHardwareInfo();
  }
}