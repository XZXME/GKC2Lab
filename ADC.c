//*****************************************************************************
//
// ADC.c - API for ADC.
//
// Copyright：2020-2021,上海交通大学电子工程系实验教学中心
//
// Author:	上海交通大学电子工程系实验教学中心
// Version: 1.0.0.20210508
// Date：2021-05-08
// History：
//
//*****************************************************************************

//*****************************************************************************
//
// 头文件
//
//*****************************************************************************

#include "ADC.h"

//*****************************************************************************
//
// 宏定义
//
//*****************************************************************************

//*****************************************************************************
//
// 函数原型：void ADCInit(void)
// 函数功能：ADC0初始化
//           选择CH2/PE1作为ADC模拟输入端口，选用采样序列3
//           配置PIOSC时钟源、64x硬件过采样、16周期采样保持
// 函数参数：无
// 函数返回值：无
//
//*****************************************************************************
void ADCInit(void)
{
    // 使能ADC0模块
    SysCtlPeripheralEnable(SYSCTL_PERIPH_ADC0);

    // 使能端口E
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOE);

    // 使用CH2/PE1管脚作为ADC输入
     GPIOPinTypeADC(GPIO_PORTE_BASE, GPIO_PIN_1);

    // 选用采样序列3，触发信号是ADCProcessorTrigger，优先级为0
    ADCSequenceConfigure(ADC0_BASE, 3, ADC_TRIGGER_PROCESSOR, 0);

    // 配置ADC时钟：PIOSC 16MHz内部精密振荡器，125ksps低采样率，降低噪声
    ADCClockConfigSet(ADC0_BASE, ADC_CLOCK_SRC_PIOSC | ADC_CLOCK_RATE_EIGHTH, 1);

    // 启用64x硬件过采样：SAC寄存器，每个读数为64次硬件平均，SNR提升约8倍
    ADCHardwareOversampleConfigure(ADC0_BASE, ADC_SAC_AVG_64X);

    // 配置采样序列3的第0步（也只有1步）：
    // ADC_CTL_CH2--选择CH2为输入通道； ADC_CTL_END--采样序列的最后一个
    // ADC_CTL_IE--采样序列结束后产生中断；
    // ADC_CTL_SHOLD_16--采样保持时间16个ADC时钟（默认仅4个）
    ADCSequenceStepConfigure(ADC0_BASE, 3, 0, ADC_CTL_CH2 | ADC_CTL_IE |
                             ADC_CTL_END | ADC_CTL_SHOLD_16);

    // 使能采样序列3
    ADCSequenceEnable(ADC0_BASE, 3);

    // 在采样前清除ADC中断状态标志
    ADCIntClear(ADC0_BASE, 3);
}

//*****************************************************************************
//
// 函数原型：uint32_t ADC_Sample(void)
// 函数功能：读取ADC采样值（含64x硬件过采样平均）
// 函数参数：无
// 函数返回值：ADC采样值[0-4095]
//
//*****************************************************************************
uint32_t ADC_Sample(void)
{

    // pui32ADC0Value数组用于从ADC FIFO读取数据
    uint32_t pui32ADC0Value[1];

    // 触发ADC转换
    ADCProcessorTrigger(ADC0_BASE, 3);

    // 等待转换完成
    while(!ADCIntStatus(ADC0_BASE, 3, false))
    {
    }

    // 清除ADC中断标志
    ADCIntClear(ADC0_BASE, 3);

    // 读取ADC结果值,存储在数组pui32ADC0Value中
    ADCSequenceDataGet(ADC0_BASE, 3, pui32ADC0Value);

    // pui32ADC0Value[0]就是PE1引脚输入电压的采样值
    return pui32ADC0Value[0];
}
