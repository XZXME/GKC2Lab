//*****************************************************************************
// main.c -- Generic project template for TM4C1294NCPDT
//*****************************************************************************
#include <stdint.h>
#include <stdbool.h>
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

#include "JLX12864.h"
#include "ADC.h"
#include "PWM.h"
#include "LM75BD.h"

#define SYSTICK_FREQUENCY 50
#define V_T40ms  2
#define V_T100ms 5
#define V_T1s    50
#define V_T3s    150

uint32_t g_ui32SysClock;

uint8_t clock40ms = 0, clock100ms = 0;
uint16_t clock1s = 0, clock3s = 0;
uint8_t clock40ms_flag = 0, clock100ms_flag = 0, clock1s_flag = 0, clock3s_flag = 0;

void GPIOInit(void);
void SysTickInit(void);
void DevicesInit(void);

int main(void)
{
    DevicesInit();

    while (1) {
        if (clock40ms_flag) {
            clock40ms_flag = 0;
        }
        if (clock100ms_flag) {
            clock100ms_flag = 0;
        }
        if (clock1s_flag) {
            clock1s_flag = 0;
        }
        if (clock3s_flag) {
            clock3s_flag = 0;
        }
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
    SysTickInit();
    IntMasterEnable();
    IntPrioritySet(FAULT_SYSTICK, 0xe0);
}

void SysTick_Handler(void)
{
    if (++clock40ms >= V_T40ms) { clock40ms_flag = 1; clock40ms = 0; }
    if (++clock100ms >= V_T100ms) { clock100ms_flag = 1; clock100ms = 0; }
    if (++clock1s >= V_T1s) { clock1s_flag = 1; clock1s = 0; }
    if (++clock3s >= V_T3s) { clock3s_flag = 1; clock3s = 0; }
}
