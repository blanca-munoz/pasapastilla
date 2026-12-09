/*
 * reloj.c
 * Fecha y hora con el RTC del módulo Hibernate. Con pila en VBAT, la hora se conserva al apagar.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include "driverlib2.h"
#include "driverlib/hibernate.h"
#include "reloj.h"
#include "tomas.h"

Fecha ahora;
bool reloj_por_red = false;

int dia_semana(int anio, int mes, int dia)
{
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int d;
    if (mes < 3) anio--;
    d = (anio+anio/4-anio/100+anio/400+t[mes-1]+dia)%7; // 0 = domingo
    return (d+6)%7; // 0 = lunes
}

int dias_mes(int anio, int mes)
{
    static const int n[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (mes == 2 && ((anio%4 == 0 && anio%100 != 0) || anio%400 == 0)) return 29;
    return n[mes-1];
}

int minuto_semana(const Fecha *f)
{
    return f->dsem*24*60+f->hora*60+f->min;
}

void reloj_poner(const Fecha *f)
{
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = f->anio-1900;
    t.tm_mon = f->mes-1;
    t.tm_mday = f->dia;
    t.tm_hour = f->hora;
    t.tm_min = f->min;
    t.tm_sec = f->seg;
    t.tm_wday = (dia_semana(f->anio, f->mes, f->dia)+1)%7;
    HibernateCalendarSet(&t);
    reloj_por_red = false;
    reloj_leer();
}

void reloj_leer(void)
{
    struct tm t;
    if (HibernateCalendarGet(&t) != 0) return;
    ahora.anio = t.tm_year+1900;
    ahora.mes = t.tm_mon+1;
    ahora.dia = t.tm_mday;
    ahora.hora = t.tm_hour;
    ahora.min = t.tm_min;
    ahora.seg = t.tm_sec;
    ahora.dsem = dia_semana(ahora.anio, ahora.mes, ahora.dia);
}

/* Fecha de compilación, para el primer arranque */
static void fecha_compilacion(Fecha *f)
{
    static const char meses[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *d = __DATE__, *h = __TIME__;
    int i;
    f->mes = 1;
    for (i = 0; i < 12; i++)
        if (strncmp(d, meses+3*i, 3) == 0) f->mes = i+1;
    f->dia = (d[4] == ' ' ? 0 : d[4] - '0')*10+(d[5] - '0');
    f->anio = (d[7] - '0')*1000+(d[8] - '0')*100+(d[9] - '0')*10+(d[10] - '0');
    f->hora = (h[0] - '0')*10+(h[1] - '0');
    f->min = (h[3] - '0')*10+(h[4] - '0');
    f->seg = (h[6] - '0')*10+(h[7] - '0');
}

void reloj_init(uint32_t sysclk)
{
    bool activo;
    SysCtlPeripheralEnable(SYSCTL_PERIPH_HIBERNATE);
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_HIBERNATE)) {}
    activo = HibernateIsActive(); // ya contaba: reinicio con pila en VBAT
    HibernateEnableExpClk(sysclk);
    if (!activo) HibernateClockConfig(HIBERNATE_OSC_LOWDRIVE);
    HibernateRTCEnable();
    HibernateCounterMode(HIBERNATE_COUNTER_24HR);
    reloj_leer();
    if (!activo || ahora.anio < 2025) {
        Fecha f;
        fecha_compilacion(&f);
        reloj_poner(&f);
    }
}

/* Los cambios de hora son el último domingo de marzo y de octubre, a las 01:00 UTC */
static int32_t ultimo_domingo(int anio, int mes)
{
    int d = dias_mes(anio, mes);
    while (dia_semana(anio, mes, d) != 6) d--;
    return d;
}

static bool bisiesto(int a)
{
    return (a%4 == 0 && a%100 != 0) || a%400 == 0;
}

/* Segundos desde el 1/1/1970 (sin zona horaria) */
static uint32_t a_seg(const Fecha *f)
{
    uint32_t dias = 0;
    int a, m;
    for (a = 1970; a < f->anio; a++) dias += bisiesto(a) ? 366 : 365;
    for (m = 1; m < f->mes; m++) dias += dias_mes(f->anio, m);
    dias += f->dia-1;
    return dias*86400UL+f->hora*3600UL+f->min*60UL+f->seg;
}

static uint32_t a_unix(int anio, int mes, int dia, int hora)
{
    Fecha f;
    f.anio = anio; f.mes = mes; f.dia = dia; f.hora = hora; f.min = 0; f.seg = 0;
    return a_seg(&f);
}

static void de_seg(uint32_t u, Fecha *f)
{
    uint32_t dias = u/86400UL, s = u%86400UL;
    f->anio = 1970;
    while (dias >= (uint32_t)(bisiesto(f->anio) ? 366 : 365)) {
        dias -= bisiesto(f->anio) ? 366 : 365;
        f->anio++;
    }
    f->mes = 1;
    while (dias >= (uint32_t)dias_mes(f->anio, f->mes)) {
        dias -= dias_mes(f->anio, f->mes);
        f->mes++;
    }
    f->dia = dias+1;
    f->hora = s/3600;
    f->min = (s/60)%60;
    f->seg = s%60;
    f->dsem = dia_semana(f->anio, f->mes, f->dia);
}

void reloj_poner_utc(uint32_t u)
{
    Fecha f;
    int anio;
    /* año aproximado para saber si es horario de verano */
    anio = 1970+(int)(u/31556952UL);
    if (u >= a_unix(anio, 3, ultimo_domingo(anio, 3), 1) && u < a_unix(anio, 10, ultimo_domingo(anio, 10), 1))
        u += 2*3600; // CEST
    else
        u += 3600; // CET
    de_seg(u, &f);
    reloj_poner(&f);
    reloj_por_red = true;
}
