/*
 * hw.c
 * Motor paso a paso, sensor Hall del vaso, sonido y UART del ESP32.
 */

#include <stdint.h>
#include <stdbool.h>
#include "driverlib2.h"
#include "driverlib/pin_map.h"
#include "driverlib/uart.h"
#include "driverlib/adc.h"
#include "FT800_TIVA.h"
#include "ft800_extra.h"
#include "fuentes.h"
#include "audio.h"
#include "hw.h"

#define SENTIDO 1 // -1 si gira en sentido horario visto de frente
#define FREC_PASOS 200 // más despacio, más fuerza
#define PASOS_VUELTA 2048 // pasos completos por vuelta de la ruleta
#define BAUDIOS_ESP 115200

/* 49E a 3,3 V: sin imán da la mitad del ADC. Se ajustan mirando adc_vaso en CCS */
#define HALL_REPOSO 2048
#define HALL_UMBRAL_ON 300
#define HALL_UMBRAL_OFF 180
#define HALL_SS 3 // secuenciador del ADC0

/* Efectos del sintetizador del FT800 */
#define SON_CAMPANA 0x49
#define SON_CLICK 0x50

static volatile uint16_t adc_vaso = 0;

/* Con histéresis. Vale cualquier polo del imán */
static bool hall_evalua(int valor, bool presente)
{
    int d = valor-HALL_REPOSO;
    if (d < 0) d = -d;
    return presente ? (d > HALL_UMBRAL_OFF) : (d > HALL_UMBRAL_ON);
}

/* ADCSequenceDataGet vacía toda la FIFO del secuenciador, que guarda hasta 8 datos */
static uint32_t adc_toma(void)
{
    uint32_t v[8];
    int32_t n;
    ADCIntClear(ADC0_BASE, HALL_SS);
    n = ADCSequenceDataGet(ADC0_BASE, HALL_SS, v);
    return (n > 0) ? v[n-1] : 0;
}

static uint32_t adc_bloq(void) // solo en el arranque
{
    ADCProcessorTrigger(ADC0_BASE, HALL_SS);
    while (!ADCIntStatus(ADC0_BASE, HALL_SS, false));
    return adc_toma();
}

int hw_hall_valor(void)
{
    return adc_vaso;
}

int hw_hall_reposo(void)
{
    return HALL_REPOSO;
}

/* bit0 = IN1 (PF1), bit1 = IN2 (PF2), bit2 = IN3 (PF3), bit3 = IN4 (PG0) */
static const uint8_t FASES[4] = {0x3, 0x6, 0xC, 0x9};

static volatile int32_t pasos = 0; // posición: 0..PASOS_VUELTA-1
static volatile int32_t restantes = 0; // + adelante, - atrás
static volatile uint8_t fase = 0;
static volatile bool encendido = false;
static int sector = 0;

static void bobinas(uint8_t b)
{
    GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3,
        ((b & 1) ? GPIO_PIN_1 : 0) | ((b & 2) ? GPIO_PIN_2 : 0) | ((b & 4) ? GPIO_PIN_3 : 0));
    GPIOPinWrite(GPIO_PORTG_BASE, GPIO_PIN_0, (b & 8) ? GPIO_PIN_0 : 0);
}

static int32_t normaliza(int32_t p)
{
    while (p >= PASOS_VUELTA) p -= PASOS_VUELTA;
    while (p < 0) p += PASOS_VUELTA;
    return p;
}

void IntMotor(void)
{
    int dir;
    TimerIntClear(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    if (restantes == 0) {
        if (encendido) {
            bobinas(0);
            encendido = false;
        }
        return;
    }
    dir = restantes > 0 ? 1 : -1;
    fase = (fase+dir*SENTIDO) & 3;
    bobinas(FASES[fase]);
    encendido = true;
    pasos = normaliza(pasos+dir);
    restantes -= dir;
}

static int32_t pasos_sector(int s)
{
    return ((int32_t)s*PASOS_VUELTA+11)/22; // redondeado: no se acumula error
}

void hw_motor_config(int sec)
{
    TimerIntDisable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    sector = sec%22;
    pasos = pasos_sector(sector);
    restantes = 0;
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
}

void hw_motor_mover(int n)
{
    TimerIntDisable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    sector = (sector+n)%22;
    restantes = normaliza(pasos_sector(sector)-pasos);
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
}

bool hw_motor_ocupado(void)
{
    return restantes != 0;
}

void hw_ruleta_afinar(int p)
{
    TimerIntDisable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    restantes += p;
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
}

void hw_ruleta_fijar_salida(void)
{
    TimerIntDisable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    pasos = 0;
    sector = 0;
    restantes = 0;
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
}

static bool vaso = true;
static int vaso_cuenta = 0;
static bool vaso_hall = false;
static bool vaso_pendiente = false;

/* Sin esperas: recoge la conversión anterior y lanza la siguiente */
static bool vaso_lee(void)
{
    if (ADCIntStatus(ADC0_BASE, HALL_SS, false)) {
        adc_vaso = (uint16_t)adc_toma();
        vaso_hall = hall_evalua(adc_vaso, vaso_hall);
        vaso_pendiente = false;
    }
    if (!vaso_pendiente) {
        ADCProcessorTrigger(ADC0_BASE, HALL_SS);
        vaso_pendiente = true;
    }
    return vaso_hall;
}

bool hw_vaso_presente(void)
{
    return vaso;
}

/* Melodía: nota MIDI y duración en ciclos de 20 ms (0 = fin) */
static const uint8_t MELODIA[][2] = {
    {76, 18}, {72, 30}, {76, 18}, {72, 50}, {76, 18}, {72, 30}, {76, 18}, {72, 50}, {0, 0}
};
static const uint8_t TIMBRE[][2] = {{76, 18}, {72, 40}, {0, 0}}; // antes del mensaje grabado
static const uint8_t (*mel)[2] = MELODIA;
static int mel_i = -1, mel_ciclos = 0;
static int voz_veces = 0, voz_ciclos = 0;
static int volumen = 60;
#define AUDIO_LINEAL 0 // PCM de 8 bits con signo
#define AUDIO_ULAW 1 // u-law
static uint32_t audio_dir = 0, audio_len = 0, audio_frec = 8000, audio_fmt = AUDIO_ULAW;

static void sonido(int nota, int efecto)
{
    Esc_Reg(REG_VOL_SOUND, volumen*255/100);
    Esc_Reg(REG_SOUND, ((uint32_t)nota << 8) | efecto);
    Esc_Reg(REG_PLAY, 1);
}

static void voz(void)
{
    Esc_Reg(REG_VOL_PB, volumen*255/100);
    Esc_Reg(REG_PLAYBACK_START, audio_dir);
    Esc_Reg(REG_PLAYBACK_LENGTH, audio_len);
    Esc_Reg(REG_PLAYBACK_FREQ, audio_frec);
    Esc_Reg(REG_PLAYBACK_FORMAT, audio_fmt);
    Esc_Reg(REG_PLAYBACK_LOOP, 0);
    Esc_Reg(REG_PLAYBACK_PLAY, 1);
    voz_ciclos = audio_len*50/audio_frec+50; // duración más 1 s de pausa
    voz_veces--;
}

static uint32_t le32(const unsigned char *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t le16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

/* Copia las muestras del WAV a la RAM_G. Admite WAV mono de 8 bits, µ-law o PCM */
void hw_audio_cargar(void)
{
    const unsigned char *p = AUDIO_WAV, *datos = 0;
    uint32_t n = AUDIO_WAV_BYTES, pos = 12, tam, len = 0, frec = 0, i, dir, w;
    uint16_t formato = 0, canales = 0, bits = 0;

    /* salidas GPIO del FT800: bit 7 = pantalla, bits 0-1 = amplificador de audio de la VM800 */
    Esc_Reg(REG_GPIO_DIR, Lee_Reg(REG_GPIO_DIR) | 0x83);
    Esc_Reg(REG_GPIO, Lee_Reg(REG_GPIO) | 0x83);

    if (n < 44 || p[0] != 'R' || p[1] != 'I' || p[2] != 'F' || p[3] != 'F' || p[8] != 'W' || p[9] != 'A') return;
    while (pos+8 <= n) { // bloques del WAV
        tam = le32(p+pos+4);
        if (tam > n) break;
        if (p[pos] == 'f' && p[pos+1] == 'm' && p[pos+2] == 't') {
            formato = le16(p+pos+8);
            canales = le16(p+pos+10);
            frec = le32(p+pos+12);
            bits = le16(p+pos+22);
        } else if (p[pos] == 'd' && p[pos+1] == 'a' && p[pos+2] == 't' && p[pos+3] == 'a') {
            datos = p+pos+8;
            len = (pos+8+tam <= n) ? tam : n-pos-8;
        }
        pos += 8+tam+(tam & 1);
    }
    if (!datos || canales != 1 || bits != 8 || frec < 4000 || frec > 48000) return;
    if (formato == 7) audio_fmt = AUDIO_ULAW;
    else if (formato == 1) audio_fmt = AUDIO_LINEAL;
    else return;

    dir = (ram_g_libre+7) & ~7UL; // el FT800 pide dirección múltiplo de 8
    tam = len;
    len = (len+7) & ~7UL;
    if (dir+len > 256UL*1024) return;
    for (i = 0; i < len; i += 4) {
        int k;
        w = 0;
        for (k = 3; k >= 0; k--) {
            uint8_t b;
            if (i+k < tam) b = datos[i+k];
            else b = (audio_fmt == AUDIO_ULAW) ? 0xFF : 0x80; // silencio
            if (audio_fmt == AUDIO_LINEAL) b ^= 0x80; // de sin signo a con signo
            w = (w << 8) | b;
        }
        Esc_Reg(RAM_G+dir+i, w);
    }
    audio_dir = dir;
    audio_len = len;
    audio_frec = frec;
    ram_g_libre = dir+len;
}

bool hw_audio_hay(void)
{
    return audio_len > 0;
}

void hw_sonido_aviso(bool grabado)
{
    if (grabado && audio_len) {
        mel = TIMBRE;
        voz_veces = 2;
    } else {
        mel = MELODIA;
        voz_veces = 0;
    }
    mel_i = 0;
    mel_ciclos = 0;
    voz_ciclos = 0;
}

void hw_sonido_parar(void)
{
    mel_i = -1;
    voz_veces = 0;
    voz_ciclos = 0;
    Esc_Reg(REG_SOUND, 0);
    Esc_Reg(REG_PLAY, 1);
    Esc_Reg(REG_PLAYBACK_LENGTH, 0);
    Esc_Reg(REG_PLAYBACK_PLAY, 1);
}

void hw_sonido_prueba(void)
{
    sonido(76, SON_CAMPANA);
}

void hw_click(void)
{
    if (mel_i < 0 && voz_ciclos == 0) sonido(0, SON_CLICK);
}

void hw_volumen(int pct)
{
    volumen = pct;
}

void hw_brillo(int pct)
{
    Esc_Reg(REG_PWM_HZ, 10000); // PWM del brillo a 10 kHz (a 250 Hz se oye)
    Esc_Reg(REG_PWM_DUTY, pct*128/100);
}

#define TAM_RX 512
static volatile char rx[TAM_RX];
static volatile uint16_t rx_in = 0, rx_out = 0;
static char linea_buf[160];
static int linea_n = 0;

void IntUart7(void)
{
    uint32_t st = UARTIntStatus(UART7_BASE, true);
    UARTIntClear(UART7_BASE, st);
    while (UARTCharsAvail(UART7_BASE)) {
        char c = (char)UARTCharGetNonBlocking(UART7_BASE);
        uint16_t sig = (rx_in+1)%TAM_RX;
        if (sig != rx_out) {
            rx[rx_in] = c;
            rx_in = sig;
        }
    }
}

bool hw_uart_linea(char *linea, int max)
{
    while (rx_out != rx_in) {
        char c = rx[rx_out];
        rx_out = (rx_out+1)%TAM_RX;
        if (c == '\r') continue;
        if (c == '\n') {
            int n = linea_n < max-1 ? linea_n : max-1, i;
            for (i = 0; i < n; i++) linea[i] = linea_buf[i];
            linea[n] = 0;
            linea_n = 0;
            return true;
        }
        if (linea_n < (int)sizeof(linea_buf)) linea_buf[linea_n++] = c;
    }
    return false;
}

void hw_uart_envia(const char *s)
{
    while (*s) UARTCharPut(UART7_BASE, *s++);
}

void hw_init(uint32_t reloj)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOC);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOE);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOG);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOJ);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPION);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER1);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_UART7);

    /* LED y botón */
    GPIOPinTypeGPIOOutput(GPIO_PORTN_BASE, GPIO_PIN_0 | GPIO_PIN_1);
    GPIOPinTypeGPIOInput(GPIO_PORTJ_BASE, GPIO_PIN_0);
    GPIOPadConfigSet(GPIO_PORTJ_BASE, GPIO_PIN_0, GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    /* sensor Hall del vaso */
    SysCtlPeripheralEnable(SYSCTL_PERIPH_ADC0);
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_ADC0));
    ADCHardwareOversampleConfigure(ADC0_BASE, 16); // media de 16 muestras: menos ruido
    GPIOPinTypeADC(GPIO_PORTE_BASE, GPIO_PIN_4);
    ADCSequenceConfigure(ADC0_BASE, HALL_SS, ADC_TRIGGER_PROCESSOR, 0);
    ADCSequenceStepConfigure(ADC0_BASE, HALL_SS, 0, ADC_CTL_CH9 | ADC_CTL_IE | ADC_CTL_END);
    ADCSequenceEnable(ADC0_BASE, HALL_SS);
    ADCIntClear(ADC0_BASE, HALL_SS);
    adc_vaso = (uint16_t)adc_bloq();
    vaso_hall = hall_evalua(adc_vaso, false);
    vaso = vaso_hall;

    /* motor */
    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3);
    GPIOPinTypeGPIOOutput(GPIO_PORTG_BASE, GPIO_PIN_0);
    bobinas(0);
    TimerClockSourceSet(TIMER1_BASE, TIMER_CLOCK_SYSTEM);
    TimerConfigure(TIMER1_BASE, TIMER_CFG_PERIODIC);
    TimerLoadSet(TIMER1_BASE, TIMER_A, reloj/FREC_PASOS-1);
    TimerIntRegister(TIMER1_BASE, TIMER_A, IntMotor);
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    TimerEnable(TIMER1_BASE, TIMER_A);

    /* UART7 */
    GPIOPinConfigure(GPIO_PC4_U7RX);
    GPIOPinConfigure(GPIO_PC5_U7TX);
    GPIOPinTypeUART(GPIO_PORTC_BASE, GPIO_PIN_4 | GPIO_PIN_5);
    UARTConfigSetExpClk(UART7_BASE, reloj, BAUDIOS_ESP, UART_CONFIG_WLEN_8 | UART_CONFIG_STOP_ONE | UART_CONFIG_PAR_NONE);
    UARTFIFOLevelSet(UART7_BASE, UART_FIFO_TX4_8, UART_FIFO_RX4_8);
    UARTIntRegister(UART7_BASE, IntUart7);
    UARTIntEnable(UART7_BASE, UART_INT_RX | UART_INT_RT);
    UARTEnable(UART7_BASE);
}

void hw_paso(void)
{
    bool v = vaso_lee(); // filtro: 3 lecturas iguales (60 ms)
    if (v != vaso) {
        if (++vaso_cuenta >= 3) {
            vaso = v;
            vaso_cuenta = 0;
        }
    } else {
        vaso_cuenta = 0;
    }

    if (mel_i >= 0) { // melodía
        if (mel_ciclos == 0) {
            if (mel[mel_i][0] == 0) {
                mel_i = -1;
                if (voz_veces > 0) voz();
            } else {
                sonido(mel[mel_i][0], SON_CAMPANA);
                mel_ciclos = mel[mel_i][1];
                mel_i++;
            }
        } else {
            mel_ciclos--;
        }
    } else if (voz_ciclos > 0) { // mensaje grabado y pausa
        if (--voz_ciclos == 0 && voz_veces > 0) voz();
    }

    GPIOPinWrite(GPIO_PORTN_BASE, GPIO_PIN_1, vaso ? GPIO_PIN_1 : 0);
    GPIOPinWrite(GPIO_PORTN_BASE, GPIO_PIN_0, hw_motor_ocupado() ? GPIO_PIN_0 : 0);
}
