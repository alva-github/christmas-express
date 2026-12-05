#pragma once

#include <Arduino.h>
#include <ESP_I2S.h>
#include "WavDecoder.h"

class AudioPlayer
{

public:
    bool begin();
    bool play(const char *path);
    void stop();
    void update();
    bool isPlaying() const;

    // Control de volumen
    void setVolume(uint8_t volume);
    uint8_t getVolume() const;

    // Configuración de fundidos
    void setFade(uint32_t fadeInMs, uint32_t fadeOutMs);

private:
    static constexpr int PIN_BCLK = 15;
    static constexpr int PIN_LRC = 16;
    static constexpr int PIN_DOUT = 17;

    static constexpr uint32_t SAMPLE_RATE = 44100;
    static constexpr size_t BUFFER_SIZE = 256;

    I2SClass i2s;
    WavDecoder decoder;

    int16_t monoBuffer[BUFFER_SIZE];
    int16_t stereoBuffer[BUFFER_SIZE * 2];

    bool initialized = false;
    bool playing = false;

    uint8_t volume = 25;

    uint32_t fadeInSamples = 0;
    uint32_t fadeOutSamples = 0;

    uint32_t totalSamples = 0;
    uint32_t samplesPlayed = 0;

    float calculateGain(uint32_t position) const;
};