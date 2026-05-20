//*****************************************************************************
//
// JLX12864.h - Prototypes for the JLX12864 driver.
//
// Copyright：2020-2021,上海交通大学电子工程系实验教学中心
// 
// Author: 上海交通大学电子工程系实验教学中心
// Version: 1.0.0.20210514 
// Date：2021-05-14
// History：
//
//*****************************************************************************

#ifndef __JLX12864_H__
#define __JLX12864_H__

//*****************************************************************************
//
// If building with a C++ compiler, make all of the definitions in this header
// have a C binding.
//
//*****************************************************************************
#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include <stdbool.h>
#include "inc/hw_memmap.h"        // 基址宏定义
#include "inc/hw_types.h"         // 数据类型宏定义，寄存器访问函数
#include "driverlib/debug.h"      // 调试用
#include "driverlib/gpio.h"       // 通用IO口宏定义
#include "driverlib/pin_map.h"    // TM4C系列MCU外围设备管脚宏定义
#include "driverlib/sysctl.h"			// 系统控制定义
#include "driverlib/systick.h"    // SysTick Driver 原型
#include "driverlib/interrupt.h"  // NVIC Interrupt Controller Driver 原型

//*****************************************************************************
//
// Prototypes for the APIs.
//
//*****************************************************************************

#define LCD_CS_H GPIOPinWrite(GPIO_PORTB_BASE, GPIO_PIN_4, GPIO_PIN_4)  // LCD_CS <--> PB4
#define LCD_CS_L GPIOPinWrite(GPIO_PORTB_BASE, GPIO_PIN_4, 0x00) 
#define LCD_SCK_H GPIOPinWrite(GPIO_PORTB_BASE, GPIO_PIN_5, GPIO_PIN_5)  // LCD_SCK <--> PB5
#define LCD_SCK_L GPIOPinWrite(GPIO_PORTB_BASE, GPIO_PIN_5, 0x00) 
#define LCD_SDA_H GPIOPinWrite(GPIO_PORTE_BASE, GPIO_PIN_4, GPIO_PIN_4)  // LCD_SDA <--> PE4
#define LCD_SDA_L GPIOPinWrite(GPIO_PORTE_BASE, GPIO_PIN_4, 0x00) 
#define LCD_RST_H GPIOPinWrite(GPIO_PORTK_BASE, GPIO_PIN_0, GPIO_PIN_0)  // LCD_RST <--> PK0
#define LCD_RST_L GPIOPinWrite(GPIO_PORTK_BASE, GPIO_PIN_0, 0x00) 
#define LCD_RS_H GPIOPinWrite(GPIO_PORTK_BASE, GPIO_PIN_1, GPIO_PIN_1)  // LCD_RS <--> PK1
#define LCD_RS_L GPIOPinWrite(GPIO_PORTK_BASE, GPIO_PIN_1, 0x00) 

#define LCD_ROM_IN_H GPIOPinWrite(GPIO_PORTK_BASE, GPIO_PIN_2, GPIO_PIN_2)  // ROM_IN <--> PK2
#define LCD_ROM_IN_L GPIOPinWrite(GPIO_PORTK_BASE, GPIO_PIN_2, 0x00) 
#define LCD_ROM_SCK_H GPIOPinWrite(GPIO_PORTC_BASE, GPIO_PIN_5, GPIO_PIN_5)  // ROM_SCK <--> PC5
#define LCD_ROM_SCK_L GPIOPinWrite(GPIO_PORTC_BASE, GPIO_PIN_5, 0x00) 
#define LCD_ROM_CS_H GPIOPinWrite(GPIO_PORTC_BASE, GPIO_PIN_4, GPIO_PIN_4)  // ROM_CS <--> PC4
#define LCD_ROM_CS_L GPIOPinWrite(GPIO_PORTC_BASE, GPIO_PIN_4, 0x00) 

#define LCD_ROM_OUT GPIOPinRead(GPIO_PORTC_BASE, GPIO_PIN_6)  // ROM_OUT <--> PC6

#define TEST_H GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_1, GPIO_PIN_1)  // LCD_delay时间测试管脚
#define TEST_L GPIOPinWrite(GPIO_PORTF_BASE, GPIO_PIN_1, 0x00) 

//**************************************************************************************

//延时 
extern void LCD_delay(uint16_t n_ms); 

//短延时 
extern void LCD_delay_us(uint16_t n_us); 

//LCD 模块初始化 
extern void initial_lcd(void); 
    
//全屏清屏 
extern void clear_screen(void);

// 显示ROM字库中 16x16 点阵图像、汉字或 8x16 点阵的字符、其他图标 
extern void display_GB2312_string(uint8_t page, uint8_t column, uint8_t *text, uint8_t inverse);

// 显示ROM字库中 5x8 点阵图像、字符 
extern void display_string_5x8(uint8_t page,uint8_t column,uint8_t *text, uint8_t inverse); 
    
//显示 128x64 点阵图像 
extern void display_128x64(uint8_t *dp, uint8_t inverse);

//显示 16x16 点阵图像、汉字、生僻字或 16x16 点阵的其他图标 
extern void display_graphic_16x16(uint8_t page, uint8_t column, uint8_t *dp, uint8_t inverse); 

//显示 8x16 点阵图像、ASCII, 或 8x16 点阵的自造字符、其他图标 
extern void display_graphic_8x16(uint8_t page, uint8_t column, uint8_t *dp, uint8_t inverse);

// 显示 5x8 点阵图像、ASCII, 或 5x8 点阵的自造字符、其他图标 
extern void display_graphic_5x8(uint8_t page, uint8_t column, uint8_t *dp, uint8_t inverse);

//LCD GPIO初始化
static void LCD_PORT_init(void);

//写指令到 LCD 模块 
static void transfer_command_lcd(uint8_t data1); 

//写数据到 LCD 模块 
static void transfer_data_lcd(int data1); 

static void lcd_address(uint16_t page,uint16_t column); 

//送指令到晶联讯字库 IC 
static void send_command_to_ROM(uint8_t datu); 

//从晶联讯字库 IC 中取汉字或字符数据（1 个字节） 
static uint8_t get_data_from_ROM(void);  

//从指定地址读出数据写到液晶屏指定（page,column)座标中 
static void get_and_write_16x16(uint32_t fontaddr,uint8_t page,uint8_t column, uint8_t inverse); 

//从指定地址读出数据写到液晶屏指定（page,column)座标中 
static void get_and_write_8x16(uint32_t fontaddr, uint8_t page, uint8_t column, uint8_t inverse);

//从指定地址读出数据写到液晶屏指定（page,column)座标中 
static void get_and_write_5x8(uint32_t  fontaddr, uint8_t page, uint8_t column, uint8_t inverse); 

//*****************************************************************************
//
// Mark the end of the C bindings section for C++ compilers.
//
//*****************************************************************************
#ifdef __cplusplus
}
#endif

#endif // __JLX12864_H__
