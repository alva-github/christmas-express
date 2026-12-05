#include "AudioPlayer.h"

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

    Serial.println("I2S initialized successfully");

    return true;
}

void AudioPlayer::setVolume(uint8_t value)
{

    volume = constrain(value, 0, 100);

    Serial.printf("Volume: %u%%\n", volume);
}

uint8_t AudioPlayer::getVolume() const
{

    return volume;
}

void AudioPlayer::setFade(
    uint32_t fadeInMs,
    uint32_t fadeOutMs)
{

    fadeInSamples =
        static_cast<uint64_t>(SAMPLE_RATE) * fadeInMs / 1000;

    fadeOutSamples =
        static_cast<uint64_t>(SAMPLE_RATE) * fadeOutMs / 1000;

    Serial.printf("Fade in: %u ms\n", fadeInMs);
    Serial.printf("Fade out: %u ms\n", fadeOutMs);
}

bool AudioPlayer::play(const char *path)
{

    if (!initialized)
    {
        return false;
    }

    stop();

    if (!decoder.open(path))
    {
        return false;
    }

    const WavInfo &info = decoder.getInfo();

    totalSamples = info.dataSize / sizeof(int16_t);
    samplesPlayed = 0;

    playing = true;

    Serial.printf("Playing: %s\n", path);

    Serial.printf("Duration: %.2f seconds\n",
                  decoder.getDuration());

    return true;
}

void AudioPlayer::stop()
{

    decoder.close();

    playing = false;
    samplesPlayed = 0;
    totalSamples = 0;
}

bool AudioPlayer::isPlaying() const
{

    return playing;
}

float AudioPlayer::calculateGain(uint32_t position) const
{

    if (totalSamples == 0 || position >= totalSamples)
    {
        return 0.0f;
    }

    float gain = 1.0f;

    // Fade in
    if (fadeInSamples > 0 && position < fadeInSamples)
    {

        gain = static_cast<float>(position) /
               fadeInSamples;
    }

    // Fade out
    uint32_t remainingSamples =
        totalSamples - 1 - position;

    if (fadeOutSamples > 0 &&
        remainingSamples < fadeOutSamples)
    {

        float fadeOutGain =
            static_cast<float>(remainingSamples) /
            fadeOutSamples;

        gain = min(gain, fadeOutGain);
    }

    // Aplicar volumen máximo
    return gain * (volume / 100.0f);
}

void AudioPlayer::update()
{

    if (!initialized || !playing)
    {
        return;
    }

    size_t samplesRead = decoder.readSamples(
        monoBuffer,
        BUFFER_SIZE);

    if (samplesRead == 0)
    {

        if (samplesPlayed < totalSamples)
        {
            Serial.println("ERROR: Audio read failed");
        }
        else
        {
            Serial.println("Audio stream ended");
        }

        stop();
        return;
    }

    for (size_t i = 0; i < samplesRead; i++)
    {

        // Calcular ganancia para cada muestra
        float gain = calculateGain(samplesPlayed + i);

        // Aplicar volumen y fundidos
        int16_t sample = static_cast<int16_t>(
            monoBuffer[i] * gain);

        // Duplicar en ambos canales I2S
        stereoBuffer[i * 2] = sample;
        stereoBuffer[i * 2 + 1] = sample;
    }

    size_t bytesToWrite =
        samplesRead * 2 * sizeof(int16_t);

    size_t bytesWritten = i2s.write(
        reinterpret_cast<uint8_t *>(stereoBuffer),
        bytesToWrite);

    if (bytesWritten != bytesToWrite)
    {

        Serial.println("ERROR: Incomplete I2S write");

        stop();
        return;
    }

    samplesPlayed += samplesRead;
}