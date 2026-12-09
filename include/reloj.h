/*
 * reloj.h
 * Fecha y hora con el RTC del módulo Hibernate.
 */

#ifndef RELOJ_H_
#define RELOJ_H_

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int anio, mes, dia; // mes 1..12
    int hora, min, seg;
    int dsem; // 0 = lunes
} Fecha;

extern Fecha ahora;
extern bool reloj_por_red; // la hora vino del ESP32 (NTP)

void reloj_init(uint32_t sysclk);
void reloj_leer(void);
void reloj_poner(const Fecha *f);
void reloj_poner_utc(uint32_t unix_utc); // UTC a hora peninsular
int dia_semana(int anio, int mes, int dia);
int dias_mes(int anio, int mes);
int minuto_semana(const Fecha *f); // 0 = lunes 00:00

#endif /* RELOJ_H_ */
