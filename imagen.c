/*
 * imagen.c
 * Icono de Wi-Fi. El FT800 descomprime el JPEG con CMD_LOADIMAGE. Con OPT_MONO queda en
 * grises (L8) y se dibuja como las letras, del color que se pida.
 * Solo admite JPEG baseline y el archivo tiene que caber en la FIFO de comandos (4 KB).
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "driverlib2.h"
#include "FT800_TIVA.h"
#include "ft800_extra.h"
#include "fuentes.h"
#include "imagen.h"

#define JPG_MAX 3500UL // la FIFO es de 4096
#define LADO_MAX 64
#define HANDLE_IMAGEN 5 // las fuentes usan los handles 1 a 4
#define FMT_L8 3

static bool wifi_ok = false;
static uint32_t wifi_dir;
static uint16_t wifi_ancho, wifi_alto;
static char estado[48] = "imagen_cargar() sin llamar";

/* Saca el tamaño del bloque SOF0 de la cabecera */
static bool tam_jpeg(const unsigned char *p, uint32_t n, uint16_t *ancho, uint16_t *alto)
{
    uint32_t i = 2, len;
    uint8_t m;

    if (n < 4 || p[0] != 0xFF || p[1] != 0xD8) return false;
    while (i+9 < n) {
        if (p[i] != 0xFF) return false;
        m = p[i+1];
        if (m == 0xFF) { i++; continue; }
        if (m == 0xC0) {
            *alto = (uint16_t)((p[i+5] << 8) | p[i+6]);
            *ancho = (uint16_t)((p[i+7] << 8) | p[i+8]);
            return true;
        }
        if ((m >= 0xC1 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) || m == 0xDA)
            return false; // progresivo
        len = ((uint32_t)p[i+2] << 8) | p[i+3];
        i += 2+len;
    }
    return false;
}

void imagen_cargar(void)
{
    const unsigned char *p = WIFI_JPG;
    uint32_t n = WIFI_JPG_BYTES, i, w, dir;
    int k;

    wifi_ok = false;
    if (n > JPG_MAX) {
        sprintf(estado, "JPEG de %lu bytes (max %lu)", (unsigned long)n, JPG_MAX);
        return;
    }
    if (!tam_jpeg(p, n, &wifi_ancho, &wifi_alto)) {
        sprintf(estado, "No es un JPEG baseline (%lu bytes)", (unsigned long)n);
        return;
    }
    if (wifi_ancho == 0 || wifi_alto == 0 || wifi_ancho > LADO_MAX || wifi_alto > LADO_MAX) {
        sprintf(estado, "JPEG de %ux%u (max %ux%u)", wifi_ancho, wifi_alto, LADO_MAX, LADO_MAX);
        return;
    }
    dir = (ram_g_libre+7) & ~7UL;
    if (dir+(uint32_t)wifi_ancho*wifi_alto > 256UL*1024) {
        sprintf(estado, "No cabe: RAM_G libre desde %lu", (unsigned long)dir);
        return;
    }

    Nueva_pantalla(0, 0, 0);
    EscribeRam32(CMD_LOADIMAGE);
    EscribeRam32(dir);
    EscribeRam32(OPT_MONO | OPT_NODL);
    for (i = 0; i < n; i += 4) {
        w = 0;
        for (k = 3; k >= 0; k--) w = (w << 8) | ((i+k < n) ? p[i+k] : 0);
        EscribeRam32(w);
    }
    Dibuja();

    wifi_dir = dir;
    ram_g_libre = dir+(uint32_t)wifi_ancho*wifi_alto;
    wifi_ok = true;
    sprintf(estado, "Cargada: %ux%u en %lu", wifi_ancho, wifi_alto, (unsigned long)dir);
}

const char *imagen_estado(void)
{
    return estado;
}

bool imagen_wifi(int x, int y, uint32_t color)
{
    if (!wifi_ok) return false;
    EscribeRam32(DL_COLOR_RGB(color));
    EscribeRam32(DL_BITMAP_HANDLE(HANDLE_IMAGEN));
    EscribeRam32(DL_BITMAP_SOURCE(wifi_dir));
    EscribeRam32(DL_BITMAP_LAYOUT(FMT_L8, wifi_ancho, wifi_alto));
    EscribeRam32(DL_BITMAP_SIZE(0, 0, 0, wifi_ancho, wifi_alto));
    EscribeRam32(DL_BEGIN(PRIM_BITMAPS));
    EscribeRam32(DL_VERTEX2F(x*16, y*16));
    EscribeRam32(DL_END());
    return true;
}
