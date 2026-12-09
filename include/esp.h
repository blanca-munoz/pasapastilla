/*
 * esp.h
 * Comunicación con el ESP32 por la UART7: líneas de texto acabadas en '\n'.
 * Tiva a ESP32: TG:texto para mandar un Telegram ('|' es un salto de línea).
 * ESP32 a Tiva: OK o ERR (resultado del Telegram), WIFI:1 o WIFI:0 (cada 3 s),
 * HORA:<unix> (hora UTC) y CMD:stock o CMD:estado (órdenes del bot).
 */

#ifndef ESP_H_
#define ESP_H_

#include <stdbool.h>

void esp_paso(void);
bool esp_conectado(void);
bool esp_telegram(const char *texto); // false si no hay conexión
int esp_resultado(void); // 0 pendiente, 1 enviado, -1 error

#endif /* ESP_H_ */
