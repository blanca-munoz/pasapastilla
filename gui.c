/*
 * gui.c
 * Dibujo y táctil sobre la librería FT800_TIVA. Los botones actúan al soltar el dedo,
 * para que la pulsación no pase a la pantalla siguiente.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "driverlib2.h"
#include "FT800_TIVA.h"
#include "ft800_extra.h"
#include "fuentes.h"
#include "gui.h"
#include "hw.h"

#define REPITE_INICIO 25
#define REPITE_CADA 5
#define MAX_TEXTO 96

Tactil tactil;
uint32_t gui_ciclos_quieto = 0;

void gui_leer_tactil(void)
{
    int x = (int)POSX, y = (int)POSY;
    bool ahora = (x >= 0 && x < ANCHO_PANT && y >= 0 && y < ALTO_PANT);

    tactil.pulsa = ahora && !tactil.toca;
    tactil.suelta = !ahora && tactil.toca;
    if (ahora) {
        tactil.x = x;
        tactil.y = y;
        if (tactil.pulsa) {
            tactil.x0 = x;
            tactil.y0 = y;
            tactil.ciclos = 0;
            tactil.ignorar = false;
        } else {
            tactil.ciclos++;
        }
        gui_ciclos_quieto = 0;
    } else {
        gui_ciclos_quieto++;
    }
    tactil.toca = ahora;
}

void gui_ignorar_pulsacion(void)
{
    if (tactil.toca || tactil.suelta) tactil.ignorar = true;
}

static bool en(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x+w && py >= y && py < y+h;
}

bool g_dentro(int x, int y, int w, int h)
{
    return tactil.toca && !tactil.ignorar && en(tactil.x0, tactil.y0, x, y, w, h) && en(tactil.x, tactil.y, x, y, w, h);
}

bool g_click(int x, int y, int w, int h)
{
    if (tactil.suelta && !tactil.ignorar && en(tactil.x0, tactil.y0, x, y, w, h)) {
        hw_click();
        return true;
    }
    return false;
}

bool g_repite(int x, int y, int w, int h)
{
    if (tactil.ignorar || !tactil.toca || !en(tactil.x0, tactil.y0, x, y, w, h)) return false;
    if (tactil.pulsa || (tactil.ciclos >= REPITE_INICIO && (tactil.ciclos-REPITE_INICIO)%REPITE_CADA == 0)) {
        hw_click();
        return true;
    }
    return false;
}

void gui_empezar(uint32_t fondo)
{
    Nueva_pantalla((fondo >> 16) & 0xFF, (fondo >> 8) & 0xFF, fondo & 0xFF);
    fuentes_activar();
}

void gui_terminar(void)
{
    Dibuja();
}

/* pct_b = 0 da a y 100 da b */
uint32_t gui_mezcla(uint32_t a, uint32_t b, int pct_b)
{
    uint32_t r = 0;
    int i;
    for (i = 0; i < 24; i += 8) {
        int ca = (a >> i) & 0xFF, cb = (b >> i) & 0xFF;
        r |= (uint32_t)((ca*(100-pct_b)+cb*pct_b)/100) << i;
    }
    return r;
}

/* Letras que no tienen las fuentes de la ROM */
typedef struct { uint16_t cp; char rom; } Equivalencia;

static const Equivalencia TABLA[] = {
    {0xE1, 'a'}, {0xE9, 'e'}, {0xED, 'i'}, {0xF3, 'o'}, {0xFA, 'u'}, {0xFC, 'u'}, {0xF1, 'n'},
    {0xC1, 'A'}, {0xC9, 'E'}, {0xCD, 'I'}, {0xD3, 'O'}, {0xDA, 'U'}, {0xDC, 'U'}, {0xD1, 'N'},
    {0xB7, '-'}, {0xD7, 'x'}, {0x2212, '-'}, {0xA1, '!'}, {0xBF, '?'}, {0xAB, '"'}, {0xBB, '"'},
    {0xBA, 'o'}, {0xAA, 'a'}, {0xB0, 'o'}, {0x20AC, 'E'}, {0x2192, '>'}, {0x2013, '-'}, {0x2014, '-'},
    {0x2026, '.'}, {0xB4, '\''}
};
#define N_TABLA (sizeof(TABLA)/sizeof(TABLA[0]))

/* En Windows-1252 solo 0x80..0x9F no coinciden con Unicode */
static uint32_t cp1252(uint8_t b)
{
    switch (b) {
    case 0x80: return 0x20AC;
    case 0x85: return 0x2026;
    case 0x96: return 0x2013;
    case 0x97: return 0x2014;
    default: return b;
    }
}

static uint32_t lee_caracter(const uint8_t **pp)
{
    const uint8_t *p = *pp;
    uint32_t cp;
    if (p[0] < 0x80) {
        cp = p[0];
        p++;
    } else if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { // UTF-8 de 2 bytes
        cp = ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
        p += 2;
    } else if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { // UTF-8 de 3 bytes
        cp = ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        p += 3;
    } else { // Windows-1252
        cp = cp1252(p[0]);
        p++;
    }
    *pp = p;
    return cp == 0x1E ? 0x2212 : cp;
}

static char sustituto(uint32_t cp)
{
    unsigned i;
    if (cp >= 32 && cp < 127) return (char)cp;
    for (i = 0; i < N_TABLA; i++)
        if (TABLA[i].cp == cp) return TABLA[i].rom;
    return '?';
}

static uint8_t codigo(uint32_t cp, const FuenteDef *f)
{
    int k;
    if (!f) return (uint8_t)sustituto(cp);
    k = fuentes_indice(f, cp);
    if (!k) k = fuentes_indice(f, sustituto(cp));
    if (!k) k = fuentes_indice(f, '?');
    return (uint8_t)k;
}

static const FuenteDef *propia(int fuente)
{
    return fuente < 16 ? fuentes_def(fuente) : 0;
}

static int fuente_real(int fuente)
{
    if (fuente < 16 && !fuentes_def(fuente)) return fuente+25;
    return fuente;
}

const char *gui_convierte(const char *s, int fuente)
{
    static char buf[MAX_TEXTO];
    const uint8_t *p = (const uint8_t *)s;
    const FuenteDef *f = propia(fuente);
    int n = 0;
    while (*p && n < MAX_TEXTO-1) buf[n++] = (char)codigo(lee_caracter(&p), f);
    buf[n] = 0;
    return buf;
}

static int ancho_codigo(uint8_t c, int fuente, const FuenteDef *f)
{
    if (f) return f->anchos[c & 127];
    return (fuente == F31) ? 24 : (fuente == F30) ? 16 : 10;
}

int gui_ancho(int fuente, const char *s)
{
    const uint8_t *p = (const uint8_t *)s;
    const FuenteDef *f = propia(fuente);
    int w = 0;
    while (*p) w += ancho_codigo(codigo(lee_caracter(&p), f), fuente, f);
    return w;
}

void gui_recorta(char *dst, const char *src, int fuente, int ancho_max)
{
    const uint8_t *p = (const uint8_t *)src, *antes;
    const FuenteDef *f = propia(fuente);
    int w = 0, n = 0, punto = ancho_codigo(codigo('.', f), fuente, f);

    if (gui_ancho(fuente, src) <= ancho_max) {
        strcpy(dst, src);
        return;
    }
    while (*p) {
        int a;
        antes = p;
        a = ancho_codigo(codigo(lee_caracter(&p), f), fuente, f);
        if (w+a+punto > ancho_max) break;
        w += a;
        while (antes < p) dst[n++] = (char)*antes++;
    }
    while (n > 0 && dst[n-1] == ' ') n--;
    dst[n++] = '.';
    dst[n] = 0;
}

/* El FT800 pide las cadenas rellenas hasta múltiplo de 4 bytes */
static void manda_cadena(const char *s)
{
    uint32_t w = 0;
    int i = 0;
    do {
        w |= (uint32_t)(uint8_t)*s << (8*i);
        if (++i == 4) {
            EscribeRam32(w);
            w = 0;
            i = 0;
        }
    } while (*s++);
    if (i) EscribeRam32(w);
}

static void color(uint32_t c)
{
    EscribeRam32(DL_COLOR_RGB(c));
}

void g_rect(int x, int y, int w, int h, int r, uint32_t c)
{
    if (r < 1) r = 1;
    if (2*r > w) r = w/2;
    if (2*r > h) r = h/2;
    color(c);
    EscribeRam32(DL_LINE_WIDTH(r*16));
    EscribeRam32(DL_BEGIN(PRIM_RECTS));
    EscribeRam32(DL_VERTEX2F((x+r)*16, (y+r)*16));
    EscribeRam32(DL_VERTEX2F((x+w-r)*16, (y+h-r)*16));
    EscribeRam32(DL_END());
}

void g_borde(int x, int y, int w, int h, int r, int grosor, uint32_t borde, uint32_t fondo)
{
    g_rect(x, y, w, h, r, borde);
    g_rect(x+grosor, y+grosor, w-2*grosor, h-2*grosor, r-grosor > 1 ? r-grosor : 1, fondo);
}

void g_circulo(int x, int y, int r, uint32_t c)
{
    color(c);
    EscribeRam32(DL_POINT_SIZE(r*16));
    EscribeRam32(DL_BEGIN(PRIM_POINTS));
    EscribeRam32(DL_VERTEX2F(x*16, y*16));
    EscribeRam32(DL_END());
}

void g_anillo(int x, int y, int r, int grosor, uint32_t c, uint32_t fondo)
{
    g_circulo(x, y, r, c);
    g_circulo(x, y, r-grosor, fondo);
}

void g_linea(int x1, int y1, int x2, int y2, int grosor, uint32_t c)
{
    color(c);
    EscribeRam32(DL_LINE_WIDTH(grosor*8)); // el FT800 toma el semiancho
    EscribeRam32(DL_BEGIN(PRIM_LINES));
    EscribeRam32(DL_VERTEX2F(x1*16, y1*16));
    EscribeRam32(DL_VERTEX2F(x2*16, y2*16));
    EscribeRam32(DL_END());
}

void g_texto(int x, int y, int fuente, int opc, uint32_t c, const char *s)
{
    color(c);
    EscribeRam32(CMD_TEXT);
    EscribeRam32(((uint32_t)(y & 0xFFFF) << 16) | (x & 0xFFFF));
    EscribeRam32(((uint32_t)(opc & 0xFFFF) << 16) | (fuente_real(fuente) & 0xFFFF));
    manda_cadena(gui_convierte(s, fuente));
}

void g_degradado(int x0, int y0, uint32_t c0, int x1, int y1, uint32_t c1)
{
    EscribeRam32(CMD_GRADIENT);
    EscribeRam32(((uint32_t)(y0 & 0xFFFF) << 16) | (x0 & 0xFFFF));
    EscribeRam32(c0);
    EscribeRam32(((uint32_t)(y1 & 0xFFFF) << 16) | (x1 & 0xFFFF));
    EscribeRam32(c1);
}

void g_tijera(int x, int y, int w, int h)
{
    EscribeRam32(DL_SCISSOR_XY(x, y));
    EscribeRam32(DL_SCISSOR_SIZE(w, h));
}

void g_tijera_fin(void)
{
    EscribeRam32(DL_SCISSOR_XY(0, 0));
    EscribeRam32(DL_SCISSOR_SIZE(512, 512));
}

void g_check(int x, int y, int t, uint32_t c)
{
    int g = t/4 < 2 ? 2 : t/4;
    g_linea(x-t/2, y, x-t/8, y+t*3/8, g, c);
    g_linea(x-t/8, y+t*3/8, x+t/2, y-t*3/8, g, c);
}

void g_flecha(int x, int y, int largo, int t, uint32_t c)
{
    int g = t/2 < 3 ? 3 : t/2;
    g_linea(x-largo, y, x-2, y, g, c);
    g_linea(x-t, y-t, x, y, g, c);
    g_linea(x-t, y+t, x, y, g, c);
}

void g_barra(int x, int y, int w, int h, int pct, uint32_t c, uint32_t fondo)
{
    int r = h/2 > 0 ? h/2 : 1;
    int wl;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    g_rect(x, y, w, h, r, fondo);
    wl = w*pct/100;
    if (wl > 0) g_rect(x, y, wl < h ? h : wl, h, r, c);
}

void g_interruptor(int x, int y, bool on)
{
    g_rect(x, y, 52, 24, 12, on ? C_VERDE : C_GRIS);
    g_circulo(on ? x+40 : x+12, y+12, 9, C_BLANCO);
}

void g_avatar(int cx, int cy, int d, uint32_t c, const char *nombre)
{
    char ini[2];
    ini[0] = gui_convierte(nombre, F30)[0];
    ini[1] = 0;
    g_circulo(cx, cy, d/2, C_BLANCO);
    g_circulo(cx, cy, d/2-(d >= 40 ? 2 : 1), c);
    g_texto(cx, cy, d >= 50 ? F31 : (d >= 30 ? F30 : F29), OPT_CENTER, C_BLANCO, ini);
}

bool g_boton(int x, int y, int w, int h, int fuente, const char *s, uint32_t fondo, uint32_t texto)
{
    g_rect(x, y, w, h, 6, g_dentro(x, y, w, h) ? gui_mezcla(fondo, 0x000000, 35) : fondo);
    g_texto(x+w/2, y+h/2, fuente, OPT_CENTER, texto, s);
    return g_click(x, y, w, h);
}

bool g_boton_linea(int x, int y, int w, int h, int fuente, const char *s, uint32_t c)
{
    g_borde(x, y, w, h, 6, 2, c, g_dentro(x, y, w, h) ? C_PANEL : C_FONDO);
    g_texto(x+w/2, y+h/2, fuente, OPT_CENTER, gui_mezcla(c, C_BLANCO, 45), s);
    return g_click(x, y, w, h);
}

bool g_mas_menos(int x, int y, int w, int h, const char *s)
{
    int cx = x+w/2, cy = y+h/2, l = (w < h ? w : h)/4;
    g_rect(x, y, w, h, 6, g_dentro(x, y, w, h) ? gui_mezcla(C_GRIS, 0x000000, 35) : C_GRIS);
    g_linea(cx-l, cy, cx+l, cy, 3, C_BLANCO);
    if (s[0] == '+') g_linea(cx, cy-l, cx, cy+l, 3, C_BLANCO);
    return g_repite(x, y, w, h);
}
