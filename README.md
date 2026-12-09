# Pasapastilla

Pastillero de pared automático. A la hora de cada toma gira una ruleta de 21 casillas y deja caer la dosis en un vaso. Detecta cuándo se retira el vaso y, si nadie lo hace, avisa por Telegram a la persona que se encarga del cuidado.

Proyecto de la asignatura Sistemas Electrónicos para la Automatización (Grado en Ingeniería Electrónica, Robótica y Mecatrónica, Universidad de Sevilla, 2026).

Autoras: Blanca Muñoz y Luna Roses Martos.

## Funciones

- Horario semanal: 7 días con desayuno, comida y cena, hasta 4 medicamentos por toma y 3 perfiles de paciente.
- Aviso con melodía o con un mensaje grabado. Si en 4 minutos no se retira el vaso, se envía un Telegram.
- Protección contra dosis dobles: no se dispensa otra toma hasta que se retira el vaso.
- Control de stock con aviso por Telegram cuando no llega para la semana.
- Zona del cuidador protegida con PIN (1234 por defecto): horario, rellenar, stock, perfiles, ajustes e historial.
- Hora automática por NTP, con cambio de horario de verano.
- Modo demostración (en Ajustes): una toma cada 30 s.

## Hardware

| Componente | Conexión |
|---|---|
| EK-TM4C1294XL (Tiva TM4C1294NCPDT, 120 MHz) | — |
| Pantalla táctil VM800B (FT800), 480×272 | BoosterPack 2 (SPI) |
| Motor 28BYJ-48 + driver ULN2003 | IN1–IN4 → PF1, PF2, PF3, PG0 |
| Sensor Hall 49E (imán en el vaso), a 3,3 V | PE4 (AIN9) |
| ESP32 | UART7: PC4 (RX) ← GPIO17 (TX), PC5 (TX) → GPIO16 (RX), GND común |

## Estructura

```
main.c, pastillero.c   arranque y ciclo principal (cada 20 ms)
tomas.c                máquina de estados de las tomas
pantallas.c, gui.c     pantallas, botones, teclado y táctil
datos.c                perfiles, horario y stock en EEPROM
hw.c                   motor, sensor Hall, sonido y UART
esp.c                  protocolo con el ESP32
reloj.c                RTC (Hibernate), hora local y día de la semana
fuentes.c, imagen.c    fuentes con tildes e icono de Wi-Fi en la RAM de la pantalla
*_datos.c              fuentes, audio e icono como arrays de C
ft800_TIVA.c/.h        librería de la pantalla de la asignatura
esp32_pastillero/      programa del ESP32 (Arduino)
```

## Compilar y cargar

**Tiva.** Crea un proyecto en Code Composer Studio (12.x) para la TM4C1294NCPDT con TivaWare (driverlib), añade todos los `.c` y `.h` de la raíz, compila y carga.

**ESP32.** Abre `esp32_pastillero/esp32_pastillero.ino` en Arduino IDE, con el núcleo ESP32 y las librerías UniversalTelegramBot y ArduinoJson. Antes de cargar, sustituye los valores `"Secreto"`:

```cpp
WIFI_NOMBRE, WIFI_CLAVE   // tu red Wi-Fi (2,4 GHz)
BOT_TOKEN                 // token del bot, de @BotFather
CHAT_ID                   // chat del cuidador
```

No subas tus credenciales al repositorio.

## Comunicación Tiva ↔ ESP32

Texto a 115200 baudios, 8N1, un mensaje por línea:

| Sentido | Mensaje | Significado |
|---|---|---|
| ESP32 → Tiva | `WIFI:1` / `WIFI:0` | estado de la conexión (cada 3 s) |
| ESP32 → Tiva | `HORA:<unix>` | hora UTC por NTP |
| ESP32 → Tiva | `CMD:stock` / `CMD:estado` | órdenes recibidas por Telegram |
| ESP32 → Tiva | `OK` / `ERR` | resultado del último envío |
| Tiva → ESP32 | `TG:<texto>` | mensaje para Telegram (`\|` = salto de línea) |

En el bot, el cuidador puede escribir `stock` (cuántas pastillas quedan) o `estado` (próxima toma y resumen de la semana).

## Licencia

MIT, salvo `ft800_TIVA.c`, `FT800_TIVA.h` y `driverlib2.h`, que proceden del material de la asignatura (basado en el código de ejemplo de FTDI) y conservan sus condiciones originales.
