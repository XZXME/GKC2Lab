//液晶屏型号：JLX12864G-086-PC-3S 
//接口：串行(SPI)
//中文字库：带中文字库 IC:JLX-GB2312,竖置横排 
//驱动 IC:UC1701X(与 ST7565R 兼容) 
//单片机：TM4C1294XL 

#include "JLX12864.h"


//GPIO初始化
void LCD_PORT_init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOC);		   // 使能端口 C
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOC));	   // 等待端口 C准备完毕	
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOK);		   // 使能端口 K
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOK)){};  // 等待端口 K准备完毕
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOB);		   // 使能端口 B
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOB));	   // 等待端口 B准备完毕		
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOE);		   // 使能端口 E
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOE)){};  // 等待端口 E准备完毕
    
    GPIOPinTypeGPIOOutput(GPIO_PORTK_BASE, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2);    // 设置端口 K的第0,1,2位为输出引脚
    GPIOPinTypeGPIOOutput(GPIO_PORTC_BASE, GPIO_PIN_4 | GPIO_PIN_5);    // 设置端口 C的第4,5位为输出引脚
    GPIOPinTypeGPIOOutput(GPIO_PORTB_BASE, GPIO_PIN_4 | GPIO_PIN_5);    // 设置端口 B的第4,5位为输出引脚
	GPIOPinTypeGPIOOutput(GPIO_PORTE_BASE, GPIO_PIN_4 );    // 设置端口 E的第4位为输出引脚

    GPIOPinTypeGPIOInput(GPIO_PORTC_BASE,GPIO_PIN_6);     // 设置端口 C的第6位为输入引脚
    
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOF);		   // 使能端口 F
    while(!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOF)){};  // 等待端口 F准备完毕
    GPIOPinTypeGPIOOutput(GPIO_PORTF_BASE, GPIO_PIN_1 );   // 设置端口 F的第1位为输出引脚,用于LCD_delay时间测试
}

//延时 
void LCD_delay(uint16_t n_ms) 
{    
    uint16_t j, k;
    //TEST_H;    
    for(j = 0; j <n_ms; j++) 
        for(k = 0; k <4000; k++);
        //for(k = 0; k <110; k++);
    //TEST_L;    
} 

//短延时 
void LCD_delay_us(uint16_t n_us) 
{ 
    uint16_t j, k; 
    for(j = 0; j <n_us; j++) 
        for(k = 0; k < 4; k++); 

//        for(k = 0; k < 1; k++); 
} 

//写指令到 LCD 模块 
void transfer_command_lcd(uint8_t data1) 
{ 
    uint8_t i; 
    LCD_CS_L; 
    LCD_RS_L; 
    for(i = 0; i < 8; i++) 
    { 
        LCD_SCK_L; 
        LCD_delay_us(10); //加少量延时  mmmm 
        if(data1 & 0x80) LCD_SDA_H; 
        else LCD_SDA_L; 
        LCD_SCK_H; 
        LCD_delay_us(10); //加少量延时  mmm
        data1 = data1 << 1; 
    } 
    LCD_CS_H; 
} 

//写数据到 LCD 模块 
void transfer_data_lcd(int data1) 
{ 
    uint8_t i;
    
    LCD_CS_L; 
    LCD_RS_H; 
    for(i = 0; i < 8; i++) 
    { 
         LCD_SCK_L; 
         LCD_delay_us(10); //加少量延时  mmmm 
        
         if(data1 & 0x80) LCD_SDA_H; 
         else LCD_SDA_L; 
         LCD_SCK_H;
         LCD_delay_us(10); //加少量延时  mmmm 
         
         data1 = data1 << 1; 
     } 
     LCD_CS_H; 
} 

//LCD 模块初始化 
void initial_lcd(void) 
{ 
    LCD_PORT_init();
	//SysCtlDelay(100 * ( 16000000 / 3000));   // 延时>60ms,等待TM1638上电完成    
    LCD_RST_L; //低电平复位 
    LCD_delay(100); 
    LCD_RST_H; //复位完毕 
    LCD_delay(100); 
    transfer_command_lcd(0xe2); //软复位 
    LCD_delay(5); 
    transfer_command_lcd(0x2c); //升压步聚 1 
    LCD_delay(50); 
    transfer_command_lcd(0x2e); //升压步聚 2 
    LCD_delay(50); 
    transfer_command_lcd(0x2f); //升压步聚 3 
    LCD_delay(5); 
    transfer_command_lcd(0x23); //粗调对比度，可设置范围 0x20～0x27 
    transfer_command_lcd(0x81); //微调对比度 
    transfer_command_lcd(0x28); //微调对比度的值，可设置范围 0x00～0x3f 
    transfer_command_lcd(0xa2); //1/9 偏压比（bias） 
    transfer_command_lcd(0xc8); //行扫描顺序：从上到下 
    transfer_command_lcd(0xa0); //列扫描顺序：从左到右 
    transfer_command_lcd(0x40); //起始行：第一行开始 
    transfer_command_lcd(0xaf); //开显示 
} 

void lcd_address(uint16_t page,uint16_t column) 
{ 
    column = column - 0x01; 
    transfer_command_lcd(0xb0 + page - 1); //设置页地址，每 8 行为一页，全屏共 64 行，被分成 8 页 
    transfer_command_lcd(0x10 + (column >> 4 & 0x0f)); //设置列地址的高 4 位 
    transfer_command_lcd(column & 0x0f); //设置列地址的低 4 位 
} 

//全屏清屏 
void clear_screen(void) 
{ 
    uint8_t i, j; 
 
    for(i = 0; i < 9; i++) 
    { 
         transfer_command_lcd(0xb0 + i); 
         transfer_command_lcd(0x10); 
         transfer_command_lcd(0x00); 
         for(j = 0; j < 132; j++) 
         { 
             transfer_data_lcd(0x00); 
         } 
    } 
} 

//显示 128x64 点阵图像 
void display_128x64(uint8_t *dp, uint8_t inverse) 
{ 
    uint8_t i, j, disp_data; 
 
    for(j = 0; j < 8; j++) 
    { 
        lcd_address(j + 1, 1); 
        for (i = 0; i < 128; i++) 
        { 
            disp_data = *dp;
            if(inverse) disp_data = ~disp_data;
            transfer_data_lcd(disp_data); //写数据到 LCD,每写完一个 8 位的数据后列地址自动加 1 
            dp++; 
        } 
    } 
} 

//显示 16x16 点阵图像、汉字、生僻字或 16x16 点阵的其他图标 
void display_graphic_16x16(uint8_t page, uint8_t column, uint8_t *dp, uint8_t inverse) 
{ 
    uint8_t i, j, disp_data; 
    for(j = 0; j < 2;j++) 
    { 
        lcd_address(page + j, column); 
        for (i = 0; i < 16; i++) 
        { 
            disp_data = *dp;
            if(inverse) disp_data = ~disp_data;            
            transfer_data_lcd(disp_data); //写数据到 LCD,每写完一个 8 位的数据后列地址自动加 1 
            dp++; 
        } 
    } 
} 

//显示 8x16 点阵图像、ASCII, 或 8x16 点阵的自造字符、其他图标 
void display_graphic_8x16(uint8_t page, uint8_t column, uint8_t *dp, uint8_t inverse) 
{ 
    uint8_t i, j, disp_data; 
    for(j = 0; j < 2; j++) 
    { 
         lcd_address(page + j,column); 
         for (i = 0; i < 8; i++) 
         { 
            disp_data = *dp;
            if(inverse) disp_data = ~disp_data;
             transfer_data_lcd(disp_data); //写数据到 LCD,每写完一个 8 位的数据后列地址自动加 1 
             dp++; 
         } 
    } 
} 

// 显示 5x8 点阵图像、ASCII, 或 5x8 点阵的自造字符、其他图标 
void display_graphic_5x8(uint8_t page, uint8_t column, uint8_t *dp, uint8_t inverse)
{
    uint8_t i, disp_data;
    
    lcd_address(page, column);
    for(i = 0; i < 6; i++)
    {
        disp_data = *dp;
        if(inverse) disp_data = ~disp_data;
        transfer_data_lcd(disp_data);
        dp++;
    }
}

//送指令到晶联讯字库 IC 
void send_command_to_ROM( uint8_t datu ) 
{
    uint8_t i; 
    
    for(i = 0; i < 8; i++ ) 
    { 
         LCD_ROM_SCK_L; 
         LCD_delay_us(10); 
         if(datu & 0x80) LCD_ROM_IN_H; 
         else LCD_ROM_IN_L; 
         datu = datu << 1; 
         LCD_ROM_SCK_H; 
         LCD_delay_us(10); 
    } 
} 

//从晶联讯字库 IC 中取汉字或字符数据（1 个字节） 
uint8_t get_data_from_ROM(void) 
{ 
    uint8_t i; 
    uint8_t ret_data = 0; 

    for(i = 0; i < 8; i++) 
    { 
         LCD_ROM_SCK_L; 
         //delay_us(1); 
         ret_data=ret_data << 1; 
         if( LCD_ROM_OUT )     
             ret_data = ret_data + 1; 
         else 
             ret_data = ret_data + 0; 
         LCD_ROM_SCK_H; 
         //delay_us(1); 
     } 
     return(ret_data); 
} 

//从指定地址读出数据写到液晶屏指定（page,column)座标中 
void get_and_write_16x16(uint32_t  fontaddr,uint8_t page,uint8_t column, uint8_t inverse) 
{ 
    uint8_t i, j, disp_data; 
    LCD_ROM_CS_L; 
    send_command_to_ROM(0x03); 
    send_command_to_ROM((fontaddr&0xff0000)>>16); //地址的高 8 位,共 24 位 
    send_command_to_ROM((fontaddr&0xff00)>>8); //地址的中 8 位,共 24 位 
    send_command_to_ROM(fontaddr&0xff); //地址的低 8 位,共 24 位 
    for(j=0;j<2;j++) 
    { 
        lcd_address(page+j,column); 
        for(i=0; i<16; i++ ) 
        { 
            disp_data=get_data_from_ROM();
            if(inverse) disp_data= ~disp_data;    // meng            
            transfer_data_lcd(disp_data); //写数据到 LCD,每写完 1 字节的数据后列地址自动加 1 
        } 
    } 
    LCD_ROM_CS_H; 
} 

//从指定地址读出数据写到液晶屏指定（page,column)座标中 
void get_and_write_8x16(uint32_t  fontaddr, uint8_t page, uint8_t column, uint8_t inverse)
{ 
    uint8_t i,j,disp_data; 
 
    LCD_ROM_CS_L; 
    send_command_to_ROM(0x03); 
    send_command_to_ROM((fontaddr & 0xff0000) >> 16); //地址的高 8 位,共 24 位 
    send_command_to_ROM((fontaddr & 0xff00) >> 8); //地址的中 8 位,共 24 位 
    send_command_to_ROM(fontaddr & 0xff); //地址的低 8 位,共 24 位 
    for(j = 0; j < 2; j++)
    { 
        lcd_address(page + j,column); 
        for(i = 0; i < 8; i++ ) 
        { 
            disp_data = get_data_from_ROM(); 
            if(inverse) disp_data= ~disp_data;    // meng            
            transfer_data_lcd(disp_data); //写数据到 LCD,每写完 1 字节的数据后列地址自动加 1 
        } 
    } 
    LCD_ROM_CS_H; 
} 

//从指定地址读出数据写到液晶屏指定（page,column)座标中 
void get_and_write_5x8(uint32_t  fontaddr, uint8_t page, uint8_t column, uint8_t inverse) 
{ 
    uint8_t i, disp_data; 
    LCD_ROM_CS_L; 
    send_command_to_ROM(0x03); 
    send_command_to_ROM((fontaddr & 0xff0000) >> 16); //地址的高 8 位,共 24 位 
    send_command_to_ROM((fontaddr & 0xff00) >> 8); //地址的中 8 位,共 24 位 
    send_command_to_ROM(fontaddr & 0xff); //地址的低 8 位,共 24 位 
    lcd_address(page,column); 
    for(i = 0; i < 5; i++ ) 
    { 
         disp_data = get_data_from_ROM(); 
         if(inverse) disp_data= ~disp_data;    // meng                   
         transfer_data_lcd(disp_data); //写数据到 LCD,每写完 1 字节的数据后列地址自动加 1 
    } 
    LCD_ROM_CS_H; 
} 

// 显示ROM字库中 16x16 点阵图像、汉字或 8x16 点阵的字符、其他图标 
void display_GB2312_string(uint8_t page, uint8_t column, uint8_t *text, uint8_t inverse)
{ 
    uint8_t i = 0; 
    uint32_t  fontaddr = 0; 

    while((text[i] > 0x00)) 
    { 
        if(((text[i] >= 0xb0) && (text[i] <= 0xf7)) && (text[i + 1] >= 0xa1)) 
        { 
            //国标简体（GB2312）汉字在晶联讯字库 IC 中的地址由以下公式来计算： 
            //Address = ((MSB - 0xB0) * 94 + (LSB - 0xA1)+ 846)*32+ BaseAdd;BaseAdd=0 
            //由于担心 8 位单片机有乘法溢出问题，所以分三部取地址 
            fontaddr = (text[i] - 0xb0) * 94; 
            fontaddr += (text[i + 1] - 0xa1) + 846; 
            fontaddr = (uint32_t )(fontaddr * 32); 
            get_and_write_16x16(fontaddr, page, column, inverse); //从指定地址读出数据写到液晶屏指定（page,column)座标中 
            i += 2; 
            column += 16; 
        } 
        else if(((text[i] >= 0xa1) && (text[i] <= 0xa3)) && (text[i+1] >= 0xa1)) 
        { 
            //国标简体（GB2312）15x16 点的字符在晶联讯字库 IC 中的地址由以下公式来计算： 
            //Address = ((MSB - 0xa1) * 94 + (LSB - 0xA1))*32+ BaseAdd;BaseAdd=0 
            //由于担心 8 位单片机有乘法溢出问题，所以分三部取地址 
            fontaddr = (text[i] - 0xa1) * 94; 
            fontaddr += (text[i + 1] - 0xa1); 
            fontaddr = (uint32_t)(fontaddr * 32); 
 
            get_and_write_16x16(fontaddr, page, column, inverse); //从指定地址读出数据写到液晶屏指定（page,column)座标中 
            i += 2; 
            column += 16; 
        } 
        else if((text[i] >= 0x20) && (text[i] <= 0x7e))
        { 
            fontaddr = (text[i] - 0x20); 
            fontaddr = (uint32_t)(fontaddr * 16);   
            fontaddr = (uint32_t)(fontaddr + 0x3cf80);  
            get_and_write_8x16(fontaddr, page, column, inverse); //从指定地址读出数据写到液晶屏指定（page,column)座标中 
            i += 1; 
            column += 8; 
        } 
        else 
            i++; 
    }  
}  

// 显示ROM字库中 5x8 点阵图像、字符 
void display_string_5x8(uint8_t page,uint8_t column,uint8_t *text, uint8_t inverse) 
{ 
    uint8_t i= 0; 
    uint32_t  fontaddr = 0; 

    while((text[i] > 0x00)) 
    { 
 
        if((text[i] >= 0x20) &&(text[i] <= 0x7e)) 
        { 
            fontaddr = (text[i] - 0x20); 
            fontaddr = (uint32_t)(fontaddr * 8); 
            fontaddr = (uint32_t)(fontaddr + 0x3bfc0); 
            get_and_write_5x8(fontaddr, page, column, inverse); //从指定地址读出数据写到液晶屏指定（page,column)座标中 
            i += 1; 
            column += 6; 
        } 
        else 
            i++; 
   } 
} 

