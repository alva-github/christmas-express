#include <Arduino.h>
#include "StorageManager.h"
#include "AudioPlayer.h"

StorageManager storage;
AudioPlayer audio;

void setup()
{
  Serial.begin(115200);
  delay(5000);

  Serial.println("\n============================");
  Serial.println(" CHRISTMAS EXPRESS");
  Serial.println(" Hardware Integration Test");
  Serial.println("============================");

  // Verificar Flash
  Serial.printf("Flash: %u MB\n",
                ESP.getFlashChipSize() / 1048576);

  // Verificar PSRAM
  if (psramFound())
  {
    Serial.println("PSRAM: OK");
    Serial.printf("Total PSRAM: %u MB\n",
                  ESP.getPsramSize() / 1048576);
    Serial.printf("Free PSRAM: %u KB\n",
                  ESP.getFreePsram() / 1024);
  }
  else
  {
    Serial.println("ERROR: PSRAM not detected");
  }

  // Verificar microSD
  if (storage.begin())
  {
    storage.readFile("/test.txt");

    File file = SD.open("/audio/trains/locomotive.wav");

    if (file)
    {
      Serial.println("WAV file: FOUND");
      Serial.printf("WAV size: %lu bytes\n",
                    (unsigned long)file.size());
      file.close();
    }
    else
    {
      Serial.println("ERROR: WAV file not found");
    }
  }

  // Verificar amplificador I2S
  audio.begin();

  Serial.println("Hardware diagnostics completed.");
}

void loop()
{
  Serial.println("System running...");
  delay(3000);
}