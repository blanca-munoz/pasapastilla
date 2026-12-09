/*
 * main.c
 * El Timer0 despierta al micro cada 20 ms y en cada ciclo se llama a pastillero_paso().
 */

#include <stdint.h>
#include <stdbool.h>
#include "driverlib2.h"
#include "driverlib/fpu.h"
#include "FT800_TIVA.h"
#include "pastillero.h"

#define BP_PANTALLA 2 // BoosterPack de la pantalla

int RELOJ;
volatile bool tick = false;

void IntTimer0(void)
{
    TimerIntClear(TIMER0_BASE, TIMER_TIMA_TIMEOUT);
    tick = true;
}

int main(void)
{
    /* Al recargar desde CCS, los periféricos del programa anterior siguen activos */
    IntMasterDisable();
    FPUEnable();
    FPULazyStackingEnable();
    SysCtlPeripheralReset(SYSCTL_PERIPH_TIMER0);
    SysCtlPeripheralReset(SYSCTL_PERIPH_TIMER1);
    SysCtlPeripheralReset(SYSCTL_PERIPH_UART7);
    SysCtlPeripheralReset(SYSCTL_PERIPH_ADC0);

    RELOJ = SysCtlClockFreqSet((SYSCTL_XTAL_25MHZ | SYSCTL_OSC_MAIN | SYSCTL_USE_PLL | SYSCTL_CFG_VCO_480), 120000000);

    HAL_Init_SPI(BP_PANTALLA, RELOJ);
    HAL_SPI_PDlow(); // reinicia la pantalla
    SysCtlDelay(RELOJ/3/50); // 20 ms
    HAL_SPI_PDhigh();
    SysCtlDelay(RELOJ/3/50);
    Inicia_pantalla();
    SysCtlDelay(RELOJ/3);

    pastillero_init(RELOJ);

    /* Timer0 cada 20 ms */
    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER0);
    TimerClockSourceSet(TIMER0_BASE, TIMER_CLOCK_SYSTEM);
    TimerConfigure(TIMER0_BASE, TIMER_CFG_PERIODIC);
    TimerLoadSet(TIMER0_BASE, TIMER_A, RELOJ/1000*PERIODO_MS-1);
    TimerIntRegister(TIMER0_BASE, TIMER_A, IntTimer0);
    IntEnable(INT_TIMER0A);
    TimerIntEnable(TIMER0_BASE, TIMER_TIMA_TIMEOUT);
    SysCtlPeripheralSleepEnable(SYSCTL_PERIPH_TIMER0);
    IntMasterEnable();
    TimerEnable(TIMER0_BASE, TIMER_A);

    while (1) {
        while (!tick) SysCtlSleep();
        tick = false;
        pastillero_paso();
    }
}
