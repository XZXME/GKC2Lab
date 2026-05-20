# Receive 分支创建指南

## 概述

`receive` 分支实现 FM 接收端功能。基于 `main` 分支模板创建，模板已提供完整的硬件初始化和计时框架，只需添加接收端特定逻辑。

## 前置条件

- `main` 分支的 `DevicesInit()` 已初始化：GPIO(PK4/PK5/PM0)、I2C0、ADC、PWM、SysTick
- `SysTick_Handler()` 每 40ms/100ms/1s/3s 设置标志位
- 公共外设库已可用：ADC、PWM、JLX12864(LCD)、TM1638(键盘+LED)、LM75BD(温度传感器)

## 操作步骤

### 1. 创建分支

```bash
git checkout main
git checkout -b receive
```

### 2. 编写 receive 版 `main.c`

从模板 `main.c` 出发，按需添加以下内容：

**2a. 新增头文件：**
```c
#include <string.h>
#include "driverlib/uart.h"      // UART 接收
#include "tm1638.h"             // TM1638 键盘/LED 显示
```

**2b. 新增全局变量：**
```c
// UART 接收相关
char g_uart_rx_buf[64];
volatile uint8_t g_uart_rx_ready;

// 显示相关
uint8_t digit[8] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
uint8_t pnt = 0x00;
uint8_t led[8] = {0};
```

**2c. `DevicesInit()` 中新增初始化调用：**
```c
void DevicesInit(void)
{
    // ... 模板原有初始化 ...
    UARTReceiveInit();   // 接收端 UART 初始化
    // 如需 TM1638/LCD 显示，添加：
    // TM1638_Init();
    // initial_lcd();
    // clear_screen();
}
```

**2d. `main()` 循环中添加业务逻辑：**
```c
while (1) {
    if (clock40ms_flag) {
        clock40ms_flag = 0;
        // 高频轮询：UART 接收检查、GPIO 采样
    }
    if (clock100ms_flag) {
        clock100ms_flag = 0;
        // 中频任务
    }
    if (clock1s_flag) {
        clock1s_flag = 0;
        // 更新 LCD/TM1638 显示
    }
    if (clock3s_flag) {
        clock3s_flag = 0;
        // 读取温度、慢速周期处理
    }
}
```

**2e. 添加接收端外设初始化函数：**
```c
void UARTReceiveInit(void)
{
    // 使能接收 UART 外设和对应 GPIO
    // 配置波特率、数据位、停止位
    // 使能接收中断
}
```

### 3. 修改 `A200TM4.uvprojx`

编辑项目文件，在 Source Group 1 中添加接收端源文件。

找到 LM75BD.c 的 File 块（约第 416 行），在其 `</File>` 后添加：
```xml
<File>
  <FileName>your_receive_file.c</FileName>
  <FileType>1</FileType>
  <FilePath>.\your_receive_file.c</FilePath>
</File>
```

确认已有 `main.c` 引用（非 `exp5.c`）：
```xml
<FileName>main.c</FileName>
<FilePath>.\main.c</FilePath>
```

### 4. 添加接收端源文件

创建接收端专用 `.c/.h` 文件并加入版本管理。

### 5. 提交

```bash
git add main.c A200TM4.uvprojx your_new_files.c your_new_files.h
git commit -m "feat: add receive-specific implementation"
```

### 6. 验证

- 在 Keil uVision 中打开 `A200TM4.uvprojx`
- 确认 Source Group 1 包含 `main.c` 和你的接收端文件，**不含 `uifunction.c`**（那是 transmit 专用）
- 编译项目，修复错误

## 注意事项

### 引脚分配（避免冲突）

| 功能 | Transmit 分支 | Receive 分支可用 |
|------|-------------|----------------|
| UART4 (FM模块) | PA2(U4RX), PA3(U4TX) | 避免使用，或重新初始化为接收用途 |
| PWM 输出 | PG0 | 可用其他PWM引脚 |
| I2C0 | PB2, PB3 | 与模板共享，可直接使用 |
| TM1638 | PK4(STB), PK5(DIO), PM0(CLK) | 与模板共享 |

### 外设冲突

- UART4 在 transmit 版本中用于 FM 模块控制(38400波特率)，receive 版本如需使用 UART，可选用其他 UART 模块(UART0-UART3, UART5-UART7)或重新配置 UART4
- PWM 模块在 transmit 版本中用于频率输出，receive 版本可根据需要重新配置

### 内存

- TM4C1294NCPDT 有 256KB SRAM，4KB EEPROM
- 添加复杂信号处理时注意栈和堆的使用

### 中断优先级

- 模板中 SysTick 优先级为 `0xe0`（最低）
- 时间敏感的接收中断应设置更高优先级（数值更小）

## 建议的接收端模块

| 文件 | 用途 |
|------|------|
| `UART_Receive.c/h` | UART 接收缓冲管理（中断方式） |
| `IR_Receive.c/h` | 红外遥控解码 |
| `Signal_Process.c/h` | 信号处理算法 |
| `Display_Receive.c/h` | LCD 显示接收状态 |

## 测试清单

- [ ] 分支从 `main` 创建
- [ ] `main.c` 替换为 receive 版本
- [ ] 模板的 `DevicesInit()` 保持不变
- [ ] 新增源文件已加入 git 跟踪
- [ ] `A200TM4.uvprojx` 正确引用所有源文件
- [ ] 项目编译通过
- [ ] `uifunction.c` 不在 Source Group 中
- [ ] Git 历史清晰（从 main 分支线性派生）
