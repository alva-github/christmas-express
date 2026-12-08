
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <ESP_I2S.h>
#include <esp_system.h>
#include <cstring>
#include <Wire.h>
#include <RTClib.h>

// ========================================
// CONFIGURACIÓN DE PINES
// ========================================

// Tarjeta microSD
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
#define FARO_PIN 6
#define PULSADOR_PIN 7
// Reloj RTC DS3231M
#define RTC_SDA 8
#define RTC_SCL 9

RTC_DS3231 rtc;

bool rtcDisponible = false;

uint32_t ultimaLecturaRTC = 0;
const uint32_t INTERVALO_RTC = 1000;

// ========================================
// CONFIGURACIÓN GENERAL
// ========================================

const bool PRUEBA_AL_ARRANCAR = true;
const float VOLUMEN_NOCTURNO = 0.30f;
float volumenHorario = 0.0f;
bool silencioManual = false;
bool pruebaActiva = false;
bool habitualPendiente = false;
uint32_t ultimoEvento = UINT32_MAX;
bool botonLectura = HIGH;
bool botonEstable = HIGH;
uint32_t ultimoCambioBoton = 0;

struct PerfilAudio
{
  uint32_t fadeInMs;
  uint32_t fadeOutMs;
  float volumen;
};

const PerfilAudio PERFIL_TREN = {6000, 12000, 0.50f};
const PerfilAudio PERFIL_MUSICA = {2000, 3000, 0.50f};
const PerfilAudio PERFIL_AMBIENTE = {1000, 3000, 0.50f};
const PerfilAudio PERFIL_LOCUCION = {0, 0, 1.0f};
const PerfilAudio PERFIL_JINGLES = {2000, 3000, 0.85f};

PerfilAudio perfilActual = PERFIL_TREN;

PerfilAudio seleccionarPerfil(const char *ruta)
{
  if (strncmp(ruta, "/audio/clock/", sizeof("/audio/clock/") - 1) == 0 ||
      strncmp(ruta, "/audio/announcements/", sizeof("/audio/announcements/") - 1) == 0)
    return PERFIL_LOCUCION;
  if (strncmp(ruta, "/audio/music/", sizeof("/audio/music/") - 1) == 0)
    return PERFIL_MUSICA;
  if (strncmp(ruta, "/audio/ambient/", sizeof("/audio/ambient/") - 1) == 0)
    return PERFIL_AMBIENTE;
  if (strcmp(ruta, "/audio/music/jingles_bells.wav") == 0)
    return PERFIL_JINGLES;
  return PERFIL_TREN;
}

const uint32_t SAMPLE_RATE = 44100;

// ========================================
// LISTADO DE ARCHIVOS DE AUDIO
// ========================================

const char *audioPaths[] = {

    // Sonidos ferroviarios
    "/audio/trains/locomotive.wav",
    "/audio/trains/trenmarcha.wav",

    // Locuciones
    "/audio/announcements/noel.wav",

    // Ambiente ferroviario
    "/audio/ambient/colmenar_viejo_corto.wav",

    // Música navideña
    "/audio/music/merry christmas.wav",
    "/audio/music/jingles_bells.wav"};

const int TOTAL_AUDIOS =
    sizeof(audioPaths) / sizeof(audioPaths[0]);

int ultimoAudio = -1;

// ========================================
// CONFIGURACIÓN ILUMINACIÓN
// ========================================

const uint32_t PWM_FREQ = 5000;
const uint8_t PWM_RESOLUTION = 8;

const uint8_t BRILLO_FAROLA = 255;

const uint8_t CHIMENEA_MIN = 30;
const uint8_t CHIMENEA_MAX = 220;

// ========================================
// OBJETOS Y VARIABLES DE ESTADO
// ========================================

I2SClass I2S;
File audioFile;

bool sistemaPreparado = false;
bool reproduciendo = false;

uint32_t ultimoParpadeo = 0;

uint32_t audioDataSize = 0;
uint32_t bytesReproducidos = 0;

uint32_t intervaloParpadeo = 60;

float gananciaActual = 0.0f;

int16_t audioBuffer[512];

// ========================================
// SELECCIÓN ALEATORIA
// ========================================

const char *seleccionarAudioAleatorio()
{

  int indice;

  do
  {
    indice = random(TOTAL_AUDIOS);
  } while (
      indice == ultimoAudio &&
      TOTAL_AUDIOS > 1);

  ultimoAudio = indice;

  return audioPaths[indice];
}

// ========================================
// LECTURA DE CABECERA WAV
// ========================================

uint16_t leerUInt16(File &file)
{

  uint8_t buffer[2];

  if (file.read(buffer, 2) != 2)
  {
    return 0;
  }

  return (uint16_t)buffer[0] |
         ((uint16_t)buffer[1] << 8);
}

uint32_t leerUInt32(File &file)
{

  uint8_t buffer[4];

  if (file.read(buffer, 4) != 4)
  {
    return 0;
  }

  return (uint32_t)buffer[0] |
         ((uint32_t)buffer[1] << 8) |
         ((uint32_t)buffer[2] << 16) |
         ((uint32_t)buffer[3] << 24);
}

bool localizarDatosWav(File &file)
{

  char id[4];

  if (file.read((uint8_t *)id, 4) != 4 ||
      memcmp(id, "RIFF", 4) != 0)
  {
    return false;
  }

  file.seek(8);

  if (file.read((uint8_t *)id, 4) != 4 ||
      memcmp(id, "WAVE", 4) != 0)
  {
    return false;
  }

  bool formatoValido = false;

  while (file.available() >= 8)
  {

    if (file.read((uint8_t *)id, 4) != 4)
    {
      return false;
    }

    uint32_t chunkSize = leerUInt32(file);
    uint32_t inicioChunk = file.position();

    if (chunkSize > file.size() - inicioChunk)
    {
      return false;
    }

    if (memcmp(id, "fmt ", 4) == 0)
    {

      if (chunkSize < 16)
      {
        return false;
      }

      uint16_t formato = leerUInt16(file);
      uint16_t canales = leerUInt16(file);
      uint32_t frecuencia = leerUInt32(file);

      leerUInt32(file); // Byte rate
      leerUInt16(file); // Block align

      uint16_t bits = leerUInt16(file);

      formatoValido =
          formato == 1 &&
          canales == 1 &&
          frecuencia == SAMPLE_RATE &&
          bits == 16;

      if (!formatoValido)
      {

        Serial.println(
            "ERROR: Formato WAV incompatible");

        Serial.printf(
            "Formato: %u, canales: %u, "
            "frecuencia: %lu, bits: %u\n",
            formato,
            canales,
            (unsigned long)frecuencia,
            bits);

        return false;
      }
    }

    if (memcmp(id, "data", 4) == 0)
    {

      if (!formatoValido)
      {
        return false;
      }

      audioDataSize = chunkSize & ~1UL;

      return audioDataSize > 0;
    }

    uint32_t siguiente =
        inicioChunk + chunkSize + (chunkSize % 2);

    if (siguiente > file.size() ||
        !file.seek(siguiente))
    {
      return false;
    }
  }

  return false;
}

// ========================================
// EFECTO CHIMENEA TIPO VELA
// ========================================

void actualizarChimenea()
{

  if (!reproduciendo)
  {

    ledcWrite(CHIMENEA_PIN, 0);

    return;
  }

  uint32_t ahora = millis();

  if (ahora - ultimoParpadeo >= intervaloParpadeo)
  {

    ultimoParpadeo = ahora;

    intervaloParpadeo = random(25, 100);

    int brillo = random(
        CHIMENEA_MIN,
        CHIMENEA_MAX + 1);

    brillo = (int)(brillo * gananciaActual);

    ledcWrite(CHIMENEA_PIN, brillo);
  }
}

// ========================================
// INICIAR REPRODUCCIÓN
// ========================================

bool iniciarAudio(const char *ruta)
{

  Serial.println();
  Serial.println("================================");
  Serial.print("Reproduciendo: ");
  Serial.println(ruta);
  Serial.println("================================");

  audioFile = SD.open(ruta, FILE_READ);

  if (!audioFile)
  {

    Serial.println(
        "ERROR: No se puede abrir el archivo");

    return false;
  }

  if (!localizarDatosWav(audioFile))
  {

    Serial.println(
        "ERROR: WAV incompatible o sin datos");

    audioFile.close();

    return false;
  }

  perfilActual = seleccionarPerfil(ruta);
  Serial.printf("Perfil: entrada %lu ms, salida %lu ms, volumen %.0f%%\n",
                (unsigned long)perfilActual.fadeInMs,
                (unsigned long)perfilActual.fadeOutMs,
                perfilActual.volumen * 100.0f);

  bytesReproducidos = 0;
  gananciaActual = perfilActual.fadeInMs == 0 ? 1.0f : 0.0f;

  reproduciendo = true;

  Serial.println("Audio iniciado correctamente");

  return true;
}

// ========================================
// FINALIZAR REPRODUCCIÓN
// ========================================

void finalizarAudio()
{

  audioFile.close();

  reproduciendo = false;

  gananciaActual = 0.0f;

  ledcWrite(CHIMENEA_PIN, 0);

  Serial.println("Reproducción finalizada");
}

// ========================================
// CÁLCULO DEL FUNDIDO
// ========================================

float calcularGanancia(uint32_t posicionBytes)
{

  const float bytesPorSegundo =
      SAMPLE_RATE * sizeof(int16_t);

  float transcurridoMs =
      posicionBytes * 1000.0f / bytesPorSegundo;

  float restanteMs =
      (audioDataSize - posicionBytes) *
      1000.0f / bytesPorSegundo;

  float ganancia = 1.0f;

  // Fade de entrada
  if (perfilActual.fadeInMs > 0 && transcurridoMs < perfilActual.fadeInMs)
  {

    ganancia = transcurridoMs / perfilActual.fadeInMs;
  }

  // Fade de salida
  if (perfilActual.fadeOutMs > 0 && restanteMs < perfilActual.fadeOutMs)
  {

    float fadeOut = restanteMs / perfilActual.fadeOutMs;

    ganancia = min(ganancia, fadeOut);
  }

  return constrain(ganancia, 0.0f, 1.0f);
}

// ========================================
// PROCESAR AUDIO
// ========================================

void procesarAudio()
{

  if (!reproduciendo)
  {
    return;
  }

  uint32_t restantes =
      audioDataSize - bytesReproducidos;

  if (restantes == 0)
  {

    finalizarAudio();

    return;
  }

  size_t cantidad = min(
      (uint32_t)sizeof(audioBuffer),
      restantes);

  int bytesLeidos = audioFile.read(
      (uint8_t *)audioBuffer,
      cantidad);

  if (bytesLeidos <= 0 || bytesLeidos % 2 != 0)
  {

    finalizarAudio();

    return;
  }

  int muestras = bytesLeidos / sizeof(int16_t);

  for (int i = 0; i < muestras; i++)
  {

    uint32_t posicion =
        bytesReproducidos + i * sizeof(int16_t);

    gananciaActual = calcularGanancia(posicion);

    float ganancia = gananciaActual * perfilActual.volumen *
                     (silencioManual ? 0.0f : (pruebaActiva && volumenHorario == 0.0f ? 1.0f : volumenHorario));

    audioBuffer[i] = (int16_t)(audioBuffer[i] * ganancia);
  }

  size_t enviados = I2S.write(
      (uint8_t *)audioBuffer,
      bytesLeidos);

  if (enviados != (size_t)bytesLeidos)
  {

    Serial.println("ERROR: Escritura I2S incompleta");

    finalizarAudio();

    return;
  }

  bytesReproducidos += bytesLeidos;

  if (bytesReproducidos >= audioDataSize)
  {

    finalizarAudio();
  }
}

// ========================================
// RELOJ RTC DS3231M
// ========================================

void inicializarRTC()
{
  Wire.begin(RTC_SDA, RTC_SCL);

  if (!rtc.begin())
  {
    Serial.println("ERROR: RTC no detectado");
    return;
  }

  rtcDisponible = true;

  Serial.println("RTC DS3231M OK");

  if (rtc.lostPower())
  {
    Serial.println("AVISO: Comprobar fecha y hora del RTC");
    rtcDisponible = false;
  }

  // así ponemos el reloj del RTC en hora con la del MAC
  /* if (rtc.lostPower())
  {
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));

    Serial.println("RTC ajustado a la fecha y hora de compilacion");
  } */
}

void actualizarRTC()
{
  if (!rtcDisponible)
  {
    return;
  }

  uint32_t ahora = millis();

  if (ahora - ultimaLecturaRTC < INTERVALO_RTC)
  {
    return;
  }

  ultimaLecturaRTC = ahora;

  DateTime fecha = rtc.now();
  volumenHorario = fecha.hour() < 8 ? 0.0f : fecha.hour() >= 22 ? VOLUMEN_NOCTURNO
                                                                : 1.0f;

  // Registrar cada evento una sola vez, incluso si está silenciado.
  if (fecha.minute() == 0 || fecha.minute() == 30)
  {
    uint32_t evento = fecha.unixtime() / 60;
    if (evento != ultimoEvento)
    {
      ultimoEvento = evento;
      if (sistemaPreparado && !silencioManual && volumenHorario > 0.0f)
      {
        // Prioridad al horario frente a una reproducción anterior.
        if (reproduciendo)
          finalizarAudio();
        pruebaActiva = false;
        habitualPendiente = false;
        if (fecha.minute() == 0)
        {
          char ruta[40];
          snprintf(ruta, sizeof(ruta), "/audio/clock/hora_%02u.wav", (unsigned)fecha.hour());
          habitualPendiente = iniciarAudio(ruta);
          if (!habitualPendiente)
            iniciarAudio(seleccionarAudioAleatorio());
        }
        else
          iniciarAudio(seleccionarAudioAleatorio());
      }
    }
  }

  Serial.printf(
      "[RTC] %02d/%02d/%04d - %02d:%02d:%02d\n",
      fecha.day(),
      fecha.month(),
      fecha.year(),
      fecha.hour(),
      fecha.minute(),
      fecha.second());
}

// ========================================
// SETUP
// ========================================

void setup()
{

  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("CHRISTMAS EXPRESS");
  Serial.println("Sistema de audio e iluminación");

  randomSeed(esp_random());

  // Inicializar reloj RTC
  inicializarRTC();
  pinMode(PULSADOR_PIN, INPUT_PULLUP);

  // Inicializar iluminación
  ledcAttach(
      FAROLA_PIN,
      PWM_FREQ,
      PWM_RESOLUTION);

  ledcAttach(
      CHIMENEA_PIN,
      PWM_FREQ,
      PWM_RESOLUTION);

  // Farola permanentemente encendida
  ledcWrite(FAROLA_PIN, BRILLO_FAROLA);
  ledcWrite(CHIMENEA_PIN, 0);

  // Encender permanentemente el faro delantero
  pinMode(FARO_PIN, OUTPUT);
  digitalWrite(FARO_PIN, HIGH);

  // Inicializar microSD
  SPI.begin(
      SD_SCK,
      SD_MISO,
      SD_MOSI,
      SD_CS);

  if (!SD.begin(SD_CS))
  {

    Serial.println("ERROR: Tarjeta SD");

    return;
  }

  Serial.println("Tarjeta SD OK");

  // Comprobar archivos disponibles
  for (int i = 0; i < TOTAL_AUDIOS; i++)
  {

    Serial.print(
        SD.exists(audioPaths[i]) ? "[OK] " : "[ERROR] ");

    Serial.println(audioPaths[i]);
  }

  // Inicializar amplificador I2S
  I2S.setPins(
      I2S_BCLK,
      I2S_LRC,
      I2S_DOUT);

  if (!I2S.begin(
          I2S_MODE_STD,
          SAMPLE_RATE,
          I2S_DATA_BIT_WIDTH_16BIT,
          I2S_SLOT_MODE_MONO))
  {

    Serial.println("ERROR: Inicialización I2S");

    return;
  }

  Serial.println("Amplificador I2S OK");

  sistemaPreparado = true;

  Serial.println("Sistema preparado");

  // Leer el horario antes de la prueba de arranque.
  if (rtcDisponible)
  {
    DateTime fecha = rtc.now();
    volumenHorario = fecha.hour() < 8 ? 0.0f : fecha.hour() >= 22 ? VOLUMEN_NOCTURNO
                                                                  : 1.0f;
    // Si arrancamos durante un minuto programado, no duplicarlo.
    if (PRUEBA_AL_ARRANCAR)
      ultimoEvento = fecha.unixtime() / 60;
  }
  if (PRUEBA_AL_ARRANCAR)
    pruebaActiva = iniciarAudio(seleccionarAudioAleatorio());
}

void actualizarPulsador()
{
  bool lectura = digitalRead(PULSADOR_PIN);
  uint32_t ahora = millis();
  if (lectura != botonLectura)
  {
    botonLectura = lectura;
    ultimoCambioBoton = ahora;
  }
  if (lectura != botonEstable && ahora - ultimoCambioBoton >= 40)
  {
    botonEstable = lectura;
    if (botonEstable == LOW)
    {
      silencioManual = !silencioManual;
      Serial.println(silencioManual ? "Sonido silenciado" : "Sonido habilitado");
    }
  }
}

void loop()
{
  actualizarPulsador();
  actualizarRTC();
  if (!sistemaPreparado)
    return;

  if (silencioManual || (!pruebaActiva && volumenHorario == 0.0f))
  {
    if (reproduciendo)
      finalizarAudio();
    habitualPendiente = false;
    pruebaActiva = false;
    actualizarChimenea();
    return;
  }

  procesarAudio();
  if (!reproduciendo)
  {
    pruebaActiva = false;
    if (habitualPendiente)
    {
      habitualPendiente = false;
      iniciarAudio(seleccionarAudioAleatorio());
    }
  }
  actualizarChimenea();
}
