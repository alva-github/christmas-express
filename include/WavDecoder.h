#pragma once

#include <Arduino.h>
#include <FS.h>

struct WavInfo
{
    uint16_t audioFormat = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataOffset = 0;
    uint32_t dataSize = 0;
};

class WavDecoder
{

public:
    bool open(const char *path);
    void close();

    bool isOpen();
    bool hasData();

    size_t readSamples(int16_t *buffer, size_t maxSamples);

    const WavInfo &getInfo() const;
    float getDuration() const;

private:
    File file;
    WavInfo info;

    uint32_t bytesRemaining = 0;

    bool parseHeader();

    uint16_t readUint16();
    uint32_t readUint32();
};