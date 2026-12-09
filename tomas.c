/*
 * tomas.c
 * Cuándo se da cada dosis, avisos y Telegram.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "datos.h"
#include "reloj.h"
#include "hw.h"
#include "esp.h"
#include "tomas.h"

#define T_AVISO2 120000UL
#define T_TELEGRAM 240000UL
#define T_AVISO2_DEMO 10000UL
#define T_TELEGRAM_DEMO 20000UL
#define DEMO_INTERVALO 30000UL // modo demostración: una toma cada 30 s
#define DEMO_PRIMERA 10000UL
#define T_TOMADA 5000UL // pantalla de dosis tomada

Toma toma;
uint32_t t_ms = 0;
Evento historial[N_HISTORIAL];
int n_historial = 0;

static bool vaso_vacio = true; // el vaso se ha quitado desde la última dosis
static int ultimo_minuto = -1;

static uint32_t t_aviso2(void) { return dat.demo ? T_AVISO2_DEMO : T_AVISO2; }
static uint32_t t_telegram(void) { return dat.demo ? T_TELEGRAM_DEMO : T_TELEGRAM; }

void tomas_init(void)
{
    toma.estado = TS_REPOSO;
    toma.pendiente = 0;
    toma.demo_proxima = 0;
}

void tomas_demo(bool on)
{
    dat.demo = on;
    toma.demo_proxima = t_ms+DEMO_PRIMERA;
}

static int siguiente_sector(int s)
{
    return (s+1)%N_SECTORES;
}

/* Primera casilla llena después de la posición actual (modo demo) */
static int siguiente_llena(void)
{
    int s = dat.posicion, i;
    for (i = 0; i < N_SECTORES; i++) {
        s = siguiente_sector(s);
        if (s != 0 && casilla(s)->estado == CAS_LLENA) return s;
    }
    return 0;
}

int tomas_siguiente(int *minutos)
{
    int k, mejor = 0, dmin = MIN_SEMANA, ms_ahora = minuto_semana(&ahora);
    if (dat.demo) {
        mejor = siguiente_llena();
        if (minutos) *minutos = toma.demo_proxima > t_ms ? (int)((toma.demo_proxima-t_ms+59999)/60000) : 0;
        return mejor;
    }
    if (toma.pendiente) {
        if (minutos) *minutos = 0;
        return toma.pendiente;
    }
    for (k = 1; k <= N_CASILLAS; k++) {
        int d;
        if (casilla(k)->n == 0) continue;
        d = (cas_minuto_semana(k)-ms_ahora+MIN_SEMANA)%MIN_SEMANA;
        if (d > 0 && d < dmin) {
            dmin = d;
            mejor = k;
        }
    }
    if (minutos) *minutos = dmin;
    return mejor;
}

int tomas_seg_siguiente_aviso(void)
{
    uint32_t t = t_ms-toma.t0, lim = (toma.estado == TS_AVISO) ? t_aviso2() : t_telegram();
    return t >= lim ? 0 : (int)((lim-t+999)/1000);
}

int tomas_pct_siguiente_aviso(void)
{
    uint32_t t = t_ms-toma.t0;
    if (toma.estado == TS_AVISO) return (int)(t*100/t_aviso2());
    return (int)((t-t_aviso2())*100/(t_telegram()-t_aviso2()));
}

static void registrar(int k, int tipo)
{
    Evento *e;
    if (n_historial == N_HISTORIAL) {
        int i;
        for (i = 1; i < N_HISTORIAL; i++) historial[i-1] = historial[i];
        n_historial--;
    }
    e = &historial[n_historial++];
    e->casilla = k;
    e->tipo = tipo;
    e->real = ahora.hora*60+ahora.min;
    e->dia = ahora.dia;
    e->mes = ahora.mes;
}

static void avisa(const char *fmt, int k)
{
    char txt[96], hora[6], titulo[40];
    hora_texto(hora, casilla(k)->hora);
    cas_titulo(titulo, k, false);
    snprintf(txt, sizeof(txt), fmt, perfil()->nombre, hora, titulo);
    toma.telegram_ok = esp_telegram(txt);
}

static void mira_hora(void)
{
    int k, m;
    if (dat.demo) {
        if (toma.demo_proxima == 0) toma.demo_proxima = t_ms+DEMO_PRIMERA;
        if (!toma.pendiente && toma.estado == TS_REPOSO && t_ms >= toma.demo_proxima) {
            toma.pendiente = siguiente_llena();
            toma.demo_proxima = t_ms+DEMO_INTERVALO;
        }
        return;
    }
    m = minuto_semana(&ahora);
    if (m == ultimo_minuto) return;
    ultimo_minuto = m;
    for (k = 1; k <= N_CASILLAS; k++)
        if (cas_minuto_semana(k) == m) toma.pendiente = k;
}

/* Empieza a girar hacia la casilla pendiente, si se puede */
static void intenta_dar(void)
{
    int k = toma.pendiente, s;
    if (!hw_vaso_presente()) {
        toma.falta_vaso = true;
        return;
    }
    if (!vaso_vacio) {
        toma.bloqueada = true;
        return;
    }
    if (k == dat.posicion) {
        toma.pendiente = 0;
        return;
    }
    /* las casillas que pasen por la salida antes de llegar tienen que estar vacías */
    for (s = siguiente_sector(dat.posicion); s != k; s = siguiente_sector(s)) {
        if (s != 0 && casilla(s)->estado == CAS_LLENA) {
            toma.desincronizada = true;
            toma.pendiente = 0;
            esp_telegram("La ruleta está desincronizada: hay que revisarla y rellenarla.");
            return;
        }
    }
    toma.desincronizada = false;
    toma.casilla = k;
    hw_motor_mover((k-dat.posicion+N_SECTORES)%N_SECTORES);
    toma.estado = TS_GIRANDO;
}

void tomas_paso(bool menu_abierto)
{
    Casilla *c;
    uint32_t t;

    mira_hora();
    toma.falta_vaso = false;
    toma.bloqueada = false;

    switch (toma.estado) {
    case TS_REPOSO:
        if (toma.pendiente && !menu_abierto) intenta_dar();
        break;

    case TS_GIRANDO:
        if (hw_motor_ocupado()) break;
        dat.posicion = toma.casilla;
        toma.pendiente = 0;
        c = casilla(toma.casilla);
        if (c->estado == CAS_LLENA && c->n > 0) {
            c->estado = CAS_DADA;
            vaso_vacio = false;
            toma.estado = TS_AVISO;
            toma.t0 = t_ms;
            toma.hora_ev[0] = ahora.hora*60+ahora.min;
            toma.hora_ev[1] = toma.hora_ev[2] = -1;
            toma.telegram_ok = false;
            hw_sonido_aviso(dat.aviso_grabado);
        } else {
            if (c->n > 0) avisa("%s: la casilla de las %s (%s) estaba vacía.", toma.casilla);
            toma.estado = TS_REPOSO;
        }
        datos_guardar();
        break;

    case TS_AVISO:
    case TS_AVISO2:
    case TS_NO_ATENDIDO:
        c = casilla(toma.casilla);
        if (!hw_vaso_presente()) { // ha cogido el vaso
            c->estado = (toma.estado == TS_NO_ATENDIDO) ? CAS_TARDE : CAS_TOMADA;
            registrar(toma.casilla, c->estado);
            vaso_vacio = true;
            hw_sonido_parar();
            toma.estado = TS_TOMADA;
            toma.t0 = t_ms;
            datos_guardar();
            break;
        }
        if (toma.pendiente) toma.bloqueada = true;
        t = t_ms-toma.t0;
        if (toma.estado == TS_AVISO && t >= t_aviso2()) {
            toma.estado = TS_AVISO2;
            toma.hora_ev[1] = ahora.hora*60+ahora.min;
            hw_sonido_aviso(dat.aviso_grabado);
        } else if (toma.estado == TS_AVISO2 && t >= t_telegram()) {
            toma.estado = TS_NO_ATENDIDO;
            toma.hora_ev[2] = ahora.hora*60+ahora.min;
            avisa("%s no ha cogido la toma de las %s (%s).", toma.casilla);
        }
        break;

    case TS_TOMADA:
        if (t_ms-toma.t0 >= T_TOMADA) toma.estado = TS_REPOSO;
        break;
    }
}
