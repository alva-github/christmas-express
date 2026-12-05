#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <ESP_I2S.h>

// =====================================
// PINES
// =====================================

// MicroSD
#define SD_CS 10
#define SD_MOSI 11
#define SD_SCK 12
#define SD_MISO 13

// Amplificador MAX98357A
#define I2S_BCLK 15
#define I2S_LRC 16
#define I2S_DOUT 17

// Iluminación
#define FAROLA_PIN 4
#define CHIMENEA_PIN 5

// =====================================
// CONFIGURACIÓN GENERAL
// =====================================

const uint32_t INTERVALO_AUDIO = 120000;
const uint32_t TIEMPO_EXTRA_FAROLA = 60000;

const uint32_t FADE_IN_MS = 6000;
const uint32_t FADE_OUT_MS = 12000;

const float VOLUMEN = 0.50f;

const uint32_t SAMPLE_RATE = 44100;

const char *audioPath =
    "/audio/trains/locomotive.wav";

// =====================================
// CONFIGURACIÓN ILUMINACIÓN
// =====================================

const uint32_t PWM_FREQ = 5000;
const uint8_t PWM_RESOLUTION = 8;

const uint8_t BRILLO_FAROLA = 255;

// Efecto vela
const uint8_t CHIMENEA_BRILLO_MIN = 60;
const uint8_t CHIMENEA_BRILLO_MAX = 255;

const uint32_t CHIMENEA_INTERVALO_MIN = 40;
const uint32_t CHIMENEA_INTERVALO_MAX = 150;

// Suavidad de las transiciones
const float CHIMENEA_SUAVIDAD = 0.20f;

// =====================================
// VARIABLES DE AUDIO
// =====================================

I2SClass i2s;
File audioFile;

int16_t audioBuffer[512];

uint32_t totalMuestras = 0;
uint32_t muestrasReproducidas = 0;

uint32_t ultimoInicioAudio = 0;
uint32_t finAudio = 0;

bool reproduciendo = false;
bool farolaEncendida = false;
bool sistemaListo = false;

// =====================================
// VARIABLES DE LA CHIMENEA
// =====================================

float brilloChimenea = 0;
float objetivoChimenea = 0;

uint32_t ultimoCambioChimenea = 0;
uint32_t intervaloChimenea = 40;

uint32_t ultimaActualizacionChimenea = 0;

// =====================================
// CONTROL DE LA FAROLA
// =====================================

void encenderFarola()
{

  ledcWrite(FAROLA_PIN, BRILLO_FAROLA);
  farolaEncendida = true;

  Serial.println("Farola encendida");
}

void apagarFarola()
{

  ledcWrite(FAROLA_PIN, 0);
  farolaEncendida = false;

  Serial.println("Farola apagada");
}

// =====================================
// LOCALIZAR DATOS DEL WAV
// =====================================

bool localizarDatosWav()
{

  if (!audioFile.seek(12))
  {
    return false;
  }

  char chunkId[4];
  uint32_t chunkSize;

  while (audioFile.available() >= 8)
  {

    if (audioFile.read(
            (uint8_t *)chunkId, 4) != 4)
    {
      return false;
    }

    if (audioFile.read(
            (uint8_t *)&chunkSize, 4) != 4)
    {
      return false;
    }

    if (memcmp(chunkId, "data", 4) == 0)
    {

      if (chunkSize >
          audioFile.size() - audioFile.position())
      {
        return false;
      }

      totalMuestras = chunkSize / 2;

      return totalMuestras > 0;
    }

    uint64_t siguiente =
        (uint64_t)audioFile.position() + chunkSize + (chunkSize % 2);

    if (siguiente > audioFile.size())
    {
      return false;
    }

    if (!audioFile.seek((uint32_t)siguiente))
    {
      return false;
    }
  }

  return false;
}

// =====================================
// ENVOLVENTE DE LOS FUNDIDOS
// =====================================

float calcularEnvolvente(uint32_t muestra)
{

  if (muestra >= totalMuestras)
  {
    return 0.0f;
  }

  const uint32_t muestrasFadeIn =
      SAMPLE_RATE * FADE_IN_MS / 1000;

  const uint32_t muestrasFadeOut =
      SAMPLE_RATE * FADE_OUT_MS / 1000;

  float ganancia = 1.0f;

  // Fade IN
  if (muestra < muestrasFadeIn)
  {

    ganancia =
        (float)muestra / muestrasFadeIn;
  }

  // Fade OUT
  uint32_t restantes =
      totalMuestras - muestra - 1;

  if (restantes < muestrasFadeOut)
  {

    float fadeOut =
        (float)restantes / muestrasFadeOut;

    ganancia = min(ganancia, fadeOut);
  }

  return ganancia;
}

float calcularGanancia(uint32_t muestra)
{

  return calcularEnvolvente(muestra) * VOLUMEN;
}

// =====================================
// EFECTO VELA DE LA CHIMENEA
// =====================================

void actualizarChimenea()
{

  if (!reproduciendo)
  {

    ledcWrite(CHIMENEA_PIN, 0);
    brilloChimenea = 0;

    return;
  }

  uint32_t ahora = millis();

  // Generar una intensidad aleatoria
  if (ahora - ultimoCambioChimenea >= intervaloChimenea)
  {

    ultimoCambioChimenea = ahora;

    objetivoChimenea = random(
        CHIMENEA_BRILLO_MIN,
        CHIMENEA_BRILLO_MAX + 1);

    intervaloChimenea = random(
        CHIMENEA_INTERVALO_MIN,
        CHIMENEA_INTERVALO_MAX + 1);
  }

  // Actualizar aproximadamente cada 10 ms
  if (ahora - ultimaActualizacionChimenea < 10)
  {
    return;
  }

  ultimaActualizacionChimenea = ahora;

  // Suavizar las transiciones
  brilloChimenea +=
      (objetivoChimenea - brilloChimenea) * CHIMENEA_SUAVIDAD;

  // Sincronizar con Fade IN y Fade OUT
  float envolvente = calcularEnvolvente(
      muestrasReproducidas);

  uint8_t brilloFinal = constrain(
      (int)(brilloChimenea * envolvente),
      0,
      255);

  ledcWrite(CHIMENEA_PIN, brilloFinal);
}

// =====================================
// INICIAR REPRODUCCIÓN
// =====================================

void iniciarAudio()
{

  ultimoInicioAudio = millis();

  audioFile = SD.open(audioPath);

  if (!audioFile)
  {

    Serial.println("Error abriendo WAV");
    return;
  }

  if (!localizarDatosWav())
  {

    Serial.println("Error leyendo WAV");
    audioFile.close();
    return;
  }

  muestrasReproducidas = 0;
  reproduciendo = true;

  // Reiniciar efecto de la chimenea
  brilloChimenea = 0;
  objetivoChimenea = 180;

  ultimoCambioChimenea = millis();
  ultimaActualizacionChimenea = millis();

  intervaloChimenea = 40;

  encenderFarola();

  Serial.println("Locomotora: Fade IN");
  Serial.println("Chimenea activada");

  Serial.printf(
      "Duracion: %.2f segundos\n",
      (float)totalMuestras / SAMPLE_RATE);
}

// =====================================
// FINALIZAR REPRODUCCIÓN
// =====================================

void finalizarAudio()
{

  audioFile.close();

  reproduciendo = false;
  finAudio = millis();

  ledcWrite(CHIMENEA_PIN, 0);

  brilloChimenea = 0;

  Serial.println("Audio finalizado");
  Serial.println("Chimenea apagada");
  Serial.println("Farola: 60 segundos extra");
}

// =====================================
// ACTUALIZAR AUDIO
// =====================================

void actualizarAudio()
{

  if (!reproduciendo)
  {
    return;
  }

  uint32_t restantes =
      totalMuestras - muestrasReproducidas;

  if (restantes == 0)
  {

    finalizarAudio();
    return;
  }

  size_t muestrasLeer =
      min(restantes, (uint32_t)512);

  size_t bytesLeidos = audioFile.read(
      (uint8_t *)audioBuffer,
      muestrasLeer * sizeof(int16_t));

  if (bytesLeidos < sizeof(int16_t))
  {

    finalizarAudio();
    return;
  }

  size_t muestrasLeidas =
      bytesLeidos / sizeof(int16_t);

  // Aplicar volumen y fundidos
  for (size_t i = 0; i < muestrasLeidas; i++)
  {

    float ganancia = calcularGanancia(
        muestrasReproducidas + i);

    audioBuffer[i] = (int16_t)(audioBuffer[i] * ganancia);
  }

  size_t bytesEnviar =
      muestrasLeidas * sizeof(int16_t);

  size_t bytesEscritos = i2s.write(
      (uint8_t *)audioBuffer,
      bytesEnviar);

  if (bytesEscritos != bytesEnviar)
  {

    Serial.println("Error escritura I2S");
    finalizarAudio();
    return;
  }

  muestrasReproducidas += muestrasLeidas;
}

// =====================================
// GESTIÓN DE EVENTOS
// =====================================

void actualizarEventos()
{

  uint32_t ahora = millis();

  // Apagar farola después de 60 segundos
  if (farolaEncendida &&
      !reproduciendo &&
      ahora - finAudio >= TIEMPO_EXTRA_FAROLA)
  {

    apagarFarola();
  }

  // Reproducir cada 2 minutos
  if (!reproduciendo &&
      ahora - ultimoInicioAudio >= INTERVALO_AUDIO)
  {

    iniciarAudio();
  }
}

// =====================================
// SETUP
// =====================================

void setup()
{

  Serial.begin(115200);

  randomSeed(esp_random());

  // Configurar PWM de la farola
  if (!ledcAttach(
          FAROLA_PIN,
          PWM_FREQ,
          PWM_RESOLUTION))
  {

    Serial.println("Error PWM farola");
    return;
  }

  // Configurar PWM de la chimenea
  if (!ledcAttach(
          CHIMENEA_PIN,
          PWM_FREQ,
          PWM_RESOLUTION))
  {

    Serial.println("Error PWM chimenea");
    return;
  }

  ledcWrite(FAROLA_PIN, 0);
  ledcWrite(CHIMENEA_PIN, 0);

  // Inicializar microSD
  SPI.begin(
      SD_SCK,
      SD_MISO,
      SD_MOSI,
      SD_CS);

  if (!SD.begin(SD_CS))
  {

    Serial.println("Error microSD");
    return;
  }

  Serial.println("MicroSD OK");

  // Inicializar amplificador
  i2s.setPins(
      I2S_BCLK,
      I2S_LRC,
      I2S_DOUT);

  if (!i2s.begin(
          I2S_MODE_STD,
          SAMPLE_RATE,
          I2S_DATA_BIT_WIDTH_16BIT,
          I2S_SLOT_MODE_MONO))
  {

    Serial.println("Error I2S");
    return;
  }

  Serial.println("I2S OK");
  Serial.println("Christmas Express iniciado");

  sistemaListo = true;

  iniciarAudio();
}

// =====================================
// LOOP
// =====================================

void loop()
{

  if (!sistemaListo)
  {
    return;
  }

  actualizarAudio();
  actualizarChimenea();
  actualizarEventos();
}