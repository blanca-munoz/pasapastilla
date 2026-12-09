/*
 * gui.h
 * Dibujo y táctil sobre la librería FT800_TIVA
 */

#ifndef GUI_H_
#define GUI_H_

#include <stdint.h>
#include <stdbool.h>

#define ANCHO_PANT 480
#define ALTO_PANT 272

/* 1 a 4 son las fuentes propias (con tildes). 30 y 31, las de la ROM */
#define F26 1
#define F27 2
#define F28 3
#define F29 4
#define F30 30
#define F31 31

#define S_MENOS "\x1E"
#define S_POR "\xD7" // signo de multiplicar
#define S_PUNTO "\xB7" // punto medio

#define C_FONDO 0x0E2237UL
#define C_BARRA 0x0A1A2BUL
#define C_PANEL 0x17324FUL
#define C_PANEL2 0x1F4066UL
#define C_LINEA 0x2C4E74UL
#define C_OSCURO 0x0A1828UL
#define C_TENUE 0x9FB4CBUL
#define C_BLANCO 0xFFFFFFUL
#define C_AZUL 0x2F74C0UL
#define C_AZUL_CL 0x8CC0F5UL
#define C_VERDE 0x2E9E5BUL
#define C_VERDE_CL 0x7FD9A3UL
#define C_AMBAR 0xF2A71BUL
#define C_AMBAR_OSC 0x3A2600UL
#define C_ROJO 0xD9443AUL
#define C_ROJO_OSC 0x7E1D17UL
#define C_GRIS 0x33506FUL
#define C_DESAYUNO 0xF5CF4AUL
#define C_COMIDA 0xF08A3CUL
#define C_CENA 0xA08CF2UL

typedef struct {
    int x, y;
    int x0, y0; // donde empezó la pulsación
    bool toca;
    bool pulsa; // solo dura un ciclo
    bool suelta; // solo dura un ciclo
    int ciclos;
    bool ignorar; // viene de la pantalla anterior
} Tactil;

extern Tactil tactil;
extern uint32_t gui_ciclos_quieto;

void gui_leer_tactil(void);
void gui_ignorar_pulsacion(void);
void gui_empezar(uint32_t fondo);
void gui_terminar(void);

uint32_t gui_mezcla(uint32_t a, uint32_t b, int pct_b);
const char *gui_convierte(const char *s, int fuente);
int gui_ancho(int fuente, const char *s);
void gui_recorta(char *dst, const char *src, int fuente, int ancho_max);

void g_rect(int x, int y, int w, int h, int r, uint32_t c);
void g_borde(int x, int y, int w, int h, int r, int grosor, uint32_t borde, uint32_t fondo);
void g_circulo(int x, int y, int r, uint32_t c);
void g_anillo(int x, int y, int r, int grosor, uint32_t c, uint32_t fondo);
void g_linea(int x1, int y1, int x2, int y2, int grosor, uint32_t c);
void g_texto(int x, int y, int fuente, int opc, uint32_t c, const char *s);
void g_degradado(int x0, int y0, uint32_t c0, int x1, int y1, uint32_t c1);
void g_tijera(int x, int y, int w, int h);
void g_tijera_fin(void);
void g_check(int x, int y, int t, uint32_t c);
void g_flecha(int x, int y, int largo, int t, uint32_t c);
void g_barra(int x, int y, int w, int h, int pct, uint32_t c, uint32_t fondo);
void g_interruptor(int x, int y, bool on);
void g_avatar(int cx, int cy, int d, uint32_t c, const char *nombre);

bool g_dentro(int x, int y, int w, int h);
bool g_click(int x, int y, int w, int h);
bool g_repite(int x, int y, int w, int h);
bool g_boton(int x, int y, int w, int h, int fuente, const char *s, uint32_t fondo, uint32_t texto);
bool g_boton_linea(int x, int y, int w, int h, int fuente, const char *s, uint32_t color);
bool g_mas_menos(int x, int y, int w, int h, const char *s);

#endif /* GUI_H_ */
