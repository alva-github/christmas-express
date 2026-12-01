#pragma once

#include <Arduino.h>
#include <ESP_I2S.h>

/**
 * Gestiona la salida digital de audio mediante I2S.
 */
class AudioPlayer
{
public:
    bool begin();
    void update();

private:
    // Pines del amplificador MAX98357A
    static constexpr int PIN_BCLK = 15;
    static constexpr int PIN_LRC = 16;
    static constexpr int PIN_DOUT = 17;

    static constexpr uint32_t SAMPLE_RATE = 44100;
    static constexpr size_t BUFFER_SIZE = 256;

    I2SClass i2s;

    int16_t buffer[BUFFER_SIZE * 2];

    bool initialized = false;
    float phase = 0.0f;

    uint32_t startTime = 0;
};