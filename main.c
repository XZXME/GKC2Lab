//*****************************************************************************
// receive.c
// 基本功能接收端：PL4测频，频率->温度解码显示；UART4设置FM载频。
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

#define SYSTICK_FREQUENCY 50
#define V_T100ms 5
#define V_T1s    50
#define V_T2s    100
#define V_T10s   500
#define FREQUENCY_MIN 300
#define FREQUENCY_MAX 4000

extern unsigned int ui_state;

volatile uint32_t g_ui32SysClock;
volatile uint32_t g_FM_freq = 996;
volatile char g_FM_ATCmd[30] = "AT+FRE=996\r\n";
volatile uint32_t g_ui32MeasuredFreq = 0;
volatile uint32_t g_ui32PulseWidth20ms = 0;

volatile uint8_t g_ui8INTStatus = 0;
volatile uint32_t g_ui32TPreCount = 0;
volatile uint32_t g_ui32TCurCount = 0;

uint8_t clock100ms = 0;
uint16_t clock1s = 0, clock2s = 0, clock10s = 0;
uint8_t clock100ms_flag = 0, clock1s_flag = 0;
uint8_t NOKEY_clock5s_flag = 0;   // 实际按2s使用，供提示页返回
uint8_t NOKEY_clock10s_flag = 0;

uint8_t digit[8] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
uint8_t pnt = 0x00;
uint8_t led[8] = {0,0,0,0,0,0,0,0};
uint8_t key_code = 0;
volatile uint8_t ui_key_event = 0;   // SysTick only generates key event; UI consumes it in main loop

void GPIOInit(void);
void SysTickInit(void);
void Timer0Init(void);
void Timer1Init(void);
void Timer2Init(void);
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

int main(void)
{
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

    TimerEnable(TIMER0_BASE, TIMER_A);
    TimerEnable(TIMER1_BASE, TIMER_A);
    TimerEnable(TIMER2_BASE, TIMER_A);

    while (1) {
        if (g_ui8INTStatus) {
            g_ui8INTStatus = 0;
            g_ui32MeasuredFreq = (g_ui32TCurCount >= g_ui32TPreCount) ?
                (g_ui32TCurCount - g_ui32TPreCount) :
                (g_ui32TCurCount + 0xFFFF - g_ui32TPreCount);

            if (g_ui32MeasuredFreq >= FREQUENCY_MIN && g_ui32MeasuredFreq <= FREQUENCY_MAX) {
                digit[4] = g_ui32MeasuredFreq / 1000 % 10;
                digit[5] = g_ui32MeasuredFreq / 100 % 10;
                digit[6] = g_ui32MeasuredFreq / 10 % 10;
                digit[7] = g_ui32MeasuredFreq % 10;
            } else {
                digit[4] = 'E'; digit[5] = 'R'; digit[6] = 'R'; digit[7] = ' ';
            }
            ui_refresh_home_values();
        }

        if (clock1s_flag) {
            clock1s_flag = 0;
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

void Timer0Init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER0);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOL);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOL)) { }
    GPIOPinConfigure(GPIO_PL4_T0CCP0);
    GPIOPinTypeTimer(GPIO_PORTL_BASE, GPIO_PIN_4);
    GPIOPadConfigSet(GPIO_PORTL_BASE, GPIO_PIN_4, GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);
    TimerConfigure(TIMER0_BASE, TIMER_CFG_SPLIT_PAIR | TIMER_CFG_A_CAP_COUNT_UP);
    TimerControlEvent(TIMER0_BASE, TIMER_A, TIMER_EVENT_POS_EDGE);
}

void Timer1Init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER1);
    TimerConfigure(TIMER1_BASE, TIMER_CFG_PERIODIC);
    TimerLoadSet(TIMER1_BASE, TIMER_A, g_ui32SysClock);
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    IntEnable(INT_TIMER1A);
}

void Timer2Init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER2);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF)) { }
    GPIOPinConfigure(GPIO_PF4_T2CCP0);
    GPIOPinTypeTimer(GPIO_PORTF_BASE, GPIO_PIN_4);
    GPIOPadConfigSet(GPIO_PORTF_BASE, GPIO_PIN_4, GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);
    TimerConfigure(TIMER2_BASE, TIMER_CFG_A_CAP_TIME_UP);
    TimerControlEvent(TIMER2_BASE, TIMER_A, TIMER_EVENT_BOTH_EDGES);
    TimerLoadSet(TIMER2_BASE, TIMER_A, 0x0000);
    TimerIntEnable(TIMER2_BASE, TIMER_CAPA_EVENT);
    IntEnable(INT_TIMER2A);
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
    Timer0Init();
    Timer1Init();
    Timer2Init();
    UART4Init();
    SysTickInit();
    IntMasterEnable();
    IntPrioritySet(INT_TIMER1A, 0x00);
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
    if (++clock100ms >= V_T100ms) { clock100ms_flag = 1; clock100ms = 0; }
    if (++clock1s >= V_T1s) { clock1s_flag = 1; clock1s = 0; }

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

void TIMER1A_Handler(void)
{
    TimerIntClear(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    g_ui32TPreCount = g_ui32TCurCount;
    g_ui32TCurCount = TimerValueGet(TIMER0_BASE, TIMER_A);
    g_ui8INTStatus = 1;
}

void TIMER2A_Handler(void)
{
    TimerIntClear(TIMER2_BASE, TIMER_CAPA_EVENT);
    g_ui32PulseWidth20ms = (uint32_t)(TimerValueGet64(TIMER2_BASE) / 400000);
}
