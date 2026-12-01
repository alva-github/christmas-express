#include <Arduino.h>
#include "AudioPlayer.h"

AudioPlayer audio;

void setup()
{
  Serial.begin(115200);

  Serial.println("\n============================");
  Serial.println(" CHRISTMAS EXPRESS");
  Serial.println(" I2S Audio Diagnostics");
  Serial.println("============================");

  audio.begin();
}

void loop()
{
  audio.update();
}