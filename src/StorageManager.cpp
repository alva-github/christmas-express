#include "StorageManager.h"

/**
 * Inicializa el bus SPI y la tarjeta microSD.
 */
bool StorageManager::begin()
{
    Serial.println("Initializing microSD...");

    SPI.begin(PIN_CLK, PIN_MISO, PIN_MOSI, PIN_CS);

    // Frecuencia inicial conservadora: 4 MHz
    if (!SD.begin(PIN_CS, SPI, 4000000))
    {
        Serial.println("ERROR: microSD initialization failed");
        return false;
    }

    if (SD.cardType() == CARD_NONE)
    {
        Serial.println("ERROR: No microSD card detected");
        return false;
    }

    initialized = true;

    Serial.println("MicroSD initialized successfully");

    Serial.printf("Card size: %.2f MB\n",
                  SD.cardSize() / 1048576.0);

    return true;
}

/**
 * Lee un archivo y muestra su contenido por el puerto serie.
 */
bool StorageManager::readFile(const char *path)
{
    if (!initialized)
    {
        Serial.println("ERROR: Storage not initialized");
        return false;
    }

    File file = SD.open(path, FILE_READ);

    if (!file || file.isDirectory())
    {
        Serial.println("ERROR: Cannot open file");
        return false;
    }

    Serial.printf("Reading file: %s\n", path);

    while (file.available())
    {
        Serial.write(file.read());
    }

    file.close();

    Serial.println("\nFile reading completed");

    return true;
}