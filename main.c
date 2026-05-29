//*****************************************************************************
// receive.c
// 接收端：保留基础功能；PL4在基础模式下作为T0CCP0测频并解码温度；
//         在乐曲模式下改作GPIO双沿中断输入，复刻FM音频整形方波到PF3蜂鸣器。
//         基础功能和乐曲功能复用同一个整形信号输入口PL4，由当前UI模式决定PL4功能。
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

#define FM_FREQUENCY_MIN 880
#define FM_FREQUENCY_MAX 1080

#define MUSIC_SPEED_SLOW   0
#define MUSIC_SPEED_NORMAL 1
#define MUSIC_SPEED_FAST   2

#define PULSE_WIDTH_SHORT_MS     30
#define PULSE_WIDTH_LONG_MS      100
#define PULSE_WIDTH_TOLERANCE_MS  20

#define PULSE_SHORT_MIN_MS        (PULSE_WIDTH_SHORT_MS - PULSE_WIDTH_TOLERANCE_MS)
#define PULSE_SHORT_MAX_MS        (PULSE_WIDTH_SHORT_MS + PULSE_WIDTH_TOLERANCE_MS)
#define PULSE_LONG_MIN_MS         (PULSE_WIDTH_LONG_MS - PULSE_WIDTH_TOLERANCE_MS)
#define PULSE_LONG_MAX_MS         (PULSE_WIDTH_LONG_MS + PULSE_WIDTH_TOLERANCE_MS)

extern unsigned int ui_state;

volatile uint32_t g_ui32SysClock;
volatile uint32_t g_FM_freq = 996;
volatile uint32_t g_ui32MeasuredFreq = 0;
volatile uint32_t g_ui32RiseCount = 0;      // Timer2A捕获的上升沿时刻
volatile uint32_t g_ui32FallCount = 0;      // Timer2B捕获的下降沿时刻
volatile bool g_bMeasurementDone = false;   // 一次测量完成标志

volatile uint8_t g_ui8INTStatus = 0;
volatile uint32_t g_ui32TPreCount = 0;
volatile uint32_t g_ui32TCurCount = 0;

volatile uint8_t ui_key_event = 0;

volatile uint8_t g_music_mode = 0;                   // 0:基础模式 1:乐曲模式
volatile uint8_t g_music_speed = MUSIC_SPEED_NORMAL; // 与发射端界面保持一致；接收端不改变实际传输速度
volatile uint8_t g_music_mute = 0;                   // 0:复刻到PF3 1:本地静音

uint8_t clock100ms = 0;
uint16_t clock1s = 0, clock2s = 0, clock10s = 0;
uint8_t clock100ms_flag = 0, clock1s_flag = 0;
uint8_t NOKEY_clock5s_flag = 0;   // 实际按2s使用，供提示页返回
uint8_t NOKEY_clock10s_flag = 0;

uint8_t digit[8] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
uint8_t pnt = 0x00;
uint8_t led[8] = {0,0,0,0,0,0,0,0};
uint8_t key_code = 0;

char g_FM_ATCmd[30] = "AT+FRE=996\r\n";

void GPIOInit(void);
void SysTickInit(void);
void Timer0Init(void);
void Timer1Init(void);
void Timer2Init(void);
void ReceiveSignalInputBasicInit(void);
void ReceiveSignalInputMusicInit(void);
void MusicReceiveInit(void);
void MusicModeEnter(void);
void MusicModeExit(void);
void MusicSpeedNext(void);
void MusicSpeedPrev(void);
void MusicMuteToggle(void);
void GPIOL_Handler(void);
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
void make_fm_cmd(uint32_t f);

int main(void)
{
    uint32_t ui32HighPeriod;
    float fPulseTime_ms;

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

    // Timer0已在ReceiveSignalInputBasicInit中启用；Timer1负责每秒读取一次计数值。
    TimerEnable(TIMER1_BASE, TIMER_A);
    TimerEnable(TIMER2_BASE, TIMER_BOTH);

    while (1) {
        if (g_bMeasurementDone) {
            g_bMeasurementDone = false;
            if (g_ui32FallCount > g_ui32RiseCount) {
                ui32HighPeriod = g_ui32FallCount - g_ui32RiseCount;
            } else {
                ui32HighPeriod = (0xFFFFFFFF - g_ui32RiseCount) + g_ui32FallCount;
            }

            fPulseTime_ms = (float)ui32HighPeriod / (float)g_ui32SysClock * 1000.0f;

            if (fPulseTime_ms >= PULSE_SHORT_MIN_MS && fPulseTime_ms <= PULSE_SHORT_MAX_MS 
                                                    && g_FM_freq > FM_FREQUENCY_MIN) {
                g_FM_freq -= 1;
                make_fm_cmd(g_FM_freq);
                UARTStringPut(UART4_BASE, g_FM_ATCmd);
            } else if (fPulseTime_ms >= PULSE_LONG_MIN_MS && fPulseTime_ms <= PULSE_LONG_MAX_MS 
                                                          && g_FM_freq < FM_FREQUENCY_MAX) {
                g_FM_freq += 1;
                make_fm_cmd(g_FM_freq);
                UARTStringPut(UART4_BASE, g_FM_ATCmd);
            }

            
        }

        if (g_ui8INTStatus && !g_music_mode) {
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

        if (g_ui8INTStatus && g_music_mode) {
            g_ui8INTStatus = 0;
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
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOA)) { }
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

    TimerDisable(TIMER0_BASE, TIMER_A);
    TimerConfigure(TIMER0_BASE, TIMER_CFG_SPLIT_PAIR | TIMER_CFG_A_CAP_COUNT_UP);
    TimerControlEvent(TIMER0_BASE, TIMER_A, TIMER_EVENT_POS_EDGE);
}

//********************************************************************************************
// 函数功能：基础模式下，PL4复用为T0CCP0输入，由Timer0A对整形后的基础功能频率信号计数。
//********************************************************************************************
void ReceiveSignalInputBasicInit(void)
{
    GPIOIntDisable(GPIO_PORTL_BASE, GPIO_INT_PIN_4);
    GPIOIntClear(GPIO_PORTL_BASE, GPIO_INT_PIN_4);

    GPIOPinConfigure(GPIO_PL4_T0CCP0);
    GPIOPinTypeTimer(GPIO_PORTL_BASE, GPIO_PIN_4);
    GPIOPadConfigSet(GPIO_PORTL_BASE, GPIO_PIN_4, GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    g_ui32TPreCount = 0;
    g_ui32TCurCount = 0;
    g_ui8INTStatus = 0;
    TimerEnable(TIMER0_BASE, TIMER_A);
}

//********************************************************************************************
// 函数功能：乐曲模式下，PL4改作普通GPIO输入，开启双沿中断；
//           中断中把PL4电平复刻到PF3，实现异地乐曲播放。
//********************************************************************************************
void ReceiveSignalInputMusicInit(void)
{
    TimerDisable(TIMER0_BASE, TIMER_A);
    g_ui8INTStatus = 0;

    GPIOPinTypeGPIOInput(GPIO_PORTL_BASE, GPIO_PIN_4);
    GPIOPadConfigSet(GPIO_PORTL_BASE, GPIO_PIN_4, GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);
    GPIOIntTypeSet(GPIO_PORTL_BASE, GPIO_PIN_4, GPIO_BOTH_EDGES);
    GPIOIntClear(GPIO_PORTL_BASE, GPIO_INT_PIN_4);
    GPIOIntEnable(GPIO_PORTL_BASE, GPIO_INT_PIN_4);
    IntEnable(INT_GPIOL);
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


    GPIOPinConfigure(GPIO_PA4_T2CCP0);
    GPIOPinConfigure(GPIO_PA5_T2CCP1);
    GPIOPinTypeTimer(GPIO_PORTA_BASE, GPIO_PIN_4 | GPIO_PIN_5);
    GPIOPadConfigSet(GPIO_PORTA_BASE, GPIO_PIN_4 | GPIO_PIN_5,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    TimerConfigure(TIMER2_BASE,
                   TIMER_CFG_SPLIT_PAIR |
                   TIMER_CFG_A_CAP_TIME_UP |
                   TIMER_CFG_B_CAP_TIME_UP);

    TimerPrescaleSet(TIMER2_BASE, TIMER_BOTH, 0xFF);

    TimerLoadSet(TIMER2_BASE, TIMER_BOTH, 0xFFFF);

    TimerControlEvent(TIMER2_BASE, TIMER_A, TIMER_EVENT_POS_EDGE);
    TimerControlEvent(TIMER2_BASE, TIMER_B, TIMER_EVENT_NEG_EDGE);

    TimerIntClear(TIMER2_BASE, TIMER_CAPA_EVENT | TIMER_CAPB_EVENT);

    TimerIntEnable(TIMER2_BASE, TIMER_CAPA_EVENT | TIMER_CAPB_EVENT);
    IntEnable(INT_TIMER2A);
    IntEnable(INT_TIMER2B);
}

//********************************************************************************************
// 函数功能：初始化异地乐曲播放的输出端。
//           PF3连接底板无源蜂鸣器；输入端PL4由当前模式动态切换。
//********************************************************************************************
void MusicReceiveInit(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF)) { }
    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, GPIO_PIN_3);
    GPIOPadConfigSet(GPIO_PORTF_BASE, GPIO_PIN_3, GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD);
    GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_3, 0);
}

void MusicModeEnter(void)
{
    g_music_mode = 1;
    GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_3, 0);
    ReceiveSignalInputMusicInit();
}

void MusicModeExit(void)
{
    g_music_mode = 0;
    GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_3, 0);
    ReceiveSignalInputBasicInit();
}

void MusicSpeedNext(void)
{
    if (g_music_speed == MUSIC_SPEED_SLOW) {
        g_music_speed = MUSIC_SPEED_NORMAL;
    } else if (g_music_speed == MUSIC_SPEED_NORMAL) {
        g_music_speed = MUSIC_SPEED_FAST;
    } else {
        g_music_speed = MUSIC_SPEED_SLOW;
    }
}

void MusicSpeedPrev(void)
{
    if (g_music_speed == MUSIC_SPEED_FAST) {
        g_music_speed = MUSIC_SPEED_NORMAL;
    } else if (g_music_speed == MUSIC_SPEED_NORMAL) {
        g_music_speed = MUSIC_SPEED_SLOW;
    } else {
        g_music_speed = MUSIC_SPEED_FAST;
    }
}

void MusicMuteToggle(void)
{
    g_music_mute = !g_music_mute;
    if (g_music_mute) {
        GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_3, 0);
    }
}

void GPIOL_Handler(void)
{
    uint32_t status = GPIOIntStatus(GPIO_PORTL_BASE, true);
    GPIOIntClear(GPIO_PORTL_BASE, status);

    // 只有乐曲模式才把PL4当作GPIO双沿中断输入；基础模式下PL4属于Timer0捕获/计数。
    if ((status & GPIO_INT_PIN_4) == GPIO_INT_PIN_4) {
        if (g_music_mode && !g_music_mute) {
            GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_3,
                         GPIOPinRead(GPIO_PORTL_BASE, GPIO_PIN_4) ? GPIO_PIN_3 : 0);
        } else {
            GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_3, 0);
        }
    }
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
    MusicReceiveInit();
    ReceiveSignalInputBasicInit();
    IntPrioritySet(INT_GPIOL, 0x00);
    IntPrioritySet(INT_TIMER1A, 0x20);
    IntPrioritySet(INT_TIMER2A, 0x40);
    IntPrioritySet(INT_TIMER2B, 0x40);
    IntPrioritySet(FAULT_SYSTICK, 0x80);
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

void make_fm_cmd(uint32_t f)
{
    // f为xxx.xMHz的10倍值，如996表示99.6MHz；模块命令使用3位数字。
	uint8_t i = 0;
    g_FM_ATCmd[i++] = 'A';
    g_FM_ATCmd[i++] = 'T';
    g_FM_ATCmd[i++] = '+';
    g_FM_ATCmd[i++] = 'F';
    g_FM_ATCmd[i++] = 'R';
    g_FM_ATCmd[i++] = 'E';
    g_FM_ATCmd[i++] = '=';
	if (f>999) 
		g_FM_ATCmd[i++] = (f / 1000) % 10 + '0';
    g_FM_ATCmd[i++] = (f / 100) % 10 + '0';
    g_FM_ATCmd[i++] = (f / 10) % 10 + '0';
    g_FM_ATCmd[i++] = f % 10 + '0';
    g_FM_ATCmd[i++] = '\r';
    g_FM_ATCmd[i++] = '\n';
    g_FM_ATCmd[i++] = '\0';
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

    // 基础模式下，PL4作为T0CCP0计数输入；乐曲模式下，PL4已切换为GPIO中断输入，
    // 因此不再读取Timer0计数，避免把乐曲方波误当作基础功能测频结果。
    if (!g_music_mode) {
    g_ui32TPreCount = g_ui32TCurCount;
    g_ui32TCurCount = TimerValueGet(TIMER0_BASE, TIMER_A);
    g_ui8INTStatus = 1;
    }
}

void TIMER2A_Handler(void)
{
    TimerIntClear(TIMER2_BASE, TIMER_CAPA_EVENT);
    g_ui32RiseCount = TimerValueGet(TIMER2_BASE, TIMER_A) +
                     (TimerPrescaleGet(TIMER2_BASE, TIMER_A) << 16);
}

void TIMER2B_Handler(void)
{
    TimerIntClear(TIMER2_BASE, TIMER_CAPB_EVENT);
    g_ui32FallCount = TimerValueGet(TIMER2_BASE, TIMER_B) +
                     (TimerPrescaleGet(TIMER2_BASE, TIMER_B) << 16);

    g_bMeasurementDone = true;
}
