/*
 * pastillero.c
 * Arranque y ciclo de 20 ms: llama a cada módulo.
 */

#include <stdint.h>
#include <stdbool.h>
#include "driverlib2.h"
#include "FT800_TIVA.h"
#include "ft800_extra.h"
#include "fuentes.h"
#include "gui.h"
#include "datos.h"
#include "reloj.h"
#include "tomas.h"
#include "hw.h"
#include "esp.h"
#include "pantallas.h"
#include "imagen.h"
#include "pastillero.h"

#ifdef CAL_DEFAULTS
static const int32_t CAL_DEFECTO[6] = {CAL_DEFAULTS};
#endif

static void pantalla_arranque(const char *texto)
{
    gui_empezar(C_FONDO);
    g_texto(240, 120, F31, OPT_CENTER, C_BLANCO, "Pastillero");
    g_texto(240, 170, F28, OPT_CENTER, C_TENUE, texto);
    gui_terminar();
}

void pastillero_init(uint32_t reloj)
{
    int i;

    hw_init(reloj);
    pantalla_arranque("Cargando...");
    datos_init();
    hw_motor_config(dat.posicion);
    reloj_init(reloj);
    fuentes_cargar();
    hw_audio_cargar();
    imagen_cargar();

    /* calibración del táctil: la de la EEPROM o, si no hay, la de la librería */
    if (dat.cal_ok) {
        for (i = 0; i < 6; i++) Esc_Reg(REG_TOUCH_TRANSFORM_A+4*i, dat.cal[i]);
    }
#ifdef CAL_DEFAULTS
    else {
        for (i = 0; i < 6; i++) Esc_Reg(REG_TOUCH_TRANSFORM_A+4*i, CAL_DEFECTO[i]);
    }
#endif

    hw_volumen(dat.volumen);
    tomas_init();
    pantallas_init();
}

void pastillero_paso(void)
{
    t_ms += PERIODO_MS;
    Lee_pantalla();
    gui_leer_tactil();
    hw_paso();
    esp_paso();
    reloj_leer();
    tomas_paso(pantallas_menu_abierto());
    pantallas_paso();
}
