#include "WavDecoder.h"
#include <SD.h>
#include <cstring>

bool WavDecoder::open(const char *path)
{

    close();

    file = SD.open(path, FILE_READ);

    if (!file)
    {
        Serial.println("ERROR: Cannot open WAV file");
        return false;
    }

    if (!parseHeader())
    {
        Serial.println("ERROR: Invalid or unsupported WAV");
        close();
        return false;
    }

    bytesRemaining = info.dataSize;

    Serial.println("WAV decoder initialized successfully");

    return true;
}

void WavDecoder::close()
{

    if (file)
    {
        file.close();
    }

    info = WavInfo{};
    bytesRemaining = 0;
}

bool WavDecoder::isOpen()
{
    return static_cast<bool>(file);
}

bool WavDecoder::hasData()
{
    return isOpen() && bytesRemaining > 0;
}

uint16_t WavDecoder::readUint16()
{

    uint8_t bytes[2] = {};

    file.read(bytes, 2);

    return static_cast<uint16_t>(bytes[0]) |
           (static_cast<uint16_t>(bytes[1]) << 8);
}

uint32_t WavDecoder::readUint32()
{

    uint8_t bytes[4] = {};

    file.read(bytes, 4);

    return static_cast<uint32_t>(bytes[0]) |
           (static_cast<uint32_t>(bytes[1]) << 8) |
           (static_cast<uint32_t>(bytes[2]) << 16) |
           (static_cast<uint32_t>(bytes[3]) << 24);
}

bool WavDecoder::parseHeader()
{

    char id[4];

    // Comprobar identificador RIFF
    if (file.read(reinterpret_cast<uint8_t *>(id), 4) != 4 ||
        memcmp(id, "RIFF", 4) != 0)
    {
        return false;
    }

    uint32_t riffSize = readUint32();
    uint64_t riffEnd = static_cast<uint64_t>(riffSize) + 8;

    if (riffEnd > file.size() || riffEnd < 12)
    {
        return false;
    }

    // Comprobar identificador WAVE
    if (file.read(reinterpret_cast<uint8_t *>(id), 4) != 4 ||
        memcmp(id, "WAVE", 4) != 0)
    {
        return false;
    }

    bool formatFound = false;
    bool dataFound = false;

    // Buscar los bloques del archivo
    while (file.position() + 8 <= riffEnd)
    {

        if (file.read(reinterpret_cast<uint8_t *>(id), 4) != 4)
        {
            return false;
        }

        uint32_t chunkSize = readUint32();
        uint32_t chunkStart = file.position();

        uint64_t nextChunk =
            static_cast<uint64_t>(chunkStart) +
            chunkSize + (chunkSize & 1);

        if (nextChunk > riffEnd)
        {
            return false;
        }

        // Bloque de formato
        if (memcmp(id, "fmt ", 4) == 0)
        {

            if (chunkSize < 16)
            {
                return false;
            }

            info.audioFormat = readUint16();
            info.channels = readUint16();
            info.sampleRate = readUint32();

            uint32_t byteRate = readUint32();
            uint16_t blockAlign = readUint16();

            info.bitsPerSample = readUint16();

            // Formato admitido inicialmente
            if (info.audioFormat != 1 ||
                info.channels != 1 ||
                info.bitsPerSample != 16 ||
                info.sampleRate != 44100 ||
                blockAlign != 2 ||
                byteRate != 88200)
            {
                return false;
            }

            formatFound = true;
        }

        // Bloque de muestras de audio
        else if (memcmp(id, "data", 4) == 0)
        {

            info.dataOffset = chunkStart;
            info.dataSize = chunkSize;

            dataFound = true;
        }

        if (formatFound && dataFound)
        {
            break;
        }

        // Saltar bloques adicionales y su relleno
        if (!file.seek(static_cast<uint32_t>(nextChunk)))
        {
            return false;
        }
    }

    if (!formatFound || !dataFound ||
        info.dataSize == 0 || info.dataSize % 2 != 0)
    {
        return false;
    }

    // Posicionar el archivo al comienzo del audio
    return file.seek(info.dataOffset);
}

size_t WavDecoder::readSamples(
    int16_t *buffer,
    size_t maxSamples)
{

    if (!hasData() || buffer == nullptr || maxSamples == 0)
    {
        return 0;
    }

    size_t samplesToRead = bytesRemaining / sizeof(int16_t);

    if (samplesToRead > maxSamples)
    {
        samplesToRead = maxSamples;
    }

    size_t bytesToRead = samplesToRead * sizeof(int16_t);

    size_t bytesRead = file.read(
        reinterpret_cast<uint8_t *>(buffer),
        bytesToRead);

    if (bytesRead != bytesToRead)
    {
        Serial.println("ERROR: Incomplete WAV read");
        bytesRemaining = 0;
        return 0;
    }

    bytesRemaining -= bytesRead;

    return bytesRead / sizeof(int16_t);
}

const WavInfo &WavDecoder::getInfo() const
{
    return info;
}

float WavDecoder::getDuration() const
{

    if (info.sampleRate == 0)
    {
        return 0.0f;
    }

    return static_cast<float>(info.dataSize) /
           (info.sampleRate *
            info.channels *
            (info.bitsPerSample / 8));
}