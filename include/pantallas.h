/*
 * pantallas.h
 * Pantallas del pastillero
 */

#ifndef PANTALLAS_H_
#define PANTALLAS_H_

#include <stdbool.h>

typedef enum {
    /* Paciente */
    P_INICIO, P_AVISO, P_NO_ATENDIDO, P_TOMADA,
    /* Cuidador (con PIN) */
    P_PIN, P_MENU, P_HORARIO, P_EDITAR, P_ELEGIR_MED, P_RELLENAR, P_STOCK,
    P_TECLADO, P_PERFILES, P_AJUSTES, P_HORA, P_HISTORIAL, P_RULETA, P_CALIBRAR
} Pantalla;

void pantallas_init(void);
void pantallas_paso(void);
bool pantallas_menu_abierto(void); // mientras, la ruleta no se mueve
Pantalla pantallas_actual(void);

#endif /* PANTALLAS_H_ */
