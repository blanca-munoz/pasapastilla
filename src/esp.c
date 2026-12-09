/*
 * esp.c
 * Mensajes del ESP32 y respuestas a las órdenes del bot.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "datos.h"
#include "reloj.h"
#include "tomas.h"
#include "hw.h"
#include "esp.h"

#define T_SIN_NOTICIAS 10000UL // sin WIFI:1 en 10 s, se da por perdido

static bool wifi = false;
static uint32_t t_wifi = 0;
static int resultado = 0;

/* Telegram solo admite UTF-8 */
static void a_utf8(char *dst, const char *src, int max)
{
    const uint8_t *s = (const uint8_t *)src;
    int n = 0;
    while (*s && n < max-3) {
        if (*s < 0x80) {
            dst[n++] = *s++;
        } else if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { // ya es UTF-8
            dst[n++] = *s++;
            dst[n++] = *s++;
        } else {
            uint8_t c = *s++;
            dst[n++] = 0xC0 | (c >> 6);
            dst[n++] = 0x80 | (c & 0x3F);
        }
    }
    dst[n] = 0;
}

bool esp_telegram(const char *texto)
{
    char buf[400];
    if (!wifi) return false;
    a_utf8(buf, texto, sizeof(buf));
    hw_uart_envia("TG:");
    hw_uart_envia(buf);
    hw_uart_envia("\n");
    resultado = 0;
    return true;
}

bool esp_conectado(void)
{
    return wifi;
}

int esp_resultado(void)
{
    return resultado;
}

/* "stock": lo que queda de cada medicamento */
static void responde_stock(void)
{
    Perfil *p = perfil();
    char txt[360], l[64];
    int m;
    sprintf(txt, "Stock de %s:", p->nombre);
    for (m = 0; m < p->n_meds; m++) {
        int d = med_dias(m);
        if (d < 0) sprintf(l, "|%s: %d (no se usa)", p->med[m].nombre, p->med[m].stock);
        else sprintf(l, "|%s: %d, para %d días%s", p->med[m].nombre, p->med[m].stock, d, med_falta(m) ? " - COMPRAR" : "");
        if (strlen(txt)+strlen(l) < sizeof(txt)) strcat(txt, l);
    }
    if (p->n_meds == 0) strcat(txt, "|No hay medicamentos.");
    esp_telegram(txt);
}

/* "estado": próxima toma y cómo va la semana */
static void responde_estado(void)
{
    char txt[300], h[8], t[40];
    int min, k = tomas_siguiente(&min), n = 0, total = 0, i;
    for (i = 1; i <= N_CASILLAS; i++) {
        if (casilla(i)->n == 0) continue;
        total++;
        if (casilla(i)->estado == CAS_TOMADA || casilla(i)->estado == CAS_TARDE) n++;
    }
    if (k) {
        hora_texto(h, casilla(k)->hora);
        cas_titulo(t, k, false);
        sprintf(txt, "%s: próxima toma %s a las %s (en %d h %02d min).", perfil()->nombre, t, h, min/60, min%60);
    } else {
        sprintf(txt, "%s: no hay tomas programadas.", perfil()->nombre);
    }
    sprintf(txt+strlen(txt), "|Esta semana: %d de %d tomas hechas.", n, total);
    if (toma.estado == TS_AVISO || toma.estado == TS_AVISO2 || toma.estado == TS_NO_ATENDIDO)
        strcat(txt, "|Ahora mismo hay una dosis esperando en el vaso.");
    if (!hw_vaso_presente()) strcat(txt, "|El vaso no está en su sitio.");
    esp_telegram(txt);
}

void esp_paso(void)
{
    char l[64];
    while (hw_uart_linea(l, sizeof(l))) {
        if (strncmp(l, "WIFI:", 5) == 0) {
            wifi = (l[5] == '1');
            t_wifi = t_ms;
        } else if (strncmp(l, "HORA:", 5) == 0) {
            uint32_t u = strtoul(l+5, 0, 10);
            if (u > 1700000000UL) reloj_poner_utc(u);
        } else if (strcmp(l, "OK") == 0) {
            resultado = 1;
        } else if (strcmp(l, "ERR") == 0) {
            resultado = -1;
        } else if (strcmp(l, "CMD:stock") == 0) {
            responde_stock();
        } else if (strcmp(l, "CMD:estado") == 0) {
            responde_estado();
        }
    }
    if (t_ms-t_wifi > T_SIN_NOTICIAS) wifi = false;
}
