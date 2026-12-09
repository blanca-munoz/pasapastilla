/*
 * pastillero.h
 * Arranque y ciclo del pastillero.
 */

#ifndef PASTILLERO_H_
#define PASTILLERO_H_

#include <stdint.h>

#define PERIODO_MS 20

void pastillero_init(uint32_t reloj); // tras HAL_Init_SPI() e Inicia_pantalla()
void pastillero_paso(void);

#endif /* PASTILLERO_H_ */
