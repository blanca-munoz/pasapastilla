/*
 * fuentes.c
 * Copia a la RAM_G las fuentes con tildes generadas con EVE Asset Builder. Solo hay que
 * corregir su puntero, que la herramienta calcula para la dirección 0.
 * Si alguna falta o no es la esperada, se usan las de la ROM.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "driverlib2.h"
#include "FT800_TIVA.h"
#include "ft800_extra.h"
#include "fuentes.h"

#define DIR_FUENTES 0x01000UL
#define TAM_METRICA 148UL

extern const unsigned char FUENTE_26[], FUENTE_27[], FUENTE_28[], FUENTE_29[];
extern const unsigned long FUENTE_26_BYTES, FUENTE_27_BYTES, FUENTE_28_BYTES, FUENTE_29_BYTES;

/* Carácter de cada posición, copiado del converted_char_index.html de EVE Asset Builder */
static const uint16_t MAPA[] = {
    0x2212, '!', '"', '#', '$', '%', '&', '\'', '(', 0x000A,
    ')', '*', '+', ',', '-', '.', '/', '0', '1', '2',
    '3', '4', '5', '6', '7', '8', '9', ':', ';', '<',
    '=', ' ', '>', '?', '@', 'A', 'B', 'C', 'D', 'E',
    'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
    'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y',
    'Z', '[', '\\', ']', '^', '_', '`', 'a', 'b', 'c',
    'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w',
    'x', 'y', 'z', '{', '|', '}', '~', 0x00A1, 0x00AA, 0x00AB,
    0x20AC, 0x00B0, 0x00B7, 0x00BA, 0x00BB, 0x00BF, 0x00C1, 0x00C9, 0x00CD, 0x00D1,
    0x00D3, 0x00D7, 0x00DA, 0x00DC, 0x00E1, 0x00E9, 0x00ED, 0x00F1, 0x00F3, 0x00FA,
    0x00FC,
};
#define N_MAPA (int)(sizeof(MAPA)/sizeof(MAPA[0]))
#define PRIMERO 1 // "First Character" de EVE Asset Builder

FuenteDef fuentes[N_FUENTES];
bool fuentes_ok = false;
uint32_t ram_g_libre = DIR_FUENTES;
static uint8_t indice_ascii[128]; // para no buscar los ASCII en MAPA

int fuentes_indice(const FuenteDef *f, uint32_t cp)
{
    int i;
    if (!f || !f->ok) return 0;
    if (cp < 128) return indice_ascii[cp];
    for (i = 0; i < N_MAPA; i++)
        if (MAPA[i] == cp) return i+PRIMERO;
    return 0;
}

const FuenteDef *fuentes_def(int handle)
{
    int i;
    for (i = 0; i < N_FUENTES; i++)
        if (fuentes[i].handle == handle && fuentes[i].ok) return &fuentes[i];
    return 0;
}

static uint32_t le32(const unsigned char *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void escribe(uint32_t dir, const unsigned char *src, uint32_t n)
{
    uint32_t i, w;
    int k;
    for (i = 0; i < n; i += 4) {
        w = 0;
        for (k = 3; k >= 0; k--) w = (w << 8) | ((i+k < n) ? src[i+k] : 0);
        Esc_Reg(RAM_G+dir+i, w);
    }
}

static void carga(FuenteDef *f, int handle, const unsigned char *b, uint32_t n)
{
    uint32_t gs, ng, dir;

    f->handle = handle;
    f->ok = false;
    if (n < TAM_METRICA+4) return;
    f->formato = le32(b+128);
    f->stride = le32(b+132);
    f->ancho = le32(b+136);
    f->alto = le32(b+140);
    if (f->formato < 1 || f->formato > 3 || f->stride == 0 || f->stride > 64 ||
        f->alto == 0 || f->alto > 80 || f->ancho == 0 || f->ancho > 128) return;
    gs = f->stride*f->alto;
    ng = (n-TAM_METRICA)/gs;
    if (ng != N_MAPA || b[indice_ascii['m']] <= b[indice_ascii['i']]) return; // no es la fuente esperada

    memcpy(f->anchos, b, 128);
    dir = (ram_g_libre+7) & ~7UL;
    f->metrica = dir;
    f->puntero = dir+TAM_METRICA-PRIMERO*gs; // dirección que correspondería al índice 0
    escribe(dir, b, n);
    Esc_Reg(RAM_G+dir+144, f->puntero);
    ram_g_libre = dir+n;
    f->ok = true;
    fuentes_ok = true;
}

void fuentes_cargar(void)
{
    int i;
    for (i = 0; i < 128; i++) indice_ascii[i] = 0;
    for (i = 0; i < N_MAPA; i++)
        if (MAPA[i] < 128) indice_ascii[MAPA[i]] = i+PRIMERO;
    ram_g_libre = DIR_FUENTES;
    fuentes_ok = false;
    carga(&fuentes[0], 1, FUENTE_26, FUENTE_26_BYTES);
    carga(&fuentes[1], 2, FUENTE_27, FUENTE_27_BYTES);
    carga(&fuentes[2], 3, FUENTE_28, FUENTE_28_BYTES);
    carga(&fuentes[3], 4, FUENTE_29, FUENTE_29_BYTES);
}

void fuentes_activar(void)
{
    int i;
    for (i = 0; i < N_FUENTES; i++) {
        const FuenteDef *f = &fuentes[i];
        if (!f->ok) continue;
        EscribeRam32(DL_BITMAP_HANDLE(f->handle));
        EscribeRam32(DL_BITMAP_SOURCE(f->puntero));
        EscribeRam32(DL_BITMAP_LAYOUT(f->formato, f->stride, f->alto));
        EscribeRam32(DL_BITMAP_SIZE(0, 0, 0, f->ancho, f->alto));
        EscribeRam32(CMD_SETFONT);
        EscribeRam32(f->handle);
        EscribeRam32(f->metrica);
    }
}
