//*****************************************************************************
// exp5_transmit.c
// 基本功能发射端：测电压、测温度、温度->频率编码，PG0输出PWM；UART4设置FM载频。
//*****************************************************************************
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "inc/hw_ints.h"
#include "driverlib/debug.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/sysctl.h"
#include "driverlib/systick.h"
#include "driverlib/interrupt.h"
#include "driverlib/timer.h"
#include "driverlib/fpu.h"
#include "driverlib/uart.h"

#include "tm1638.h"
#include "JLX12864.h"
#include "ADC.h"
#include "PWM.h"
#include "LM75BD.h"

#define SYSTICK_FREQUENCY 50
#define V_T40ms  2
#define V_T100ms 5
#define V_T1s    50
#define V_T2s    100
#define V_T3s    150
#define V_T10s   500

#define TEMP_FREQ_MIN 300
#define TEMP_FREQ_MAX 4000

extern unsigned int ui_state;

uint32_t g_ui32SysClock;
uint32_t g_ui32ADC0Value;
uint32_t g_ui32ADC0Voltage;       // 单位：0.01V
uint16_t g_ui16Temperature;       // 单位：0.01℃，供UI显示
uint32_t g_ui32PWMFreq = TEMP_FREQ_MIN;
uint32_t g_FM_freq = 996;         // xxx.x MHz，996表示99.6MHz
char g_FM_ATCmd[30] = "AT+FRE=996\r\n";

uint8_t clock40ms = 0, clock100ms = 0;
uint16_t clock1s = 0, clock2s = 0, clock3s = 0, clock10s = 0;
uint8_t clock40ms_flag = 0, clock100ms_flag = 0, clock1s_flag = 0, clock3s_flag = 0;
uint8_t NOKEY_clock5s_flag = 0;   // 实际按2s使用，供提示页返回
uint8_t NOKEY_clock10s_flag = 0;

uint8_t digit[8] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
uint8_t pnt = 0x00;
uint8_t led[8] = {0,0,0,0,0,0,0,0};
uint8_t key_code = 0;
volatile uint8_t ui_key_event = 0;   // SysTick only generates key event; UI consumes it in main loop

static uint32_t adc_sum = 0;
static uint8_t adc_count = 0;

void GPIOInit(void);
void SysTickInit(void);
void UART4Init(void);
void DevicesInit(void);
void UARTStringPut(uint32_t ui32Base, const char *cMessage);
void initial_act(void);
void ui_state_proc(unsigned int ui_state);
void ENTER_detect(void);
void DOWN_detect(void);
void UP_detect(void);
void INCREASE_detect(void);
void DECREASE_detect(void);
void display_ui_act(unsigned int i);
void ui_refresh_home_values(void);

static uint32_t TempToFreqHz(uint16_t temp_tenth)
{
    uint32_t f = 300 + (925UL * temp_tenth + 50) / 100;
    if (f < TEMP_FREQ_MIN) f = TEMP_FREQ_MIN;
    if (f > TEMP_FREQ_MAX) f = TEMP_FREQ_MAX;
    return f;
}

static void PWMSetFrequencyDirect(uint32_t targetFreq)
{
    if (targetFreq < TEMP_FREQ_MIN) targetFreq = TEMP_FREQ_MIN;
    if (targetFreq > TEMP_FREQ_MAX) targetFreq = TEMP_FREQ_MAX;
    if (g_ui32PWMFreq != targetFreq) {
        PWMStart(targetFreq);
        g_ui32PWMFreq = targetFreq;
    }
}

int main(void)
{
    int16_t temp_raw;
    uint16_t temp_abs;
    uint32_t freq;

    DevicesInit();
    while (clock100ms < 3) { }
    TM1638_Init();
    initial_lcd();
    SysCtlDelay(g_ui32SysClock / 30);   // 等LCD初始化稳定，减少开机残留光标/反白
    clear_screen();
    initial_act();
    display_ui_act(0);

    UARTStringPut(UART4_BASE, "AT+FRE=996\r\n");
    SysCtlDelay(200 * (g_ui32SysClock / 3000));
    UARTStringPut(UART4_BASE, "AT+VOL=15\r\n");
    SysCtlDelay(200 * (g_ui32SysClock / 3000));

    PWMStart(g_ui32PWMFreq);

    while (1) {
        if (clock40ms_flag) {
            clock40ms_flag = 0;
            g_ui32ADC0Value = ADC_Sample();
            adc_sum += g_ui32ADC0Value;
            if (++adc_count >= 25) {
                g_ui32ADC0Voltage = (adc_sum * 3300 + 51187) / 102375;
                adc_sum = 0;
                adc_count = 0;
            }
        }

        if (clock1s_flag) {
            clock1s_flag = 0;
            ui_refresh_home_values();
        }

        if (clock3s_flag) {
            clock3s_flag = 0;
            temp_raw = GetTemputerature(LM75BD_ADR);
            temp_abs = (temp_raw < 0) ? (uint16_t)(-temp_raw) : (uint16_t)temp_raw;
            g_ui16Temperature = temp_abs;

            freq = TempToFreqHz(temp_abs);
            PWMSetFrequencyDirect(freq);

            digit[4] = freq / 1000 % 10;
            digit[5] = freq / 100 % 10;
            digit[6] = freq / 10 % 10;
            digit[7] = freq % 10;
            ui_refresh_home_values();
        }

        ui_state_proc(ui_state);
    }
}

void GPIOInit(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOK);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOK)) { }
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOM);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOM)) { }
    GPIOPinTypeGPIOOutput(GPIO_PORTK_BASE, GPIO_PIN_4 | GPIO_PIN_5);
    GPIOPinTypeGPIOOutput(GPIO_PORTM_BASE, GPIO_PIN_0);
}

void SysTickInit(void)
{
    SysTickPeriodSet(g_ui32SysClock / SYSTICK_FREQUENCY);
    SysTickEnable();
    SysTickIntEnable();
}

void UARTStringPut(uint32_t ui32Base, const char *cMessage)
{
    while (*cMessage != '\0') UARTCharPut(ui32Base, *(cMessage++));
}

void UART4Init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_UART4);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOA)) { }
    GPIOPinConfigure(GPIO_PA2_U4RX);
    GPIOPinConfigure(GPIO_PA3_U4TX);
    GPIOPinTypeUART(GPIO_PORTA_BASE, GPIO_PIN_2 | GPIO_PIN_3);
    UARTConfigSetExpClk(UART4_BASE, g_ui32SysClock, 38400,
                        UART_CONFIG_WLEN_8 | UART_CONFIG_STOP_ONE | UART_CONFIG_PAR_NONE);
}

void DevicesInit(void)
{
    g_ui32SysClock = SysCtlClockFreqSet((SYSCTL_XTAL_25MHZ | SYSCTL_OSC_MAIN |
                                         SYSCTL_USE_PLL | SYSCTL_CFG_VCO_480), 20000000);
    FPULazyStackingEnable();
    FPUEnable();

    GPIOInit();
    I2C0Init();
    ADCInit();
    PWMInit();
    UART4Init();
    SysTickInit();
    IntMasterEnable();
    IntPrioritySet(FAULT_SYSTICK, 0xe0);
}

static void UIKeyEventScan(void)
{
    static uint8_t key_prev = 0;
    static uint8_t repeat_key = 0;
    static uint8_t repeat_count = 0;

    if (key_code == 0) {
        key_prev = 0;
        repeat_key = 0;
        repeat_count = 0;
        return;
    }

    if (key_prev == 0 || key_code != repeat_key) {
        if (ui_key_event == 0) ui_key_event = key_code;
        repeat_key = key_code;
        repeat_count = 0;
        key_prev = key_code;
        return;
    }

    if (key_code == 2 || key_code == 8) {
        if (++repeat_count >= 10) {
            if (ui_key_event == 0) ui_key_event = key_code;
            repeat_count = 0;
        }
    }

    key_prev = key_code;
}


void SysTick_Handler(void)
{
    if (++clock40ms >= V_T40ms) { clock40ms_flag = 1; clock40ms = 0; }
    if (++clock100ms >= V_T100ms) { clock100ms_flag = 1; clock100ms = 0; }
    if (++clock1s >= V_T1s) { clock1s_flag = 1; clock1s = 0; }
    if (++clock3s >= V_T3s) { clock3s_flag = 1; clock3s = 0; }

    TM1638_RefreshDIGIandLED(digit, pnt, led);
    key_code = TM1638_Readkeyboard();
    UIKeyEventScan();

    if (key_code == 0) {
        if (++clock10s >= V_T10s) { NOKEY_clock10s_flag = 1; clock10s = 0; }
        if (++clock2s >= V_T2s) { NOKEY_clock5s_flag = 1; clock2s = 0; }
    } else {
        clock10s = 0;
        clock2s = 0;
    }
}
