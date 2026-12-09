/*
 * datos.c
 * Datos del pastillero, guardados en la EEPROM.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "driverlib2.h"
#include "driverlib/eeprom.h"
#include "datos.h"
#include "gui.h"

#define MARCA 0x50415333UL // "PAS3": cambiarla si cambia la estructura Datos
#define DIR_EEPROM 0x0000
#define DATOS_EJEMPLO 1 // 1: arranca con medicamentos de ejemplo

Datos dat;

const char *const DIA_NOMBRE[7] = {"Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo"};
const char *const DIA_CORTO[7] = {"Lun", "Mar", "Mié", "Jue", "Vie", "Sáb", "Dom"};
const char *const DIA_LETRA[7] = {"L", "M", "X", "J", "V", "S", "D"};
const char *const TOMA_NOMBRE[TOMAS_DIA] = {"Desayuno", "Comida", "Cena"};
const char *const MES_CORTO[12] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
const uint32_t TOMA_COLOR[TOMAS_DIA] = {C_DESAYUNO, C_COMIDA, C_CENA};
const uint32_t AVATAR_COLOR[4] = {0xC98B6BUL, 0x6C8EADUL, 0x5FA37AUL, 0x9C7BC9UL};
/* franjas de cada toma, para que no se crucen */
const uint16_t TOMA_HORA_MIN[TOMAS_DIA] = {0, 12*60, 18*60};
const uint16_t TOMA_HORA_MAX[TOMAS_DIA] = {11*60+59, 17*60+59, 23*60+59};
static const uint16_t TOMA_HORA_DEF[TOMAS_DIA] = {9*60, 14*60, 21*60};

static uint32_t suma(void)
{
    const uint32_t *p = (const uint32_t *)&dat;
    uint32_t s = 0x1234567UL;
    unsigned i;
    for (i = 0; i < (sizeof(Datos)-4)/4; i++) s = (s << 1 | s >> 31) ^ p[i];
    return s;
}

void datos_guardar(void)
{
    dat.marca = MARCA;
    dat.suma = suma();
    EEPROMProgram((uint32_t *)&dat, DIR_EEPROM, sizeof(Datos));
}

void datos_init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_EEPROM0);
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_EEPROM0)) {}
    if (EEPROMInit() == EEPROM_INIT_OK) {
        EEPROMRead((uint32_t *)&dat, DIR_EEPROM, sizeof(Datos));
        if (dat.marca == MARCA && dat.suma == suma() && dat.activo < MAX_PERFILES) return;
    }
    datos_por_defecto();
    datos_guardar();
}

static void perfil_vacio(Perfil *p, const char *nombre, int color)
{
    int k;
    memset(p, 0, sizeof(Perfil));
    strncpy(p->nombre, nombre, LEN_NOMBRE-1);
    p->usado = 1;
    p->color = color;
    for (k = 1; k <= N_CASILLAS; k++) p->cas[k-1].hora = TOMA_HORA_DEF[cas_toma(k)];
}

static void pon_item(Perfil *p, int toma, int med, int cant)
{
    int d;
    for (d = 0; d < 7; d++) {
        Casilla *c = &p->cas[d*TOMAS_DIA+toma];
        c->item[c->n].med = med;
        c->item[c->n].cant = cant;
        c->n++;
    }
}

void datos_por_defecto(void)
{
    memset(&dat, 0, sizeof(dat));
    strcpy(dat.cuidador, "Blanca");
    strcpy(dat.mensaje, "Te toca la pastilla, mamá");
    memcpy(dat.pin, "1234", 4);
    dat.volumen = 60;
    dat.activo = 0;
    perfil_vacio(&dat.perfil[0], "Elena", 0);
#if DATOS_EJEMPLO
    {
        Perfil *p = &dat.perfil[0];
        static const char *const nom[4] = {"Sintrom 4 mg", "Omeprazol 20 mg", "Adiro 100 mg", "Atorvastatina 20"};
        static const int16_t stock[4] = {4, 18, 25, 30};
        int i;
        for (i = 0; i < 4; i++) {
            strcpy(p->med[i].nombre, nom[i]);
            p->med[i].stock = stock[i];
        }
        p->n_meds = 4;
        pon_item(p, 0, 1, 1); // desayuno: Omeprazol y Adiro
        pon_item(p, 0, 2, 1);
        pon_item(p, 1, 0, 1); // comida: Sintrom
        pon_item(p, 2, 3, 1); // cena: Atorvastatina
        perfil_vacio(&dat.perfil[1], "Antonio", 1);
        dat.perfil[1].pausa_desde = 20260903UL;
    }
#endif
}

Perfil *perfil(void)
{
    return &dat.perfil[dat.activo];
}

Casilla *casilla(int k)
{
    return &perfil()->cas[k-1];
}

int cas_dia(int k)
{
    return (k-1)/TOMAS_DIA;
}

int cas_toma(int k)
{
    return (k-1)%TOMAS_DIA;
}

int cas_minuto_semana(int k)
{
    return cas_dia(k)*24*60+casilla(k)->hora;
}

void cas_titulo(char *s, int k, bool corto)
{
    sprintf(s, "%s " S_PUNTO " %s", corto ? DIA_CORTO[cas_dia(k)] : DIA_NOMBRE[cas_dia(k)], TOMA_NOMBRE[cas_toma(k)]);
}

void hora_texto(char *s, int minutos)
{
    sprintf(s, "%02d:%02d", minutos/60, minutos%60);
}

int med_semana(int m)
{
    int k, i, n = 0;
    for (k = 1; k <= N_CASILLAS; k++) {
        Casilla *c = casilla(k);
        for (i = 0; i < c->n; i++)
            if (c->item[i].med == m) n += c->item[i].cant;
    }
    return n;
}

int med_dias(int m)
{
    int s = med_semana(m);
    if (s == 0) return -1;
    if (perfil()->med[m].stock <= 0) return 0;
    return perfil()->med[m].stock*7/s;
}

bool med_falta(int m)
{
    int s = med_semana(m);
    return s > 0 && perfil()->med[m].stock < s;
}

int med_nuevo(const char *nombre)
{
    Perfil *p = perfil();
    int m = p->n_meds;
    if (m >= MAX_MEDS) return -1;
    memset(&p->med[m], 0, sizeof(Medicamento));
    strncpy(p->med[m].nombre, nombre, LEN_MED-1);
    p->n_meds++;
    return m;
}

/* Quita el medicamento de la lista y de todas las casillas */
void med_borrar(int m)
{
    Perfil *p = perfil();
    int k, i, j;
    for (k = 0; k < N_CASILLAS; k++) {
        Casilla *c = &p->cas[k];
        for (i = 0, j = 0; i < c->n; i++) {
            if (c->item[i].med == m) continue;
            c->item[j] = c->item[i];
            if (c->item[j].med > m) c->item[j].med--;
            j++;
        }
        c->n = j;
    }
    for (i = m; i < p->n_meds-1; i++) p->med[i] = p->med[i+1];
    if (p->n_meds > 0) p->n_meds--;
}

int perfil_nuevo(const char *nombre)
{
    int i;
    for (i = 0; i < MAX_PERFILES; i++) {
        if (!dat.perfil[i].usado) {
            perfil_vacio(&dat.perfil[i], nombre, i%4);
            return i;
        }
    }
    return -1;
}

void perfil_borrar(int i)
{
    if (i == dat.activo) return;
    memset(&dat.perfil[i], 0, sizeof(Perfil));
}
