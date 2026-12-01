#include "AudioPlayer.h"
#include <math.h>

/**
 * Inicializa la interfaz digital I2S.
 */
bool AudioPlayer::begin()
{
    Serial.println("Initializing I2S audio...");

    i2s.setPins(PIN_BCLK, PIN_LRC, PIN_DOUT);

    initialized = i2s.begin(
        I2S_MODE_STD,
        SAMPLE_RATE,
        I2S_DATA_BIT_WIDTH_16BIT,
        I2S_SLOT_MODE_STEREO);

    if (!initialized)
    {
        Serial.println("ERROR: I2S initialization failed");
        return false;
    }

    startTime = millis();

    Serial.println("I2S initialized successfully");
    Serial.println("Playing 440 Hz test tone");

    return true;
}

/**
 * Genera un tono sinusoidal de prueba.
 *
 * Un segundo de sonido y dos segundos de silencio.
 */
void AudioPlayer::update()
{
    if (!initialized)
    {
        return;
    }

    constexpr float frequency = 440.0f;
    constexpr float amplitude = 1500.0f;
    constexpr float twoPi = 6.28318530718f;

    constexpr float phaseStep =
        twoPi * frequency / SAMPLE_RATE;

    const bool playing =
        ((millis() - startTime) % 3000) < 1000;

    for (size_t i = 0; i < BUFFER_SIZE; i++)
    {
        int16_t sample = 0;

        if (playing)
        {
            sample = static_cast<int16_t>(
                sinf(phase) * amplitude);

            phase += phaseStep;

            if (phase >= twoPi)
            {
                phase -= twoPi;
            }
        }

        // Mismo sonido en ambos canales I2S.
        buffer[i * 2] = sample;
        buffer[i * 2 + 1] = sample;
    }

    // Enviar el bloque de muestras al amplificador.
    i2s.write(
        reinterpret_cast<uint8_t *>(buffer),
        sizeof(buffer));
}