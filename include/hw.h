/*
 * hw.h
 * Motor 28BYJ-48 con ULN2003: PF1, PF2, PF3 y PG0 a IN1, IN2, IN3 e IN4.
 * Sensor Hall 49E del vaso, alimentado a 3,3 V: PE4 (AIN9).
 * ESP32 por la UART7: PC5 (TX) a GPIO16 y PC4 (RX) a GPIO17.
 * LED D1: vaso en su sitio. LED D2: motor girando.
 */

#ifndef HW_H_
#define HW_H_

#include <stdint.h>
#include <stdbool.h>

void hw_init(uint32_t reloj);
void hw_paso(void);

bool hw_vaso_presente(void);

int hw_hall_valor(void); // lectura del ADC (0..4095)
int hw_hall_reposo(void); // valor sin imán

void hw_motor_config(int sector); // sector sobre la salida al arrancar
void hw_motor_mover(int sectores); // sentido antihorario visto de frente
bool hw_motor_ocupado(void);

void hw_ruleta_afinar(int pasos); // + adelante, - atrás
void hw_ruleta_fijar_salida(void); // la posición actual pasa a ser el sector 0

void hw_audio_cargar(void); // después de las fuentes
bool hw_audio_hay(void);
void hw_sonido_aviso(bool grabado); // melodía, o timbre y mensaje grabado
void hw_sonido_parar(void);
void hw_sonido_prueba(void);
void hw_click(void);
void hw_volumen(int pct);
void hw_brillo(int pct);

bool hw_uart_linea(char *linea, int max); // true si ha llegado una línea entera
void hw_uart_envia(const char *s);

#endif /* HW_H_ */
