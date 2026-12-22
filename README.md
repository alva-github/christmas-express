# Christmas Express

Maqueta de tren navideño con efectos de luces y sonido.

Firmware para una locomotora navideña con **ESP32-S3**. Reproduce sonidos de tren, música y avisos desde una microSD, controla tres luces y permite iniciar un concurso musical o una ronda de chistes con un solo pulsador.

![Maqueta de Christmas Express con la locomotora bajo el reloj y el andén iluminado frente a la taquilla](docs/imagenes/christmas-express.jpeg)

[Primer arranque](#primer-arranque) · [Esquemas](#esquemas-del-circuito) · [Pulsador](#pulsador) · [Audio](#audio-en-la-microsd) · [Horarios](#horarios-y-prioridades) · [Arquitectura](#arquitectura) · [Diagnóstico](#diagnóstico)

## Primer arranque

El proyecto usa Arduino y PlatformIO. El entorno `esp32-s3-devkitc-1` de [platformio.ini](platformio.ini) configura 16 MB de flash, memoria `qio_opi`, PSRAM y la biblioteca Adafruit RTClib.

1. Abre en PlatformIO la carpeta que contiene `platformio.ini`.
2. Comprueba las conexiones de la tabla inferior. Para reproducir audio necesitas una microSD y una salida de audio I²S. El reloj DS3231 permite programar los avisos.
3. Copia la carpeta `audio/` a la raíz de la tarjeta y completa los [archivos de sonido](#audio-en-la-microsd). La carga del firmware y la copia de los WAV son operaciones independientes.
4. Si quieres sincronizar el reloj por internet, configura el [Wi-Fi opcional](#reloj-y-wi-fi) antes de compilar.
5. Conecta la placa por USB y ejecuta estos comandos desde la terminal de PlatformIO, en la raíz del proyecto.

```sh
pio run
pio run --target upload
pio device monitor --baud 115200
```

El primer comando compila, el segundo graba la placa y el tercero abre el monitor serie. Reinicia la placa con el monitor abierto para ver el arranque completo.

**Qué esperar al encender.** La farola y el faro quedan encendidos. Tras inicializar la microSD y la salida I²S aparece `Sistema preparado`. Por defecto, el tren intenta reproducir una pista aleatoria. La chimenea parpadea durante la reproducción y se apaga al terminar.

> El repositorio incluye únicamente [trenmarcha.wav](audio/trains/trenmarcha.wav). Con esa pista sola, la prueba aleatoria puede elegir un archivo ausente. Para comprobar el audio de forma reproducible, usa el [modo de diagnóstico](#diagnóstico).

### Conexiones

| Componente | GPIO del ESP32-S3 | Señal |
| --- | --- | --- |
| Farola | 4 | PWM a brillo máximo |
| Chimenea | 5 | PWM con parpadeo y fundido |
| Faro delantero | 6 | Salida digital en nivel alto |
| Pulsador | 7 | Entrada con resistencia interna de subida, pulsación a GND |
| Reloj DS3231 | 8, 9 | SDA, SCL |
| microSD por SPI | 10, 11, 12, 13 | CS, MOSI, SCK, MISO |
| Amplificador I²S | 15, 16, 17 | BCLK, LRC, DOUT del ESP32 hacia DIN del amplificador |

## Esquemas del circuito

### CE–01 · Conexiones del ESP32-S3

![Señales entre el ESP32-S3, las luces, el pulsador, el MAX98357A, la microSD y el DS3231M](docs/esquemas/Christmas-Express.png)

[Ver PNG a tamaño completo](docs/esquemas/Christmas-Express.png) · [Abrir SVG editable](docs/esquemas/Christmas-Express.svg)

### CE–02 · Alimentación, iluminación y audio

![Alimentación de los módulos, resistencias de los LED y conexión del altavoz](docs/esquemas/Christmas-Express-02.png)

[Ver PNG a tamaño completo](docs/esquemas/Christmas-Express-02.png) · [Abrir SVG editable](docs/esquemas/Christmas-Express-02.svg)

La revisión A señala los valores y conexiones pendientes de verificar en la maqueta. Las guirnaldas de microLED quedan fuera de esta revisión.

## Pulsador

| Gesto | Resultado |
| --- | --- |
| 1 clic | Detiene el archivo actual. Si hay un espectáculo, continúa en la fase siguiente. |
| 2 clics | Inicia el concurso musical. |
| 3 clics | Inicia la ronda de chistes. |
| 4 clics | Vuelve al modo normal. Una locución horaria o especial en curso puede terminar. |
| Mantener 2 segundos | Activa o desactiva el silencio manual. |

El firmware filtra rebotes durante 50 ms y espera 400 ms tras soltar el botón para contar los clics. Una pulsación larga cancela la secuencia de clics pendiente.

**Silencio manual.** Detiene la pista, vacía los avisos pendientes y descarta los que coincidan con el silencio. Al recuperar el sonido, el espectáculo conserva el tiempo de espera que quedaba. La pista interrumpida no se rebobina. Iniciar un espectáculo distinto también desactiva el silencio.

### Espectáculos

| Modo | Rondas | Secuencia de cada ronda |
| --- | ---: | --- |
| Concurso musical | 15 | Presentación → fragmento musical → 30 s para responder → respuesta → premio |
| Chistes | 9 | Entradilla → chiste |

La primera ronda puede comenzar en cuanto el reproductor quede libre. Las siguientes se programan cada **4 minutos desde el inicio de la ronda anterior**. Al terminar la última, el tren vuelve al modo normal.

El concurso baraja por separado las presentaciones, las canciones y los premios. Cada canción conserva su respuesta por número. Los 30 segundos empiezan cuando termina o se detiene el fragmento. Si el archivo del fragmento no se puede abrir, se omiten la respuesta y el premio de esa ronda.

## Audio en la microSD

[WavDecoder](src/WavDecoder.cpp) admite **WAV PCM de 16 bits, mono, a 44 100 Hz**. También valida la cabecera RIFF, la alineación de 2 bytes por muestra y la tasa de 88 200 bytes por segundo. Cambiar la extensión de un MP3 a WAV no convierte su contenido.

Las rutas se leen desde la raíz de la tarjeta. Conserva los espacios, los guiones bajos y los ceros iniciales.

```text
/audio/
├── trains/
│   ├── locomotive.wav
│   └── trenmarcha.wav
├── announcements/
│   └── noel.wav
├── ambient/
│   └── colmenar_viejo_corto.wav
├── music/
│   ├── merry christmas.wav
│   └── jingles_bells.wav
├── clock/
│   └── hora_00.wav … hora_23.wav
├── special/
│   └── archivos del calendario especial
└── concurso/
    ├── presentaciones/  presentacion_01.wav … presentacion_15.wav
    ├── canciones/       cancion_01.wav … cancion_15.wav
    ├── respuestas/      respuesta_01.wav … respuesta_15.wav
    ├── premios/         premio_01.wav … premio_15.wav
    ├── entradillas/     entrada_01.wav … entrada_09.wav
    └── chistes/         chiste_01.wav … chiste_09.wav
```

Las seis pistas de las cuatro primeras carpetas forman el repertorio habitual. El programa selecciona una al azar y evita repetir la selección anterior. Para ampliar el repertorio, copia el WAV y añade su ruta a `audioPaths` en [ChristmasExpress.cpp](src/ChristmasExpress.cpp).

### Volumen y fundidos

[AudioPlayer](src/AudioPlayer.cpp) selecciona el perfil según la ruta. Los porcentajes indican el volumen del perfil antes de aplicar el multiplicador general `volumenHorario`, cuyo valor inicial es `1.0`.

| Contenido | Entrada | Salida | Volumen |
| --- | ---: | ---: | ---: |
| Tren y rutas sin perfil específico | 6 s | 12 s | 50 % |
| Música | 2 s | 3 s | 50 % |
| Ambiente | 1 s | 3 s | 50 % |
| Noel | 0 s | 0 s | 50 % |
| Fragmentos del concurso | 0 s | 1,5 s | 50 % |
| Horas, especiales y demás locuciones | 0 s | 0 s | 100 % |

Actualmente `jingles_bells.wav` usa el perfil general de música. La regla de la carpeta se evalúa antes que la del perfil específico `PERFIL_JINGLES`.

## Horarios y prioridades

| Momento | Modo normal | Durante un espectáculo |
| --- | --- | --- |
| En punto | Locución de la hora y después una pista habitual | Solo la locución, entre archivos |
| A la media hora | Una pista habitual | Se omite la pista habitual |
| Fecha especial | Aviso especial con prioridad sobre la hora | Aviso especial entre archivos |

En modo normal, un aviso puede interrumpir una pista habitual. Una locución programada que ya está sonando termina antes de la siguiente. La cola admite **16 avisos** y conserva el orden de llegada dentro de cada prioridad. Si está llena, descarta el nuevo aviso y lo comunica por el puerto serie.

Por ejemplo, el 25 de diciembre a medianoche, en modo normal y con sonido activo, se reproduce primero `navidad_0000.wav`, después `hora_00.wav` y finalmente una pista habitual. Si el tren arranca durante ese minuto con la prueba inicial habilitada, omite el evento horario ordinario y mantiene el especial.

### Calendario especial

Los archivos se guardan en `/audio/special/`. Las fechas se repiten cada año según la hora local del reloj.

| Fecha | Hora | Archivo |
| --- | --- | --- |
| 24 de diciembre | 22:00 | `nochebuena_2200.wav` |
| 25 de diciembre | 00:00 | `navidad_0000.wav` |
| 25 de diciembre | 09:00 | `navidad_0900.wav` |
| 28 de diciembre | **15:00** | `inocentes_1200.wav` |
| 31 de diciembre | 23:55 | `fin_de_ano_2355.wav` |
| 31 de diciembre | 23:59 | `fin_de_ano_2359.wav` |
| 1 de enero | 00:00 | `ano_nuevo_0000.wav` |
| 5 de enero | 18:00 | `reyes_1800.wav` |
| 5 de enero | 22:00 | `reyes_2200.wav` |
| 6 de enero | 09:00 | `reyes_0900.wav` |

La hora de Inocentes la fija [Agenda.h](include/Agenda.h). El nombre histórico del archivo conserva `1200`.

### Reloj y Wi-Fi

El DS3231 guarda la hora local de la España peninsular. Con una hora válida, puede mantener la agenda sin conexión. Si ha perdido la hora, los avisos esperan a que se ajuste el reloj. Si el módulo está ausente, el firmware también omite la sincronización por internet. Los espectáculos manuales usan el tiempo transcurrido desde el arranque.

Para habilitar la sincronización NTP, crea o edita `include/wifi_secrets.h` en tu copia local con este formato.

```cpp
#pragma once

constexpr char WIFI_SSID[] = "NOMBRE_DE_LA_RED";
constexpr char WIFI_PASSWORD[] = "CLAVE_DE_LA_RED";
```

[.gitignore](.gitignore) excluye este archivo. Mantén las credenciales reales fuera de la documentación y de Git. Si el archivo falta o el nombre de red está vacío, el firmware utiliza únicamente el reloj local.

[Reloj](src/Reloj.cpp) concede 15 segundos a la conexión Wi-Fi y 12 segundos a la consulta NTP. Apaga el Wi-Fi tras cada intento. Si tiene éxito, vuelve a comprobar la hora tras una hora. Si falla, reintenta a los 5 minutos. La conversión entre horario de verano e invierno se aplica al sincronizar.

## Arquitectura

[main.cpp](src/main.cpp) crea una instancia de `ChristmasExpress`. Arduino llama una vez a `setup()`, que ejecuta `tren.iniciar()`, y repite `loop()`, que ejecuta `tren.actualizar()`.

```mermaid
flowchart TD
    Main["main.cpp"] --> App["ChristmasExpress"]
    App --> Boton["Pulsador"]
    App --> RTC["Reloj"]
    App --> Agenda["Agenda"]
    App --> Show["Espectaculo"]
    App --> SD["StorageManager"]
    App --> Luz["Iluminacion"]
    App --> Audio["AudioPlayer"]
    Show --> Audio
    Audio --> WAV["WavDecoder"]
```

### Una vuelta del programa

1. **Entrada.** `Pulsador::leer()` devuelve un gesto. El coordinador decide si debe detener el audio, cambiar de modo o activar el silencio.
2. **Tiempo.** `Reloj::leer()` avanza la sincronización y entrega una fecha válida como máximo una vez por segundo. `Agenda::actualizar()` detecta eventos y evita duplicarlos.
3. **Reproducción.** Si hay una pista activa, el reproductor lee hasta 512 muestras, aplica el volumen y los fundidos y las envía por I²S.
4. **Selección.** Cuando el reproductor queda libre, el coordinador atiende primero la cola de avisos, después el espectáculo activo y por último la pista habitual pendiente.
5. **Iluminación.** La chimenea ajusta su brillo a la ganancia del fundido. La farola y el faro permanecen encendidos.

El concurso y la conexión Wi-Fi avanzan por fases. Los plazos se comprueban con `millis()`, lo que permite seguir leyendo el botón y procesando audio durante las esperas.

### Dónde hacer cambios

| Quiero cambiar… | Archivo y punto de entrada |
| --- | --- |
| Prueba inicial, diagnóstico, volumen general o repertorio | [ChristmasExpress.cpp](src/ChristmasExpress.cpp) · constantes iniciales y `audioPaths` |
| Fechas especiales o capacidad de la cola | [Agenda.h](include/Agenda.h) · `avisosEspeciales` y `MAX_AVISOS` |
| Prioridad o programación de avisos | [Agenda.cpp](src/Agenda.cpp) · `extraer()` y `actualizar()` |
| Zona horaria, servidores o reintentos | [Reloj.cpp](src/Reloj.cpp) · `ZONA_HORARIA` y `actualizarNtp()` |
| Número de rondas o tiempo de respuesta | [Espectaculo.h](include/Espectaculo.h) · constantes de rondas y tiempos |
| Secuencia de cada ronda | [Espectaculo.cpp](src/Espectaculo.cpp) · `actualizar()` |
| Gestos y tiempos del botón | [Pulsador.cpp](src/Pulsador.cpp) y [Pulsador.h](include/Pulsador.h) |
| Brillo o parpadeo | [Iluminacion.cpp](src/Iluminacion.cpp) · `iniciar()` y `actualizar()` |
| Perfiles de sonido y salida I²S | [AudioPlayer.cpp](src/AudioPlayer.cpp) · `seleccionarPerfil()` y `begin()` |
| Formato WAV admitido | [WavDecoder.cpp](src/WavDecoder.cpp) · `parseHeader()` |
| Pines SPI e inicio de la microSD | [StorageManager.h](include/StorageManager.h) y [StorageManager.cpp](src/StorageManager.cpp) |

Al ampliar el concurso, mantén sincronizadas las cantidades y las pistas numeradas de la tarjeta. Los vectores de orden se dimensionan con `TOTAL_CANCIONES`. Si añades más chistes que canciones, amplía también los vectores compartidos.

## Diagnóstico

Para probar el repertorio habitual en orden, cambia `MODO_DIAGNOSTICO` a `true` en [ChristmasExpress.cpp](src/ChristmasExpress.cpp), compila y vuelve a cargar el firmware. El sistema intenta reproducir cada ruta de `audioPaths` con una pausa de 2 segundos. Durante esta prueba, con el sistema preparado, se omiten los controles, el reloj y la agenda. Restaura `false` y vuelve a grabar la placa al terminar.

| Síntoma | Qué comprobar |
| --- | --- |
| Las luces funcionan pero falta `Sistema preparado` | Revisa la inicialización de la microSD y de I²S en el monitor serie. Las luces se encienden antes que el reproductor. |
| Aparece `[ERROR]` junto a una ruta | Compara el nombre y la carpeta de la tarjeta con la lista de WAV. La comprobación inicial cubre el repertorio habitual y los especiales. |
| Aparece `Invalid or unsupported WAV` | Verifica que el archivo sea PCM mono de 16 bits a 44 100 Hz y que esté completo. |
| El botón funciona pero faltan las horas | Revisa los mensajes `[RTC]` y `[NTP]`, el silencio manual y el archivo de la hora correspondiente. |
| El concurso salta una respuesta | Comprueba que se pueda abrir el fragmento de la carpeta `canciones` y que la respuesta tenga el mismo número. |
| Se repiten las seis pistas y el botón no responde | Comprueba que el modo de diagnóstico esté desactivado. |

### Comprobaciones tras un cambio

- [ ] Compilar con `pio run` y comprobar que el entorno termina con `SUCCESS`.
- [ ] Verificar en la placa el arranque, la salida de audio y el apagado de la chimenea al terminar la pista.
- [ ] Probar los cuatro gestos de clic y la pulsación larga.
- [ ] Comprobar que el concurso espera 30 segundos desde el final del fragmento.
- [ ] Verificar una hora en punto y una media hora con el RTC válido.
- [ ] Confirmar que `git status --short` no muestra el archivo de credenciales.
