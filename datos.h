/*
 * datos.h
 * Perfiles, medicamentos, casillas y ajustes, guardados en la EEPROM.
 * Ruleta de 22 sectores: el 0 es el ciego y del 1 al 21 son las casillas
 * (1 = lunes desayuno, 2 = lunes comida... 21 = domingo cena).
 */

#ifndef DATOS_H_
#define DATOS_H_

#include <stdint.h>
#include <stdbool.h>

#define N_CASILLAS 21
#define N_SECTORES 22
#define TOMAS_DIA 3
#define MAX_MEDS 8 // por perfil
#define MAX_ITEMS 4 // medicamentos distintos por casilla
#define MAX_CANT 9 // pastillas de un medicamento por casilla
#define MAX_PERFILES 3
#define LEN_NOMBRE 16
#define LEN_MED 20
#define LEN_MENSAJE 32

#define MIN_SEMANA (7*24*60)

/* Estado de una casilla */
enum { CAS_VACIA = 0, CAS_LLENA, CAS_DADA, CAS_TOMADA, CAS_TARDE };

typedef struct {
    uint8_t med; // índice en Perfil.med
    uint8_t cant;
} Item;

typedef struct {
    uint16_t hora; // minutos desde las 00:00
    uint8_t n;
    uint8_t estado;
    Item item[MAX_ITEMS];
} Casilla;

typedef struct {
    char nombre[LEN_MED];
    int16_t stock; // pastillas que quedan en la caja
    uint8_t avisado; // ya se avisó de que falta
    uint8_t libre;
} Medicamento;

typedef struct {
    char nombre[LEN_NOMBRE];
    uint8_t usado;
    uint8_t color; // color del avatar
    uint8_t n_meds;
    uint8_t libre;
    uint32_t pausa_desde; // AAAAMMDD en que se dejó de usar
    Medicamento med[MAX_MEDS];
    Casilla cas[N_CASILLAS];
} Perfil;

typedef struct {
    uint32_t marca;
    Perfil perfil[MAX_PERFILES];
    char cuidador[LEN_NOMBRE]; // quien recibe los Telegram
    char mensaje[LEN_MENSAJE]; // texto del aviso grabado
    char pin[4];
    uint8_t activo; // perfil en uso
    uint8_t volumen; // 0..100
    uint8_t aviso_grabado; // 0 = pitido, 1 = mensaje grabado
    uint8_t demo;
    uint8_t posicion; // sector sobre la salida (0 = ciego)
    uint8_t cal_ok; // hay calibración guardada
    uint8_t libre[2];
    int16_t libre2[2]; // sin uso (mantiene el tamaño de los datos guardados)
    int32_t cal[6]; // REG_TOUCH_TRANSFORM_A..F
    uint32_t suma; // suma de comprobación
} Datos;

extern Datos dat;

extern const char *const DIA_NOMBRE[7];
extern const char *const DIA_CORTO[7];
extern const char *const DIA_LETRA[7];
extern const char *const TOMA_NOMBRE[TOMAS_DIA];
extern const char *const MES_CORTO[12];
extern const uint32_t TOMA_COLOR[TOMAS_DIA];
extern const uint32_t AVATAR_COLOR[4];
extern const uint16_t TOMA_HORA_MIN[TOMAS_DIA];
extern const uint16_t TOMA_HORA_MAX[TOMAS_DIA];

void datos_init(void);
void datos_guardar(void);
void datos_por_defecto(void);

Perfil *perfil(void); // perfil activo
Casilla *casilla(int k); // k = 1..21
int cas_dia(int k); // 0 = lunes
int cas_toma(int k); // 0 = desayuno
int cas_minuto_semana(int k);
void cas_titulo(char *s, int k, bool corto); // "Martes · Comida"
int med_semana(int m); // pastillas por semana
int med_dias(int m); // días que dura la caja (-1 = no se usa)
bool med_falta(int m); // no llega para una semana
int med_nuevo(const char *nombre); // índice o -1
void med_borrar(int m);
int perfil_nuevo(const char *nombre);
void perfil_borrar(int i);
void hora_texto(char *s, int minutos); // "14:00"

#endif /* DATOS_H_ */
