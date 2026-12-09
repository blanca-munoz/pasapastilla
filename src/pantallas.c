/*
 * pantallas.c
 * Pantallas del pastillero. Cada p_xxx() dibuja su pantalla y atiende la parte táctil.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "driverlib2.h"
#include "FT800_TIVA.h"
#include "ft800_extra.h"
#include "gui.h"
#include "datos.h"
#include "reloj.h"
#include "tomas.h"
#include "hw.h"
#include "esp.h"
#include "pantallas.h"
#include "imagen.h"

#define CICLOS_SEG 50
#define PASO_HORA 5
#define T_INACTIVO (90*CICLOS_SEG)
#define T_INACTIVO_RELL (300*CICLOS_SEG)
#define PI_F 3.14159265f

static Pantalla pant = P_INICIO, pant_sig = P_INICIO;
static int brillo = -1;

enum { PIN_ENTRAR, PIN_NUEVO, PIN_REPITE };
static char pin_buf[4], pin_nuevo[4];
static int pin_n = 0, pin_modo = PIN_ENTRAR, pin_fallos = 0;
static uint32_t pin_bloqueo = 0;
static Pantalla pin_destino = P_MENU;
static bool pin_error = false;

static int horario_sel = 1;

static int edit_k = 1;
static Casilla edit_cas;
static bool edit_igual = false;

static uint8_t rell_lista[N_CASILLAS], rell_antes[N_CASILLAS], rell_vaciar[N_CASILLAS];
static int rell_n = 0, rell_paso = 0;

static int stock_pagina = 0;
static bool stock_tras_rellenar = false;

enum { TEC_MED_NUEVO, TEC_MED_EDITAR, TEC_PERFIL_NUEVO, TEC_PERFIL_EDITAR };
static char tec_buf[LEN_MED];
static int tec_modo, tec_idx, tec_max;
static bool tec_mayus, tec_a_casilla;
static Pantalla tec_volver;
static uint32_t tec_confirmar = 0;

static int perf_sel = 0;
static uint32_t perf_confirmar = 0;

static Fecha hora_edit;
static uint32_t prueba_tg = 0;
static bool prueba_tg_ok = false;

static void ir(Pantalla p)
{
    pant_sig = p;
}

Pantalla pantallas_actual(void)
{
    return pant;
}

bool pantallas_menu_abierto(void)
{
    return pant >= P_PIN;
}

static void abre_pin(int modo, Pantalla destino)
{
    pin_modo = modo;
    pin_destino = destino;
    pin_n = 0;
    pin_error = false;
    ir(P_PIN);
}

static void abre_teclado(int modo, int idx, const char *inicial, int max, Pantalla volver)
{
    tec_modo = modo;
    tec_idx = idx;
    tec_max = max;
    tec_volver = volver;
    strncpy(tec_buf, inicial, sizeof(tec_buf)-1);
    tec_buf[sizeof(tec_buf)-1] = 0;
    tec_mayus = (tec_buf[0] == 0);
    tec_confirmar = 0;
    ir(P_TECLADO);
}

/* Casillas a rellenar en el orden en que pasan por la salida. Las que van a pasar
   antes de la próxima toma no se pueden rellenar, y si tienen pastillas hay que vaciarlas. */
static int prepara_rellenar(uint8_t *lista, uint8_t *vaciar)
{
    int s = dat.posicion, prox, n = 0, i;
    bool de_paso;
    if (dat.demo) prox = s%N_CASILLAS+1;
    else {
        prox = tomas_siguiente(0);
        if (prox == 0) prox = s%N_CASILLAS+1;
    }
    de_paso = prox != dat.posicion;
    for (i = 0; i < N_SECTORES-1; i++) {
        s = (s+1)%N_SECTORES;
        if (s == prox) de_paso = false;
        if (s == 0 || s == dat.posicion) continue;
        if (de_paso) {
            if (casilla(s)->estado == CAS_LLENA) {
                lista[n] = s;
                vaciar[n++] = 1;
            }
        } else if (casilla(s)->n > 0 && casilla(s)->estado != CAS_LLENA) {
            lista[n] = s;
            vaciar[n++] = 0;
        }
    }
    return n;
}

static int casillas_por_rellenar(void)
{
    uint8_t l[N_CASILLAS], v[N_CASILLAS];
    return prepara_rellenar(l, v);
}

static int meds_que_faltan(void)
{
    int m, n = 0;
    for (m = 0; m < perfil()->n_meds; m++)
        if (med_falta(m)) n++;
    return n;
}

static int tomas_hechas(int *total)
{
    int k, n = 0, t = 0;
    for (k = 1; k <= N_CASILLAS; k++) {
        Casilla *c = casilla(k);
        if (c->n == 0) continue;
        t++;
        if (c->estado == CAS_TOMADA || c->estado == CAS_TARDE) n++;
    }
    if (total) *total = t;
    return n;
}

static void revisa_stock(void)
{
    Perfil *p = perfil();
    int m;
    char txt[96];
    for (m = 0; m < p->n_meds; m++) {
        if (med_falta(m) && !p->med[m].avisado) {
            snprintf(txt, sizeof(txt), "Quedan %d de %s: no llega para la próxima semana.", p->med[m].stock, p->med[m].nombre);
            esp_telegram(txt);
            p->med[m].avisado = 1;
        } else if (!med_falta(m)) {
            p->med[m].avisado = 0;
        }
    }
}

static bool cabecera(const char *titulo, const char *volver)
{
    int w = 0;
    bool v = false;
    g_rect(0, 0, ANCHO_PANT, 40, 1, C_BARRA);
    if (volver) {
        w = gui_ancho(F27, volver)+26;
        if (w < 70) w = 70;
        v = g_boton(6, 6, w, 28, F27, volver, C_GRIS, C_BLANCO);
    }
    g_texto(w+20, 6, F29, 0, C_BLANCO, titulo);
    return v;
}

static void linea_items(char *s, const Casilla *c, int i)
{
    sprintf(s, "%s " S_POR "%d", perfil()->med[c->item[i].med].nombre, c->item[i].cant);
}

enum { AS_LLENA, AS_APAGADA, AS_HUECA, AS_NADA, AS_SALIDA };

#define R_RUEDA 96
#define R_CASILLA 11

static void ruleta_pos(int cx, int cy, float k, int r, int *x, int *y)
{
    float a = k*2.0f*PI_F/N_SECTORES;
    float sx = r*sinf(a), cy_ = r*cosf(a);
    *x = cx-(int)(sx+(sx >= 0 ? 0.5f : -0.5f)); // sector 0 abajo, sentido horario
    *y = cy+(int)(cy_+(cy_ >= 0 ? 0.5f : -0.5f));
}

static void ruleta(int cx, int cy, const uint8_t *aspecto, int sel, int hoy, const char *hub1, const char *hub2)
{
    int k, d, x, y, x2, y2;

    g_circulo(cx, cy, R_RUEDA+16, C_PANEL);
    for (d = 0; d <= 7; d++) {
        ruleta_pos(cx, cy, 3*d+0.5f, 47, &x, &y);
        ruleta_pos(cx, cy, 3*d+0.5f, R_RUEDA+16, &x2, &y2);
        g_linea(x, y, x2, y2, 2, C_FONDO);
    }
    g_circulo(cx, cy, 48, C_LINEA);
    g_circulo(cx, cy, 46, C_FONDO);
    for (d = 0; d < 7; d++) {
        ruleta_pos(cx, cy, 3*d+2, R_RUEDA-31, &x, &y);
        if (d == hoy) g_circulo(x, y, 11, C_AZUL);
        g_texto(x, y+1, F27, OPT_CENTER, d == hoy ? C_BLANCO : C_TENUE, DIA_LETRA[d]);
    }
    for (k = 1; k <= N_CASILLAS; k++) {
        uint32_t col = TOMA_COLOR[cas_toma(k)];
        ruleta_pos(cx, cy, (float)k, R_RUEDA, &x, &y);
        if (k == sel) {
            g_circulo(x, y, R_CASILLA+5, C_BLANCO);
            g_circulo(x, y, R_CASILLA+2, C_PANEL);
        }
        switch (aspecto[k-1]) {
        case AS_LLENA:
            g_circulo(x, y, R_CASILLA, col);
            break;
        case AS_APAGADA:
            g_circulo(x, y, R_CASILLA, gui_mezcla(C_PANEL, col, 25));
            g_check(x, y+1, 11, gui_mezcla(C_PANEL, col, 75));
            break;
        case AS_HUECA:
            g_anillo(x, y, R_CASILLA, 3, col, C_PANEL);
            break;
        case AS_SALIDA:
            g_circulo(x, y, R_CASILLA, 0x050E18);
            g_linea(x-4, y-4, x+4, y+4, 2, C_TENUE);
            g_linea(x-4, y+4, x+4, y-4, 2, C_TENUE);
            break;
        default:
            g_anillo(x, y, R_CASILLA, 2, C_LINEA, C_PANEL);
            break;
        }
    }
    ruleta_pos(cx, cy, 0, R_RUEDA, &x, &y);
    g_borde(x-11, y-11, 22, 22, 5, 1, C_LINEA, 0x050E18);
    g_texto(cx, cy-6, F29, OPT_CENTER, C_BLANCO, hub1);
    g_texto(cx, cy+15, F26, OPT_CENTER, C_TENUE, hub2);
}

static int ruleta_toque(int cx, int cy)
{
    int dx, dy, r2, k;
    float a;
    if (!g_click(cx-R_RUEDA-16, cy-R_RUEDA-16, 2*R_RUEDA+32, 2*R_RUEDA+32)) return 0;
    dx = tactil.x0-cx;
    dy = tactil.y0-cy;
    r2 = dx*dx+dy*dy;
    if (r2 < 50*50 || r2 > (R_RUEDA+20)*(R_RUEDA+20)) return 0;
    a = atan2f((float)-dx, (float)dy);
    if (a < 0) a += 2*PI_F;
    k = (int)(a*N_SECTORES/(2*PI_F)+0.5f)%N_SECTORES;
    return k;
}

static void p_inicio(void)
{
    Perfil *p = perfil();
    uint8_t asp[N_CASILLAS];
    char s[48], h[8];
    int k, total, hechas, min, i, n;
    int orden[MAX_MEDS];

    for (k = 1; k <= N_CASILLAS; k++) {
        Casilla *c = casilla(k);
        if (c->estado == CAS_TOMADA || c->estado == CAS_TARDE || c->estado == CAS_DADA) asp[k-1] = AS_APAGADA;
        else if (c->estado == CAS_LLENA) asp[k-1] = AS_LLENA;
        else if (c->n > 0) asp[k-1] = AS_HUECA;
        else asp[k-1] = AS_NADA;
    }
    hechas = tomas_hechas(&total);
    sprintf(s, "%d/%d", hechas, total);
    k = tomas_siguiente(&min);
    ruleta(128, 152, asp, k, ahora.dsem, s, "tomadas");
    i = ruleta_toque(128, 152);
    if (i > 0) {
        horario_sel = i;
        abre_pin(PIN_ENTRAR, P_HORARIO);
    }

    g_rect(0, 0, ANCHO_PANT, 32, 1, C_BARRA);
    g_avatar(19, 16, 24, AVATAR_COLOR[p->color & 3], p->nombre);
    g_texto(38, 4, F28, 0, C_BLANCO, p->nombre);
    if (!esp_conectado()) g_texto(312, 8, F26, 0, C_TENUE, "Sin Wi-Fi");
    else if (!imagen_wifi(350, 0, C_VERDE_CL)) g_texto(312, 8, F26, 0, C_TENUE, "Wi-Fi");
    if (g_boton(388, 3, 86, 26, F27, "Ajustes", C_GRIS, C_BLANCO)) abre_pin(PIN_ENTRAR, P_MENU);

    sprintf(s, "%02d:%02d", ahora.hora, ahora.min);
    g_texto(254, 32, F31, 0, C_BLANCO, s);
    g_texto(378, 38, F27, 0, C_TENUE, DIA_NOMBRE[ahora.dsem]);
    sprintf(s, "%d %s", ahora.dia, MES_CORTO[ahora.mes-1]);
    g_texto(378, 58, F27, 0, C_TENUE, s);

    g_rect(254, 88, 218, 92, 8, C_PANEL);
    g_texto(264, 95, F26, 0, C_TENUE, "PRÓXIMA TOMA");
    if (toma.estado == TS_GIRANDO) {
        g_texto(264, 120, F28, 0, C_BLANCO, "Preparando la dosis...");
    } else if (toma.desincronizada) {
        g_texto(264, 116, F28, 0, C_AMBAR, "Revisa la ruleta");
        g_texto(264, 142, F27, 0, C_TENUE, "Menú > Rellenar");
    } else if (k == 0) {
        g_texto(264, 120, F28, 0, C_TENUE, "Sin tomas programadas");
    } else {
        Casilla *c = casilla(k);
        if (min == 0) strcpy(s, "ahora");
        else if (min < 60) sprintf(s, "en %d min", min);
        else if (min < 24*60) sprintf(s, "en %d h %02d", min/60, min%60);
        else sprintf(s, "el %s", DIA_CORTO[cas_dia(k)]);
        g_texto(462, 95, F26, OPT_RIGHTX, C_TENUE, s);
        g_circulo(271, 126, 6, TOMA_COLOR[cas_toma(k)]);
        hora_texto(h, c->hora);
        sprintf(s, "%s " S_PUNTO " %s", TOMA_NOMBRE[cas_toma(k)], h);
        g_texto(284, 112, F29, 0, C_BLANCO, s);
        if (toma.falta_vaso || !hw_vaso_presente()) {
            g_texto(264, 146, F28, 0, C_AMBAR, "Pon el vaso en su sitio");
        } else if (toma.bloqueada) {
            g_texto(264, 146, F28, 0, C_AMBAR, "Quita el vaso anterior");
        } else if (c->estado != CAS_LLENA && !dat.demo) {
            g_texto(264, 146, F28, 0, C_AMBAR, "Casilla sin rellenar");
        } else {
            for (i = 0; i < c->n && i < 2; i++) {
                char t[48];
                if (i == 1 && c->n > 2) {
                    sprintf(s, "y %d más", c->n-1);
                } else {
                    linea_items(t, c, i);
                    gui_recorta(s, t, F27, 200);
                }
                g_texto(264, 138+19*i, F27, 0, C_BLANCO, s);
            }
        }
    }

    g_rect(254, 188, 218, 78, 8, C_PANEL);
    g_texto(264, 192, F26, 0, C_TENUE, "QUEDAN EN LA CAJA");
    n = p->n_meds;
    for (i = 0; i < n; i++) orden[i] = i;
    for (i = 1; i < n; i++) { // ordena por los días que quedan
        int j = i, a = orden[i], da = med_dias(a);
        if (da < 0) da = 9999;
        while (j > 0) {
            int db = med_dias(orden[j-1]);
            if (db < 0) db = 9999;
            if (db <= da) break;
            orden[j] = orden[j-1];
            j--;
        }
        orden[j] = a;
    }
    if (n == 0) g_texto(264, 222, F27, 0, C_TENUE, "Sin medicamentos");
    for (i = 0; i < n && i < 4; i++) {
        int m = orden[i], x = 264+(i%2)*104, y = 210+(i/2)*27;
        int sem = med_semana(m), pct = sem ? p->med[m].stock*50/sem : 100;
        uint32_t col = med_falta(m) ? C_AMBAR : C_VERDE;
        {
            char palabra[LEN_MED];
            int j = 0;
            while (p->med[m].nombre[j] && p->med[m].nombre[j] != ' ' && j < LEN_MED-1) {
                palabra[j] = p->med[m].nombre[j];
                j++;
            }
            palabra[j] = 0;
            gui_recorta(s, palabra, F26, 66);
        }
        g_texto(x, y+3, F26, 0, med_falta(m) ? C_AMBAR : C_BLANCO, s);
        sprintf(s, "%d", p->med[m].stock);
        g_texto(x+94, y-3, F28, OPT_RIGHTX, col, s);
        g_barra(x, y+20, 94, 3, pct, col, C_OSCURO);
    }
}

static const uint32_t GRAD_ARRIBA[TOMAS_DIA] = {0xEDB22EUL, 0xF59D4CUL, 0x9C88F0UL};
static const uint32_t GRAD_ABAJO[TOMAS_DIA] = {0xC98512UL, 0xD7642AUL, 0x6A52D2UL};

static void p_aviso(void)
{
    int k = toma.casilla, t = cas_toma(k), i, x, w, seg;
    Casilla *c = casilla(k);
    uint32_t medio = gui_mezcla(GRAD_ARRIBA[t], GRAD_ABAJO[t], 50);
    uint32_t oscuro = gui_mezcla(GRAD_ABAJO[t], 0x000000, 45);
    char s[64], q[48];

    g_degradado(0, 0, GRAD_ARRIBA[t], 0, ALTO_PANT, GRAD_ABAJO[t]);
    hora_texto(s, c->hora);
    g_texto(18, 8, F30, 0, C_BLANCO, s);
    g_rect(376, 12, 90, 26, 6, gui_mezcla(medio, 0x000000, 18));
    g_texto(421, 25, F27, OPT_CENTER, C_BLANCO, TOMA_NOMBRE[t]);
    g_texto(ANCHO_PANT/2, 50, F31, OPT_CENTERX, C_BLANCO, "Hora de la pastilla");

    sprintf(q, "%s", dat.mensaje);
    w = gui_ancho(F28, q)+36;
    if (w > 300) w = 300;
    g_rect(66, 108, w, 38, 19, C_BLANCO);
    gui_recorta(s, q, F28, w-30);
    g_texto(66+w/2, 127, F28, OPT_CENTER, oscuro, s);
    g_avatar(46, 127, 34, 0x5B8DEFUL, dat.cuidador);

    x = 24;
    for (i = 0; i < c->n; i++) {
        linea_items(q, c, i);
        w = gui_ancho(F28, q)+24;
        if (x+w > 456 || (i < c->n-1 && x+w+60 > 456)) {
            sprintf(s, "+%d", c->n-i);
            g_rect(x, 156, 52, 30, 6, gui_mezcla(medio, 0x000000, 16));
            g_texto(x+26, 171, F28, OPT_CENTER, C_BLANCO, s);
            break;
        }
        g_rect(x, 156, w, 30, 6, gui_mezcla(medio, 0x000000, 16));
        g_texto(x+w/2, 171, F28, OPT_CENTER, C_BLANCO, q);
        x += w+10;
    }

    g_rect(24, 196, 432, 46, 8, C_BLANCO);
    g_texto(44, 201, F30, 0, oscuro, "Coge el vasito");
    g_flecha(446, 219, 34, 11, GRAD_ABAJO[t]);

    seg = tomas_seg_siguiente_aviso();
    if (toma.estado == TS_AVISO) sprintf(s, "Segundo aviso en %d:%02d", seg/60, seg%60);
    else sprintf(s, "Aviso a %s en %d:%02d", dat.cuidador, seg/60, seg%60);
    g_texto(24, 250, F26, 0, C_BLANCO, s);
    g_barra(200, 255, 256, 6, tomas_pct_siguiente_aviso(), C_BLANCO, gui_mezcla(GRAD_ABAJO[t], 0x000000, 25));

    if (g_click(0, 0, ANCHO_PANT, ALTO_PANT)) hw_sonido_parar();
}

static void p_no_atendido(void)
{
    static const char *const ev[3] = {"Primer aviso sonoro", "Segundo aviso sonoro", "Mensaje a %s (Telegram)"};
    int k = toma.casilla, i, y = 106;
    char s[64], h[8];

    g_degradado(0, 0, 0xDB4A3FUL, 0, ALTO_PANT, 0xA62A22UL);
    g_texto(20, 10, F31, 0, C_BLANCO, "Vaso sin recoger");
    hora_texto(h, casilla(k)->hora);
    sprintf(s, "Toma de las %s " S_PUNTO " %s", h, TOMA_NOMBRE[cas_toma(k)]);
    g_texto(22, 60, F28, 0, C_BLANCO, s);

    g_rect(20, 96, 440, 100, 8, 0xA9352CUL);
    for (i = 0; i < 3; i++) {
        if (toma.hora_ev[i] < 0) continue;
        g_circulo(42, y+10, 9, C_BLANCO);
        g_check(42, y+10, 11, 0xB3342BUL);
        hora_texto(h, toma.hora_ev[i]);
        g_texto(60, y, F27, 0, 0xF6D5D2UL, h);
        sprintf(s, ev[i], dat.cuidador);
        g_texto(112, y, F27, 0, C_BLANCO, s);
        if (i == 2) {
            g_rect(360, y-1, 88, 22, 6, toma.telegram_ok ? C_VERDE : C_GRIS);
            g_texto(404, y+10, F26, OPT_CENTER, C_BLANCO, toma.telegram_ok ? "enviado" : "sin conexión");
        }
        y += 29;
    }
    g_rect(20, 206, 440, 54, 8, C_ROJO_OSC);
    g_texto(36, 211, F28, 0, C_BLANCO, "La siguiente dosis no caerá");
    g_texto(36, 233, F28, 0, C_BLANCO, "hasta que se retire el vaso.");
    if (g_click(0, 0, ANCHO_PANT, ALTO_PANT)) hw_sonido_parar();
}

static void p_tomada(void)
{
    char s[40];
    g_degradado(0, 0, 0x3DBB73UL, 0, ALTO_PANT, 0x23874DUL);
    g_circulo(240, 92, 46, C_BLANCO);
    g_check(240, 94, 46, 0x2E9E5BUL);
    g_texto(240, 150, F31, OPT_CENTERX, C_BLANCO, "Dosis tomada");
    sprintf(s, "¡Muy bien, %s!", perfil()->nombre);
    g_texto(240, 214, F29, OPT_CENTERX, C_BLANCO, s);
}

static void pin_comprobar(void)
{
    if (pin_modo == PIN_ENTRAR) {
        if (memcmp(pin_buf, dat.pin, 4) == 0) {
            pin_fallos = 0;
            ir(pin_destino);
        } else {
            pin_error = true;
            if (++pin_fallos >= 3) {
                pin_bloqueo = t_ms+60000;
                pin_fallos = 0;
            }
        }
    } else if (pin_modo == PIN_NUEVO) {
        memcpy(pin_nuevo, pin_buf, 4);
        pin_modo = PIN_REPITE;
        pin_error = false;
    } else {
        if (memcmp(pin_nuevo, pin_buf, 4) == 0) {
            memcpy(dat.pin, pin_nuevo, 4);
            datos_guardar();
            ir(P_AJUSTES);
        } else {
            pin_modo = PIN_NUEVO;
            pin_error = true;
        }
    }
    pin_n = 0;
}

static void p_pin(void)
{
    static const char *const TIT[3] = {"Zona del cuidador", "Nuevo PIN", "Repite el PIN"};
    static const char *const SUB[3] = {"Introduce el PIN", "Elige 4 cifras", "Otra vez, para confirmar"};
    static const char *const TECLA[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "Borrar", "0", "OK"};
    bool bloqueado = t_ms < pin_bloqueo;
    char s[32];
    int i;

    g_rect(26, 42, 34, 26, 4, C_AZUL);
    g_tijera(20, 20, 50, 23);
    g_anillo(43, 42, 11, 4, C_AZUL, C_FONDO);
    g_tijera_fin();
    g_circulo(43, 54, 3, C_FONDO);

    g_texto(24, 84, F29, 0, C_BLANCO, TIT[pin_modo]);
    g_texto(24, 118, F27, 0, C_TENUE, SUB[pin_modo]);
    for (i = 0; i < 4; i++) {
        if (i < pin_n) g_circulo(36+32*i, 168, 9, C_BLANCO);
        else g_anillo(36+32*i, 168, 9, 2, C_BLANCO, C_FONDO);
    }
    if (bloqueado) {
        sprintf(s, "Espera %d s", (int)((pin_bloqueo-t_ms)/1000)+1);
        g_texto(24, 192, F27, 0, C_AMBAR, s);
    } else if (pin_error) {
        g_texto(24, 192, F27, 0, 0xFF8A80UL, pin_modo == PIN_ENTRAR ? "PIN incorrecto" : "No coinciden");
    }
    if (g_boton(24, 222, 120, 38, F27, "Cancelar", C_GRIS, C_BLANCO)) ir(pin_modo == PIN_ENTRAR ? P_INICIO : P_AJUSTES);

    for (i = 0; i < 12; i++) {
        int x = 246+(i%3)*76, y = 14+(i/3)*62;
        uint32_t fondo = (i == 11) ? C_VERDE : (i == 9 ? C_GRIS : C_AZUL);
        int f = (i == 9) ? F27 : (i == 11 ? F29 : F30);
        if (g_boton(x, y, 70, 56, f, TECLA[i], bloqueado ? C_GRIS : fondo, C_BLANCO) && !bloqueado) {
            if (i == 9) {
                if (pin_n > 0) pin_n--;
            } else if (i == 11) {
                if (pin_n == 4) pin_comprobar();
            } else if (pin_n < 4) {
                pin_buf[pin_n++] = TECLA[i][0];
                pin_error = false;
            }
        }
    }
}

static void p_menu(void)
{
    static const char *const NOM[6] = {"Horario", "Rellenar", "Stock", "Perfiles", "Historial", "Ajustes"};
    static const uint32_t COL[6] = {C_AZUL, C_VERDE, C_AMBAR, C_CENA, 0x5FB3C9UL, C_TENUE};
    static const Pantalla DEST[6] = {P_HORARIO, P_RELLENAR, P_STOCK, P_PERFILES, P_HISTORIAL, P_AJUSTES};
    char sub[6][32];
    int i, faltan = meds_que_faltan(), rell = casillas_por_rellenar();

    strcpy(sub[0], "Qué y a qué hora");
    if (rell) sprintf(sub[1], "%d por rellenar", rell);
    else strcpy(sub[1], "Todo relleno");
    if (faltan) sprintf(sub[2], "%d por comprar", faltan);
    else strcpy(sub[2], "Todo bien");
    sprintf(sub[3], "%s activo", perfil()->nombre);
    strcpy(sub[4], "Tomas y retrasos");
    strcpy(sub[5], "Sonido, hora, PIN");

    if (cabecera("Menú del cuidador", "Salir")) ir(P_INICIO);
    g_texto(438, 12, F26, OPT_RIGHTX, C_TENUE, perfil()->nombre);
    g_avatar(456, 20, 24, AVATAR_COLOR[perfil()->color & 3], perfil()->nombre);

    for (i = 0; i < 6; i++) {
        int x = 10+(i%3)*156, y = 50+(i/3)*110;
        g_rect(x, y, 146, 100, 8, g_dentro(x, y, 146, 100) ? C_PANEL : C_PANEL2);
        g_rect(x, y+12, 4, 76, 2, COL[i]);
        g_texto(x+16, y+22, F29, 0, C_BLANCO, NOM[i]);
        g_texto(x+16, y+58, F26, 0, (i == 2 && faltan) ? C_AMBAR : C_TENUE, sub[i]);
        if (i == 2 && faltan) {
            char n[4];
            sprintf(n, "%d", faltan);
            g_circulo(x+126, y+20, 11, C_AMBAR);
            g_texto(x+126, y+21, F27, OPT_CENTER, C_AMBAR_OSC, n);
        }
        if (g_click(x, y, 146, 100)) {
            if (DEST[i] == P_HORARIO) {
                int m;
                horario_sel = tomas_siguiente(&m);
                if (!horario_sel) horario_sel = 1;
            }
            if (DEST[i] == P_RELLENAR) {
                rell_n = prepara_rellenar(rell_lista, rell_vaciar);
                rell_paso = 0;
            }
            if (DEST[i] == P_STOCK) {
                stock_pagina = 0;
                stock_tras_rellenar = false;
            }
            if (DEST[i] == P_PERFILES) perf_sel = dat.activo;
            ir(DEST[i]);
        }
    }
}

static void p_horario(void)
{
    uint8_t asp[N_CASILLAS];
    Casilla *c;
    char s[48], h[8];
    int k, i, t;

    for (k = 1; k <= N_CASILLAS; k++) asp[k-1] = casilla(k)->n > 0 ? AS_LLENA : AS_HUECA;
    ruleta(128, 138, asp, horario_sel, ahora.dsem, "Toca", "una casilla");
    k = ruleta_toque(128, 138);
    if (k > 0) horario_sel = k;

    g_texto(252, 8, F29, 0, C_BLANCO, "Horario semanal");
    for (t = 0; t < TOMAS_DIA; t++) {
        int y = 42+19*t;
        hora_texto(h, perfil()->cas[cas_dia(horario_sel)*TOMAS_DIA+t].hora);
        g_circulo(258, y+8, 5, TOMA_COLOR[t]);
        g_texto(270, y, F26, 0, C_TENUE, TOMA_NOMBRE[t]);
        g_texto(350, y, F26, 0, C_BLANCO, h);
    }

    k = horario_sel;
    c = casilla(k);
    g_borde(252, 104, 220, 116, 8, 2, C_BLANCO, C_PANEL);
    g_circulo(266, 120, 6, TOMA_COLOR[cas_toma(k)]);
    cas_titulo(s, k, false);
    g_texto(278, 107, F28, 0, C_BLANCO, s);
    hora_texto(h, c->hora);
    g_texto(262, 132, F30, 0, C_BLANCO, h);
    if (c->n == 0) g_texto(262, 176, F27, 0, C_TENUE, "Vacía: pulsa Editar");
    for (i = 0; i < c->n && i < 2; i++) {
        char t2[48];
        if (i == 1 && c->n > 2) {
            sprintf(s, "y %d más", c->n-1);
        } else {
            linea_items(t2, c, i);
            gui_recorta(s, t2, F27, 200);
        }
        g_texto(262, 172+20*i, F27, 0, C_BLANCO, s);
    }

    if (g_boton(252, 230, 86, 36, F27, "Volver", C_GRIS, C_BLANCO)) ir(P_MENU);
    if (g_boton(346, 230, 126, 36, F27, "Editar casilla", C_AZUL, C_BLANCO)) {
        edit_k = horario_sel;
        edit_cas = *casilla(edit_k);
        edit_igual = false;
        ir(P_EDITAR);
    }
}

static void p_editar(void)
{
    int t = cas_toma(edit_k), i, y;
    char s[48];

    if (cabecera("", "Volver")) ir(P_HORARIO);
    g_circulo(98, 20, 6, TOMA_COLOR[t]);
    cas_titulo(s, edit_k, false);
    g_texto(110, 6, F29, 0, C_BLANCO, s);
    if (g_boton(380, 6, 92, 28, F27, "Guardar", C_VERDE, C_BLANCO)) {
        if (edit_igual) {
            int d;
            for (d = 0; d < 7; d++) {
                Casilla *c = &perfil()->cas[d*TOMAS_DIA+t];
                uint8_t estado = c->estado;
                *c = edit_cas;
                c->estado = estado;
            }
        } else {
            uint8_t estado = casilla(edit_k)->estado;
            *casilla(edit_k) = edit_cas;
            casilla(edit_k)->estado = estado;
        }
        datos_guardar();
        ir(P_HORARIO);
    }

    g_texto(16, 56, F28, 0, C_BLANCO, "Hora");
    if (g_mas_menos(110, 50, 46, 38, S_MENOS) && edit_cas.hora >= TOMA_HORA_MIN[t]+PASO_HORA) edit_cas.hora -= PASO_HORA;
    hora_texto(s, edit_cas.hora);
    g_texto(208, 51, F30, OPT_CENTERX, C_BLANCO, s);
    if (g_mas_menos(260, 50, 46, 38, "+") && edit_cas.hora+PASO_HORA <= TOMA_HORA_MAX[t]) edit_cas.hora += PASO_HORA;
    g_interruptor(320, 57, edit_igual);
    if (g_click(316, 48, 160, 42)) edit_igual = !edit_igual;
    g_texto(380, 52, F26, 0, C_BLANCO, "Igual toda");
    g_texto(380, 68, F26, 0, C_BLANCO, "la semana");

    g_rect(16, 97, 448, 2, 1, C_LINEA);
    g_texto(16, 106, F26, 0, C_TENUE, "MEDICAMENTOS EN ESTA CASILLA");

    for (i = 0; i < edit_cas.n; i++) {
        y = 124+36*i;
        g_rect(10, y, 460, 32, 6, C_PANEL);
        gui_recorta(s, perfil()->med[edit_cas.item[i].med].nombre, F28, 262);
        g_texto(22, y+4, F28, 0, C_BLANCO, s);
        if (g_mas_menos(296, y+2, 36, 28, S_MENOS) && edit_cas.item[i].cant > 1) edit_cas.item[i].cant--;
        sprintf(s, "%d", edit_cas.item[i].cant);
        g_texto(351, y+2, F29, OPT_CENTERX, C_BLANCO, s);
        if (g_mas_menos(370, y+2, 36, 28, "+") && edit_cas.item[i].cant < MAX_CANT) edit_cas.item[i].cant++;
        if (g_boton(424, y+2, 40, 28, F27, "X", 0x5A2A33UL, C_BLANCO)) {
            int j;
            for (j = i; j < edit_cas.n-1; j++) edit_cas.item[j] = edit_cas.item[j+1];
            edit_cas.n--;
        }
    }
    if (edit_cas.n < MAX_ITEMS) {
        y = 124+36*edit_cas.n;
        if (g_boton_linea(10, y, 220, 30, F27, "+ Añadir medicamento", C_AZUL)) ir(P_ELEGIR_MED);
    }
}

static bool en_casilla(int m)
{
    int i;
    for (i = 0; i < edit_cas.n; i++)
        if (edit_cas.item[i].med == m) return true;
    return false;
}

static void anade_a_casilla(int m)
{
    if (m < 0 || edit_cas.n >= MAX_ITEMS || en_casilla(m)) return;
    edit_cas.item[edit_cas.n].med = m;
    edit_cas.item[edit_cas.n].cant = 1;
    edit_cas.n++;
}

static void p_elegir_med(void)
{
    Perfil *p = perfil();
    char s[64], t[40];
    int i;

    cas_titulo(t, edit_k, true);
    sprintf(s, "Añadir a %s", t);
    if (cabecera(s, "Volver")) ir(P_EDITAR);
    for (i = 0; i <= p->n_meds && i < 10; i++) {
        int x = 10+(i%2)*235, y = 48+(i/2)*44;
        if (i == p->n_meds) {
            if (p->n_meds < MAX_MEDS && g_boton_linea(x, y, 225, 38, F27, "+ Nuevo medicamento", C_AZUL)) {
                tec_a_casilla = true;
                abre_teclado(TEC_MED_NUEVO, -1, "", LEN_MED, P_EDITAR);
            }
            break;
        }
        gui_recorta(s, p->med[i].nombre, F28, 205);
        if (en_casilla(i)) {
            g_rect(x, y, 225, 38, 6, C_PANEL);
            g_texto(x+112, y+19, F28, OPT_CENTER, C_LINEA, s);
        } else if (g_boton(x, y, 225, 38, F28, s, C_PANEL2, C_BLANCO)) {
            anade_a_casilla(i);
            ir(P_EDITAR);
        }
    }
}

static void p_rellenar(void)
{
    uint8_t asp[N_CASILLAS];
    char s[48], t[48];
    int k, i, sel = 0, alto;

    bool vaciar = rell_paso < rell_n && rell_vaciar[rell_paso];

    if (rell_paso < rell_n) sel = rell_lista[rell_paso];
    for (k = 1; k <= N_CASILLAS; k++) {
        Casilla *c = casilla(k);
        if (k == dat.posicion) asp[k-1] = AS_SALIDA;
        else if (k == sel && vaciar) asp[k-1] = AS_LLENA;
        else if (c->n == 0) asp[k-1] = AS_NADA;
        else if (c->estado == CAS_LLENA) asp[k-1] = AS_LLENA;
        else asp[k-1] = AS_HUECA;
    }
    sprintf(s, "%d/%d", rell_paso < rell_n ? rell_paso+1 : rell_n, rell_n);
    ruleta(128, 136, asp, sel, -1, s, "paso");
    if (dat.posicion == 0) g_texto(128, 254, F26, OPT_CENTERX, C_TENUE, "salida");
    if (g_boton(6, 6, 64, 26, F27, "Salir", C_GRIS, C_BLANCO)) {
        datos_guardar();
        ir(P_MENU);
    }

    g_texto(252, 8, F29, 0, C_BLANCO, "Rellenar ruleta");
    if (rell_n == 0) {
        g_texto(252, 60, F28, 0, C_BLANCO, "No hay casillas");
        g_texto(252, 86, F28, 0, C_BLANCO, "por rellenar.");
        g_texto(252, 120, F26, 0, C_TENUE, "Configura el horario primero");
        g_texto(252, 136, F26, 0, C_TENUE, "o espera a que se vacíen.");
        if (g_boton(356, 214, 116, 44, F28, "Volver", C_GRIS, C_BLANCO)) ir(P_MENU);
        return;
    }
    g_barra(252, 44, 218, 6, rell_paso*100/rell_n, C_VERDE, C_OSCURO);
    sprintf(s, "Paso %d de %d", rell_paso+1, rell_n);
    g_texto(252, 54, F26, 0, C_TENUE, s);

    g_borde(252, 78, 220, 124, 8, 2, C_BLANCO, C_PANEL);
    g_circulo(266, 94, 6, TOMA_COLOR[cas_toma(sel)]);
    cas_titulo(s, sel, false);
    g_texto(278, 81, F28, 0, C_BLANCO, s);
    if (vaciar) {
        g_texto(262, 108, F26, 0, C_AMBAR, "Ya pasó su hora:");
        g_texto(262, 130, F28, 0, C_BLANCO, "Saca las pastillas");
        g_texto(262, 154, F28, 0, C_BLANCO, "de la casilla blanca.");
        g_texto(262, 180, F26, 0, C_TENUE, "Si no, caerían con la siguiente.");
    }
    alto = casilla(sel)->n > 2 ? 18 : 24;
    if (!vaciar) g_texto(262, 108, F26, 0, C_TENUE, "Pon en la casilla blanca:");
    for (i = 0; i < casilla(sel)->n && !vaciar; i++) {
        Casilla *c = casilla(sel);
        sprintf(t, "%d " S_POR " %s", c->item[i].cant, perfil()->med[c->item[i].med].nombre);
        gui_recorta(s, t, alto == 24 ? F28 : F27, 200);
        g_texto(262, 128+alto*i, alto == 24 ? F28 : F27, 0, C_BLANCO, s);
    }

    if (g_boton(252, 214, 96, 44, F27, "Anterior", C_GRIS, C_BLANCO) && rell_paso > 0) {
        Casilla *c;
        rell_paso--;
        c = casilla(rell_lista[rell_paso]);
        if (!rell_vaciar[rell_paso])
            for (i = 0; i < c->n; i++) perfil()->med[c->item[i].med].stock += c->item[i].cant;
        c->estado = rell_antes[rell_paso];
    }
    if (g_boton(356, 214, 116, 44, F28, rell_paso == rell_n-1 ? "Terminar" : "Siguiente", C_VERDE, C_BLANCO)) {
        Casilla *c = casilla(sel);
        rell_antes[rell_paso] = c->estado;
        if (vaciar) {
            c->estado = CAS_VACIA;
        } else {
            c->estado = CAS_LLENA;
            for (i = 0; i < c->n; i++) {
                Medicamento *m = &perfil()->med[c->item[i].med];
                m->stock -= c->item[i].cant;
                if (m->stock < 0) m->stock = 0;
            }
        }
        if (++rell_paso >= rell_n) {
            toma.desincronizada = false;
            datos_guardar();
            stock_pagina = 0;
            stock_tras_rellenar = true;
            ir(P_STOCK);
        }
    }
}

static void p_stock(void)
{
    Perfil *p = perfil();
    char s[48];
    int i, paginas = (p->n_meds+3)/4;

    if (cabecera(stock_tras_rellenar ? "¿Cuántas quedan?" : "Medicamentos y stock", "Volver")) {
        revisa_stock();
        datos_guardar();
        ir(P_MENU);
    }
    if (paginas > 1) {
        sprintf(s, "%d/%d", stock_pagina+1, paginas);
        if (g_boton(326, 6, 48, 28, F27, s, C_GRIS, C_BLANCO)) stock_pagina = (stock_pagina+1)%paginas;
    }
    if (p->n_meds < MAX_MEDS && g_boton(380, 6, 92, 28, F27, "+ Nuevo", C_AZUL, C_BLANCO)) {
        tec_a_casilla = false;
        abre_teclado(TEC_MED_NUEVO, -1, "", LEN_MED, P_STOCK);
    }
    g_texto(16, 48, F26, 0, C_TENUE, "MEDICAMENTO");
    g_texto(184, 48, F26, 0, C_TENUE, "SEMANA");
    g_texto(262, 48, F26, 0, C_TENUE, "EN LA CAJA");
    g_texto(386, 48, F26, 0, C_TENUE, "LLEGA PARA");
    if (p->n_meds == 0) g_texto(240, 140, F28, OPT_CENTERX, C_TENUE, "Añade un medicamento con + Nuevo");

    for (i = 0; i < 4; i++) {
        int m = stock_pagina*4+i, y = 68+50*i, sem, dias;
        bool falta;
        if (m >= p->n_meds) break;
        sem = med_semana(m);
        dias = med_dias(m);
        falta = med_falta(m);
        g_rect(8, y, 464, 44, 6, C_PANEL);
        if (falta) g_rect(8, y, 5, 44, 2, C_AMBAR);
        gui_recorta(s, p->med[m].nombre, F28, 160);
        g_texto(18, y+9, F28, 0, C_BLANCO, s);
        if (g_click(8, y, 170, 44)) abre_teclado(TEC_MED_EDITAR, m, p->med[m].nombre, LEN_MED, P_STOCK);
        sprintf(s, sem ? "%d" : "-", sem);
        g_texto(209, y+9, F28, OPT_CENTERX, C_TENUE, s);
        if (g_mas_menos(262, y+6, 32, 32, S_MENOS) && p->med[m].stock > 0) p->med[m].stock--;
        sprintf(s, "%d", p->med[m].stock);
        g_texto(316, y+9, F28, OPT_CENTERX, C_BLANCO, s);
        if (g_mas_menos(338, y+6, 32, 32, "+") && p->med[m].stock < 999) p->med[m].stock++;
        if (dias < 0) {
            g_texto(386, y+14, F26, 0, C_TENUE, "No se usa");
        } else if (falta) {
            sprintf(s, dias == 1 ? "%d día" : "%d días", dias);
            g_rect(384, y+8, 82, 28, 6, C_AMBAR);
            g_texto(425, y+22, F27, OPT_CENTER, C_AMBAR_OSC, s);
        } else {
            if (dias >= 56) strcpy(s, "+8 sem.");
            else sprintf(s, "%d sem.", dias/7);
            g_texto(390, y+11, F27, 0, C_VERDE_CL, s);
        }
    }
}

static void tec_guardar(void)
{
    Perfil *p = perfil();
    int m;
    switch (tec_modo) {
    case TEC_MED_NUEVO:
        m = med_nuevo(tec_buf);
        if (tec_a_casilla) anade_a_casilla(m);
        break;
    case TEC_MED_EDITAR:
        strncpy(p->med[tec_idx].nombre, tec_buf, LEN_MED-1);
        break;
    case TEC_PERFIL_NUEVO:
        perf_sel = perfil_nuevo(tec_buf);
        if (perf_sel < 0) perf_sel = dat.activo;
        break;
    case TEC_PERFIL_EDITAR:
        strncpy(dat.perfil[tec_idx].nombre, tec_buf, LEN_NOMBRE-1);
        break;
    }
    datos_guardar();
}

static void tec_tecla(char ch)
{
    int n = strlen(tec_buf);
    if (n >= tec_max-1) return;
    if (ch >= 'A' && ch <= 'Z' && !tec_mayus) ch += 'a' - 'A';
    tec_buf[n] = ch;
    tec_buf[n+1] = 0;
    if (ch != ' ') tec_mayus = false;
}

static void p_teclado(void)
{
    static const char *const FILAS[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    static const char *const TIT[4] = {"Nuevo medicamento", "Editar", "Nombre del perfil", "Nombre del perfil"};
    char s[4];
    int r, j, x;

    if (cabecera(TIT[tec_modo], "Cancelar")) ir(tec_volver);
    if (tec_modo == TEC_MED_EDITAR) {
        bool conf = t_ms < tec_confirmar;
        if (g_boton(272, 6, 100, 28, F27, conf ? "¿Seguro?" : "Eliminar", 0x8E2B2BUL, C_BLANCO)) {
            if (conf) {
                med_borrar(tec_idx);
                datos_guardar();
                ir(tec_volver);
            } else {
                tec_confirmar = t_ms+3000;
            }
        }
    }
    if (g_boton(380, 6, 92, 28, F27, "Guardar", C_VERDE, C_BLANCO) && tec_buf[0]) {
        tec_guardar();
        ir(tec_volver);
    }

    g_borde(12, 48, 456, 40, 6, 2, C_AZUL, C_OSCURO);
    g_texto(24, 54, F29, 0, C_BLANCO, tec_buf);
    if ((t_ms/500)%2) {
        x = 24+gui_ancho(F29, tec_buf)+2;
        g_rect(x, 56, 2, 24, 1, C_BLANCO);
    }

    for (r = 0; r < 4; r++) {
        int n = strlen(FILAS[r]), y = 98+34*r;
        float paso = 45.9f, x0 = 12.0f;
        if (r == 2) x0 = 12.0f+(456.0f-(n*paso-3.0f))/2.0f;
        for (j = 0; j < n; j++) {
            char ch = FILAS[r][j];
            x = (int)(x0+j*paso);
            s[0] = (ch >= 'A' && ch <= 'Z' && !tec_mayus) ? ch+('a' - 'A') : ch;
            s[1] = 0;
            if (g_boton(x, y, 43, 30, F28, s, C_PANEL2, C_BLANCO)) tec_tecla(ch);
        }
        if (r == 3) {
            x = (int)(x0+7*paso);
            if (g_boton(x, y, 468-x, 30, F27, "Borrar", C_GRIS, C_BLANCO) && tec_buf[0]) tec_buf[strlen(tec_buf)-1] = 0;
        }
    }
    if (g_boton(12, 234, 96, 32, F27, "Mayús", tec_mayus ? C_AZUL : C_GRIS, C_BLANCO)) tec_mayus = !tec_mayus;
    if (g_boton(114, 234, 252, 32, F27, "Espacio", C_PANEL2, C_BLANCO)) tec_tecla(' ');
    if (g_boton(372, 234, 46, 32, F28, ".", C_GRIS, C_BLANCO)) tec_tecla('.');
    if (g_boton(422, 234, 46, 32, F28, "-", C_GRIS, C_BLANCO)) tec_tecla('-');
}

static void p_perfiles(void)
{
    char s[48];
    int i, nuevo = -1;
    bool conf = t_ms < perf_confirmar;

    if (cabecera("Perfiles", "Volver")) ir(P_MENU);
    g_texto(470, 12, F26, OPT_RIGHTX, C_TENUE, "Cada perfil guarda su horario y su stock");

    for (i = 0; i < MAX_PERFILES; i++) {
        Perfil *p = &dat.perfil[i];
        int x = 12+i*156;
        if (!p->usado) {
            if (nuevo >= 0) continue;
            nuevo = i;
            g_borde(x, 50, 144, 164, 8, 2, C_LINEA, g_dentro(x, 50, 144, 164) ? C_PANEL : C_FONDO);
            g_texto(x+72, 78, F31, OPT_CENTERX, C_TENUE, "+");
            g_texto(x+72, 140, F28, OPT_CENTERX, C_TENUE, "Nuevo perfil");
            if (g_click(x, 50, 144, 164)) abre_teclado(TEC_PERFIL_NUEVO, i, "", LEN_NOMBRE, P_PERFILES);
            continue;
        }
        g_borde(x, 50, 144, 164, 8, 2, i == perf_sel ? C_BLANCO : C_PANEL, C_PANEL);
        g_avatar(x+72, 92, 64, AVATAR_COLOR[p->color & 3], p->nombre);
        gui_recorta(s, p->nombre, F29, 132);
        g_texto(x+72, 128, F29, OPT_CENTERX, C_BLANCO, s);
        g_rect(x+32, 160, 80, 22, 6, i == dat.activo ? C_VERDE : C_GRIS);
        g_texto(x+72, 171, F26, OPT_CENTER, C_BLANCO, i == dat.activo ? "Activo" : "En pausa");
        if (i == dat.activo) {
            int total, hechas = tomas_hechas(&total);
            sprintf(s, "%d/%d tomas", hechas, total);
        } else if (p->pausa_desde) {
            sprintf(s, "desde el %d %s", (int)(p->pausa_desde%100), MES_CORTO[(p->pausa_desde/100)%100-1]);
        } else {
            strcpy(s, "sin usar");
        }
        g_texto(x+72, 188, F26, OPT_CENTERX, C_TENUE, s);
        if (g_click(x, 50, 144, 164)) {
            perf_sel = i;
            perf_confirmar = 0;
        }
    }

    if (g_boton(12, 224, 144, 40, F28, "Activar", perf_sel != dat.activo ? C_VERDE : C_GRIS, C_BLANCO) && perf_sel != dat.activo) {
        dat.perfil[dat.activo].pausa_desde = ahora.anio*10000UL+ahora.mes*100+ahora.dia;
        dat.activo = perf_sel;
        dat.perfil[dat.activo].pausa_desde = 0;
        datos_guardar();
    }
    if (g_boton(168, 224, 144, 40, F28, "Editar", C_AZUL, C_BLANCO))
        abre_teclado(TEC_PERFIL_EDITAR, perf_sel, dat.perfil[perf_sel].nombre, LEN_NOMBRE, P_PERFILES);
    if (g_boton(324, 224, 144, 40, F28, conf ? "¿Seguro?" : "Borrar", conf ? 0x8E2B2BUL : C_GRIS, C_BLANCO) && perf_sel != dat.activo) {
        if (conf) {
            perfil_borrar(perf_sel);
            perf_sel = dat.activo;
            datos_guardar();
            perf_confirmar = 0;
        } else {
            perf_confirmar = t_ms+3000;
        }
    }
}

static void p_ajustes(void)
{
    static const int Y[5] = {48, 84, 120, 156, 192};
    static const char *const LAB[5] = {"Volumen", "Aviso", "Hora", "Modo demo", "Telegram"};
    char s[48];
    int i, y;

    if (cabecera("Ajustes", "Volver")) {
        datos_guardar();
        ir(P_MENU);
    }
    for (i = 0; i < 5; i++) g_texto(16, Y[i]+5, F28, 0, C_BLANCO, LAB[i]);

    y = Y[0];
    if (g_dentro(140, y, 272, 36)) {
        int v = (tactil.x-150)*100/250;
        dat.volumen = v < 0 ? 0 : (v > 100 ? 100 : v);
        hw_volumen(dat.volumen);
    }
    if (g_click(140, y, 272, 36)) hw_sonido_prueba();
    g_barra(150, y+14, 250, 8, dat.volumen, C_AZUL, C_OSCURO);
    g_circulo(150+dat.volumen*250/100, y+18, 11, C_BLANCO);
    sprintf(s, "%d %%", dat.volumen);
    g_texto(414, y+7, F27, 0, C_BLANCO, s);

    y = Y[1];
    if (g_boton(150, y, 130, 32, F27, "Pitido", dat.aviso_grabado ? C_GRIS : C_AZUL, C_BLANCO)) dat.aviso_grabado = 0;
    if (g_boton(284, y, 186, 32, F27, "Mensaje grabado", dat.aviso_grabado ? C_AZUL : C_GRIS, C_BLANCO)) dat.aviso_grabado = 1;

    y = Y[2];
    g_circulo(156, y+17, 4, reloj_por_red ? C_VERDE : C_AMBAR);
    sprintf(s, "%02d:%02d " S_PUNTO " %d %s " S_PUNTO " %s", ahora.hora, ahora.min, ahora.dia, MES_CORTO[ahora.mes-1],
            reloj_por_red ? "NTP" : "manual");
    g_texto(166, y+7, F27, 0, C_BLANCO, s);
    if (g_boton(386, y, 84, 32, F27, "Cambiar", C_GRIS, C_BLANCO)) {
        hora_edit = ahora;
        ir(P_HORA);
    }

    y = Y[3];
    g_interruptor(150, y+5, dat.demo);
    g_texto(214, y+7, F27, 0, C_TENUE, "Tomas cada 30 s");
    if (g_click(140, y, 240, 36)) tomas_demo(!dat.demo);

    y = Y[4];
    if (t_ms < prueba_tg) {
        int r = prueba_tg_ok ? esp_resultado() : -1;
        g_circulo(156, y+17, 4, r > 0 ? C_VERDE : (r == 0 ? C_AMBAR : C_ROJO));
        g_texto(166, y+7, F27, 0, C_BLANCO, !prueba_tg_ok ? "Sin conexión con el ESP32" :
                (r > 0 ? "Mensaje enviado" : (r == 0 ? "Enviando..." : "No se pudo enviar")));
    } else {
        g_circulo(156, y+17, 4, esp_conectado() ? C_VERDE : C_GRIS);
        if (esp_conectado()) sprintf(s, "Conectado " S_PUNTO " %s", dat.cuidador);
        else strcpy(s, "Sin conexión (ESP32)");
        g_texto(166, y+7, F27, 0, C_BLANCO, s);
    }
    if (g_boton(386, y, 84, 32, F27, "Probar", C_GRIS, C_BLANCO)) {
        sprintf(s, "Prueba del pastillero de %s", perfil()->nombre);
        prueba_tg_ok = esp_telegram(s);
        prueba_tg = t_ms+6000;
    }

    if (g_boton(16, 232, 140, 34, F27, "Cambiar PIN", C_GRIS, C_BLANCO)) abre_pin(PIN_NUEVO, P_AJUSTES);
    if (g_boton(164, 232, 152, 34, F27, "Calibrar pantalla", C_GRIS, C_BLANCO)) ir(P_CALIBRAR);
    if (g_boton(324, 232, 146, 34, F27, "Ajustar ruleta", C_GRIS, C_BLANCO)) ir(P_RULETA);
}

static uint32_t rul_aviso = 0;
static int rul_repite = 0;

static void guarda_ruleta(void)
{
    dat.posicion = 0;
    toma.desincronizada = false;
    datos_guardar();
}

static bool boton_repite(int x, int y, int w, int h, const char *s, bool activo)
{
    g_rect(x, y, w, h, 6, activo && g_dentro(x, y, w, h) ? gui_mezcla(C_GRIS, 0x000000, 35) : C_GRIS);
    g_texto(x+w/2, y+h/2, F29, OPT_CENTER, activo ? C_BLANCO : C_LINEA, s);
    return activo && g_repite(x, y, w, h);
}

static void p_ruleta(void)
{
    bool ocupado = hw_motor_ocupado();
    int paso;

    if (cabecera("Ajustar ruleta", "Volver") && !ocupado) ir(P_AJUSTES);

    g_texto(16, 50, F27, 0, C_BLANCO, "1. Quita todas las pastillas de la ruleta.");
    g_texto(16, 72, F27, 0, C_BLANCO, "2. Con < y > deja el sector negro justo encima");
    g_texto(16, 92, F27, 0, C_BLANCO, "    de la salida (manteniendo pulsado va más rápido).");
    g_texto(16, 114, F27, 0, C_BLANCO, "3. Pulsa Guardar.");

    g_rect(10, 160, 460, 42, 8, C_PANEL);
    g_texto(24, 168, F28, 0, C_BLANCO,
            t_ms < rul_aviso ? "Posición guardada" : ocupado ? "Girando..." : "Coloca el sector negro sobre la salida");

    if (!g_dentro(16, 214, 264, 44)) rul_repite = 0;
    paso = (rul_repite < 10) ? 4 : 24;
    if (boton_repite(16, 214, 124, 44, "<", !ocupado)) {
        hw_ruleta_afinar(-paso);
        rul_repite++;
    }
    if (boton_repite(156, 214, 124, 44, ">", !ocupado)) {
        hw_ruleta_afinar(paso);
        rul_repite++;
    }
    if (g_boton(352, 214, 120, 44, F28, "Guardar", ocupado ? C_GRIS : C_VERDE, C_BLANCO) && !ocupado) {
        hw_ruleta_fijar_salida();
        guarda_ruleta();
        rul_aviso = t_ms+2500;
    }
}

static void fila_numero(int x, int y, const char *lab, int *v, int min, int max, int dx)
{
    char s[8];
    g_texto(x, y+8, F27, 0, C_TENUE, lab);
    if (g_mas_menos(x+dx, y, 40, 40, S_MENOS)) *v = (*v > min) ? *v-1 : max;
    sprintf(s, "%d", *v);
    if (max == 59 || max == 23) sprintf(s, "%02d", *v);
    g_texto(x+dx+80, y+2, F30, OPT_CENTERX, C_BLANCO, s);
    if (g_mas_menos(x+dx+120, y, 40, 40, "+")) *v = (*v < max) ? *v+1 : min;
}

static void p_hora(void)
{
    static const char *const MES[12] = {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio",
                                        "agosto", "septiembre", "octubre", "noviembre", "diciembre"};
    char s[64];

    if (cabecera("Fecha y hora", "Volver")) ir(P_AJUSTES);
    if (g_boton(380, 6, 92, 28, F27, "Guardar", C_VERDE, C_BLANCO)) {
        hora_edit.seg = 0;
        reloj_poner(&hora_edit);
        ir(P_AJUSTES);
    }
    fila_numero(16, 56, "Día", &hora_edit.dia, 1, dias_mes(hora_edit.anio, hora_edit.mes), 48);
    fila_numero(16, 104, "Mes", &hora_edit.mes, 1, 12, 48);
    fila_numero(16, 152, "Año", &hora_edit.anio, 2025, 2040, 48);
    fila_numero(262, 56, "Hora", &hora_edit.hora, 0, 23, 52);
    fila_numero(262, 104, "Min", &hora_edit.min, 0, 59, 52);
    if (hora_edit.dia > dias_mes(hora_edit.anio, hora_edit.mes)) hora_edit.dia = dias_mes(hora_edit.anio, hora_edit.mes);
    hora_edit.dsem = dia_semana(hora_edit.anio, hora_edit.mes, hora_edit.dia);
    sprintf(s, "%s, %d de %s de %d", DIA_NOMBRE[hora_edit.dsem], hora_edit.dia, MES[hora_edit.mes-1], hora_edit.anio);
    g_texto(240, 222, F28, OPT_CENTERX, C_TENUE, s);
}

static void p_historial(void)
{
    char s[48], h[8];
    int i;

    if (cabecera("Historial de tomas", "Volver")) ir(P_MENU);
    if (n_historial == 0) {
        g_texto(240, 130, F28, OPT_CENTERX, C_TENUE, "Todavía no hay tomas registradas");
        return;
    }
    for (i = 0; i < 8 && i < n_historial; i++) {
        Evento *e = &historial[n_historial-1-i];
        int y = 50+27*i;
        if (i%2 == 0) g_rect(8, y-2, 464, 26, 4, C_PANEL);
        sprintf(s, "%s %d/%d", DIA_CORTO[cas_dia(e->casilla)], e->dia, e->mes);
        g_texto(18, y, F27, 0, C_TENUE, s);
        g_circulo(130, y+10, 5, TOMA_COLOR[cas_toma(e->casilla)]);
        hora_texto(h, casilla(e->casilla)->hora);
        sprintf(s, "%s %s", TOMA_NOMBRE[cas_toma(e->casilla)], h);
        g_texto(142, y, F27, 0, C_BLANCO, s);
        hora_texto(h, e->real);
        sprintf(s, "%s %s", e->tipo == CAS_TARDE ? "tarde," : "tomada", h);
        g_texto(462, y, F27, OPT_RIGHTX, e->tipo == CAS_TARDE ? C_AMBAR : C_VERDE_CL, s);
    }
}

static void p_calibrar(void)
{
    int i;
    gui_empezar(C_FONDO);
    g_texto(240, 110, F29, OPT_CENTER, C_BLANCO, "Toca el punto que parpadea");
    g_texto(240, 140, F27, OPT_CENTER, C_TENUE, "(tres veces, con un lápiz o la uña)");
    EscribeRam32(CMD_CALIBRATE);
    EscribeRam32(0);
    gui_terminar();
    gui_empezar(C_FONDO);
    for (i = 0; i < 6; i++) dat.cal[i] = (int32_t)Lee_Reg(REG_TOUCH_TRANSFORM_A+4*i);
    dat.cal_ok = 1;
    datos_guardar();
    g_texto(240, 136, F29, OPT_CENTER, C_BLANCO, "Calibración guardada");
    gui_terminar();
    ir(P_AJUSTES);
}

void pantallas_init(void)
{
    pant = pant_sig = P_INICIO;
}

static void cambia(Pantalla p)
{
    pant = pant_sig = p;
    gui_ignorar_pulsacion();
}

static void ajusta_brillo(void)
{
    int b = 100;
    if (b != brillo) {
        brillo = b;
        hw_brillo(b);
    }
}

void pantallas_paso(void)
{
    switch (toma.estado) {
    case TS_AVISO:
    case TS_AVISO2:
        if (pant != P_AVISO) cambia(P_AVISO);
        break;
    case TS_NO_ATENDIDO:
        if (pant != P_NO_ATENDIDO) cambia(P_NO_ATENDIDO);
        break;
    case TS_TOMADA:
        if (pant != P_TOMADA) cambia(P_TOMADA);
        break;
    default:
        if (pant == P_AVISO || pant == P_NO_ATENDIDO || pant == P_TOMADA) cambia(P_INICIO);
        break;
    }
    if (pantallas_menu_abierto() && gui_ciclos_quieto > (pant == P_RELLENAR ? T_INACTIVO_RELL : T_INACTIVO)
        && !(pant == P_RULETA && hw_motor_ocupado())) {
        if (pant == P_RELLENAR) datos_guardar();
        cambia(P_INICIO);
    }
    ajusta_brillo();

    if (pant == P_CALIBRAR) {
        p_calibrar();
    } else {
        gui_empezar(C_FONDO);
        switch (pant) {
        case P_INICIO: p_inicio(); break;
        case P_AVISO: p_aviso(); break;
        case P_NO_ATENDIDO: p_no_atendido(); break;
        case P_TOMADA: p_tomada(); break;
        case P_PIN: p_pin(); break;
        case P_MENU: p_menu(); break;
        case P_HORARIO: p_horario(); break;
        case P_EDITAR: p_editar(); break;
        case P_ELEGIR_MED: p_elegir_med(); break;
        case P_RELLENAR: p_rellenar(); break;
        case P_STOCK: p_stock(); break;
        case P_TECLADO: p_teclado(); break;
        case P_PERFILES: p_perfiles(); break;
        case P_AJUSTES: p_ajustes(); break;
        case P_HORA: p_hora(); break;
        case P_HISTORIAL: p_historial(); break;
        case P_RULETA: p_ruleta(); break;
        default: break;
        }
        gui_terminar();
    }
    if (pant_sig != pant) cambia(pant_sig);
}