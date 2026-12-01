#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

/**
 * Gestiona el almacenamiento mediante tarjeta microSD.
 */
class StorageManager
{
public:
    bool begin();
    bool readFile(const char *path);

private:
    // Asignación de pines SPI
    static constexpr int PIN_CS = 10;
    static constexpr int PIN_MOSI = 11;
    static constexpr int PIN_CLK = 12;
    static constexpr int PIN_MISO = 13;

    bool initialized = false;
};