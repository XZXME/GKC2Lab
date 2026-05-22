//*****************************************************************************
// transmit.c
// 发射端：保留基础功能；基础模式下 PG0 输出温度编码PWM；乐曲模式下 PF3 本地播放，PG0 输出乐曲PWM到FM发射模块右声道。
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

#define MUSIC_NOTE_REST 0
#define MUSIC_SPEED_SLOW   0
#define MUSIC_SPEED_NORMAL 1
#define MUSIC_SPEED_FAST   2

typedef struct
{
    uint16_t freq_hz;
    uint16_t duration_ms;
} MusicNote_t;

// 简易乐曲：以《小星星》前两句为例。
// 说明：
// 1. MUSIC_NOTE_REST 表示休止符。
// 2. 为避免相邻相同音调连在一起，每个发声音符后加入一个短暂停顿。
// 3. 每个音符的“发声时长 + 停顿时长”仍等于原时值，因此整体节奏不变。

#define MUSIC_GAP_MS      50

static const MusicNote_t g_music[] =
{
    {523, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {523, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {784, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {784, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},

    {880, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {880, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {784,1000 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},

    {698, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {698, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {659, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {659, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},

    {587, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {587, 500 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},
    {523,1000 - MUSIC_GAP_MS}, {MUSIC_NOTE_REST, MUSIC_GAP_MS},

    {MUSIC_NOTE_REST, 500},
    {MUSIC_NOTE_REST, 500}
};

#define MUSIC_NOTE_COUNT   (sizeof(g_music) / sizeof(g_music[0]))

extern unsigned int ui_state;

uint32_t g_ui32SysClock;
uint32_t g_ui32ADC0Value;
uint32_t g_ui32ADC0Voltage;       // 单位：0.01V
uint16_t g_ui16Temperature;       // 单位：0.1℃，供UI显示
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

volatile uint8_t g_music_mode = 0;                  // 0:基础模式 1:乐曲模式
volatile uint8_t g_music_speed = MUSIC_SPEED_NORMAL; // 慢/正常/快
volatile uint8_t g_music_mute = 0;                  // 0:发声 1:静音

static uint32_t adc_sum = 0;
static uint8_t adc_count = 0;
static uint16_t g_music_index = 0;

static void MusicLocalPWMStop(void)
{
    PWMGenDisable(PWM0_BASE, PWM_GEN_1);
}

// PG0(M0PWM4)接FM发射模块右声道，用于乐曲异地播放。
// 注意：本地静音只关闭PF3蜂鸣器，PG0仍继续输出，保证接收端可继续播放。
static void MusicRemotePWMStop(void)
{
    PWMStop();
}

static void MusicRemotePWMStart(uint32_t freq_hz)
{
    if (freq_hz == MUSIC_NOTE_REST || !g_music_mode) {
        MusicRemotePWMStop();
        return;
    }
    PWMStart(freq_hz);
}

static void MusicPWMStop(void)
{
    MusicLocalPWMStop();
    MusicRemotePWMStop();
}

static void MusicLocalPWMStart(uint32_t freq_hz)
{
    uint32_t period;

    if (freq_hz == MUSIC_NOTE_REST || g_music_mute || !g_music_mode) {
        MusicLocalPWMStop();
        return;
    }

    period = g_ui32SysClock / freq_hz;
    if (period < 2) period = 2;

    PWMGenDisable(PWM0_BASE, PWM_GEN_1);
    PWMGenPeriodSet(PWM0_BASE, PWM_GEN_1, period);
    PWMPulseWidthSet(PWM0_BASE, PWM_OUT_3, period / 2);
    PWMGenEnable(PWM0_BASE, PWM_GEN_1);
}

static uint32_t MusicDurationBySpeed(uint16_t base_ms)
{
    uint32_t ms = base_ms;

    if (g_music_speed == MUSIC_SPEED_FAST) {
        ms = (base_ms * 2U) / 3U;       // 快放：约 1.5 倍速度
    } else if (g_music_speed == MUSIC_SPEED_SLOW) {
        ms = (base_ms * 3U) / 2U;       // 慢放：约 0.67 倍速度
    }

    if (ms < 80U) ms = 80U;
    return ms;
}

static void MusicPlayCurrentNote(void)
{
    uint32_t ticks_per_ms = g_ui32SysClock / 1000U;
    uint32_t load_value;
    uint32_t duration_ms;

    if (MUSIC_NOTE_COUNT == 0) {
        MusicPWMStop();
        TimerDisable(TIMER1_BASE, TIMER_A);
        return;
    }

    if (g_music_index >= MUSIC_NOTE_COUNT) {
        g_music_index = 0;
    }

    duration_ms = MusicDurationBySpeed(g_music[g_music_index].duration_ms);
    load_value = ticks_per_ms * duration_ms;
    if (load_value < 2U) load_value = 2U;

    TimerLoadSet(TIMER1_BASE, TIMER_A, load_value - 1U);

    MusicLocalPWMStart(g_music[g_music_index].freq_hz);
    MusicRemotePWMStart(g_music[g_music_index].freq_hz);
}

void GPIOInit(void);
void SysTickInit(void);
void UART4Init(void);
void MusicInit(void);
void MusicModeEnter(void);
void MusicModeExit(void);
void MusicSpeedSet(uint8_t speed);
void MusicSpeedNext(void);
void MusicSpeedPrev(void);
void MusicMuteToggle(void);
void TIMER1A_Handler(void);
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
                g_ui32ADC0Voltage = (adc_sum * 330 + 51187) / 102375;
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
            // 基础模式：PG0输出温度编码信号；乐曲模式：PG0改为输出乐曲信号到FM发射模块右声道。
            // 乐曲模式下仍记录最新温度频率，退出乐曲页后立即恢复基础功能输出。
            if (g_music_mode) {
                g_ui32PWMFreq = freq;
            } else {
            PWMSetFrequencyDirect(freq);
            }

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

//********************************************************************************************
// 函数功能：初始化乐曲播放硬件。
//           PF3 复用为 M0PWM3，输出音频方波驱动实验底板无源蜂鸣器，实现本地播放；
//           PG0 复用为 M0PWM4，接FM发射模块右声道，实现乐曲信号传送；
//           Timer1A 用作音符持续时间计时，到时后在中断中切换到下一个音符。
//********************************************************************************************
void MusicInit(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF)) { }

    GPIOPinConfigure(GPIO_PF3_M0PWM3);
    GPIOPinTypePWM(GPIO_PORTF_BASE, GPIO_PIN_3);

    PWMOutputState(PWM0_BASE, PWM_OUT_3_BIT, true);
    PWMGenConfigure(PWM0_BASE, PWM_GEN_1, PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);
    MusicPWMStop();

    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER1);
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_TIMER1)) { }
    TimerConfigure(TIMER1_BASE, TIMER_CFG_PERIODIC);
    TimerIntClear(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    TimerIntEnable(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    IntEnable(INT_TIMER1A);
    TimerDisable(TIMER1_BASE, TIMER_A);
}

void MusicModeEnter(void)
{
    g_music_mode = 1;
    g_music_index = 0;
    TimerDisable(TIMER1_BASE, TIMER_A);
    MusicPlayCurrentNote();
    TimerEnable(TIMER1_BASE, TIMER_A);
}

void MusicModeExit(void)
{
    g_music_mode = 0;
    TimerDisable(TIMER1_BASE, TIMER_A);
    MusicPWMStop();
    // 返回首页/基础模式后，PG0立即恢复温度编码PWM输出。
    PWMStart(g_ui32PWMFreq);
}

void MusicSpeedSet(uint8_t speed)
{
    if (speed > MUSIC_SPEED_FAST) speed = MUSIC_SPEED_NORMAL;
    g_music_speed = speed;
    if (g_music_mode) {
        TimerDisable(TIMER1_BASE, TIMER_A);
        MusicPlayCurrentNote();
        TimerEnable(TIMER1_BASE, TIMER_A);
    }
}

void MusicSpeedNext(void)
{
    if (g_music_speed == MUSIC_SPEED_SLOW) {
        MusicSpeedSet(MUSIC_SPEED_NORMAL);
    } else if (g_music_speed == MUSIC_SPEED_NORMAL) {
        MusicSpeedSet(MUSIC_SPEED_FAST);
    } else {
        MusicSpeedSet(MUSIC_SPEED_SLOW);
    }
}

void MusicSpeedPrev(void)
{
    if (g_music_speed == MUSIC_SPEED_FAST) {
        MusicSpeedSet(MUSIC_SPEED_NORMAL);
    } else if (g_music_speed == MUSIC_SPEED_NORMAL) {
        MusicSpeedSet(MUSIC_SPEED_SLOW);
    } else {
        MusicSpeedSet(MUSIC_SPEED_FAST);
    }
}

void MusicMuteToggle(void)
{
    g_music_mute = !g_music_mute;
    if (g_music_mode) {
        if (g_music_mute) {
            MusicLocalPWMStop();
        } else {
            MusicLocalPWMStart(g_music[g_music_index].freq_hz);
        }
    }
}

void TIMER1A_Handler(void)
{
    TimerIntClear(TIMER1_BASE, TIMER_TIMA_TIMEOUT);

    if (!g_music_mode) {
        MusicPWMStop();
        TimerDisable(TIMER1_BASE, TIMER_A);
        return;
    }

    g_music_index++;

    if (g_music_index >= MUSIC_NOTE_COUNT) {
        g_music_index = 0;
    }

    MusicPlayCurrentNote();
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
    MusicInit();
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
