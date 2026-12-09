/*
 * fuentes.h
 * Fuentes con tildes generadas con EVE Asset Builder.
 */

#ifndef FUENTES_H_
#define FUENTES_H_

#include <stdint.h>
#include <stdbool.h>

#define N_FUENTES 4

typedef struct {
    uint8_t handle;
    bool ok;
    uint8_t anchos[128];
    uint32_t formato, stride, ancho, alto;
    uint32_t metrica; // dirección de las métricas en la RAM_G
    uint32_t puntero; // dirección que corresponde al índice 0
} FuenteDef;

extern FuenteDef fuentes[N_FUENTES];
extern bool fuentes_ok; // al menos una fuente propia cargada
extern uint32_t ram_g_libre; // primera dirección libre de la RAM_G

void fuentes_cargar(void); // al arrancar
void fuentes_activar(void); // en cada pantalla
const FuenteDef *fuentes_def(int handle); // NULL si no se ha podido cargar
int fuentes_indice(const FuenteDef *f, uint32_t cp); // 0 si no está

#endif /* FUENTES_H_ */
