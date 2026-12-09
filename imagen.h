/*
 * imagen.h
 * Icono de Wi-Fi de la barra superior.
 */

#ifndef IMAGEN_H_
#define IMAGEN_H_

#include <stdint.h>
#include <stdbool.h>

extern const unsigned char WIFI_JPG[];
extern const unsigned long WIFI_JPG_BYTES;

void imagen_cargar(void);
bool imagen_wifi(int x, int y, uint32_t color);
const char *imagen_estado(void); // para depurar

#endif /* IMAGEN_H_ */
