/*
 * tomas.h
 * Estados de una toma:
 * REPOSO -> GIRANDO cuando llega la hora, si el vaso está puesto y vacío.
 * GIRANDO -> AVISO al parar el motor.
 * AVISO -> AVISO2 a los 2 min -> NO_ATENDIDO 2 min después (Telegram al cuidador).
 * AVISO, AVISO2 o NO_ATENDIDO -> TOMADA al quitar el vaso -> REPOSO a los 5 s.
 */

#ifndef TOMAS_H_
#define TOMAS_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum { TS_REPOSO, TS_GIRANDO, TS_AVISO, TS_AVISO2, TS_NO_ATENDIDO, TS_TOMADA } TomaEstado;

typedef struct {
    TomaEstado estado;
    int casilla; // toma en curso
    uint32_t t0; // inicio del estado actual
    int hora_ev[3]; // minuto del 1er aviso, del 2º y del Telegram (-1 = aún no)
    bool telegram_ok;
    int pendiente; // ha llegado su hora y no se ha dado (0 = ninguna)
    bool falta_vaso; // pendiente, pero sin vaso
    bool bloqueada; // pendiente, pero con la dosis anterior en el vaso
    bool desincronizada; // tendría que pasar casillas llenas
    uint32_t demo_proxima; // próxima toma en modo demo
} Toma;

#define N_HISTORIAL 16
typedef struct {
    uint8_t casilla;
    uint8_t tipo; // CAS_TOMADA o CAS_TARDE
    uint16_t real; // minuto del día en que se quitó el vaso
    uint8_t dia, mes;
} Evento;

extern Toma toma;
extern uint32_t t_ms; // ms desde el arranque
extern Evento historial[N_HISTORIAL];
extern int n_historial;

void tomas_init(void);
void tomas_paso(bool menu_abierto);
int tomas_siguiente(int *minutos); // 0 = ninguna
int tomas_seg_siguiente_aviso(void); // segundos hasta el 2º aviso o el Telegram
int tomas_pct_siguiente_aviso(void);
void tomas_demo(bool on);

#endif /* TOMAS_H_ */
