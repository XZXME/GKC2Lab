# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Embedded C project for the TI TM4C1294NCPDT (Cortex-M4) microcontroller. University lab from SJTU EE department. An FM receiver system: measures input frequency pulses, decodes to temperature, and controls an FM transmitter via UART AT commands. Built with Keil MDK (uVision v5) using the ARMCC toolchain and TivaWare Peripheral Driver Library v2.1.4.178.

## Build & Flash

- **Project file:** `A200TM4.uvprojx` (open in Keil uVision 5)
- **Build output:** `Objects/exp4.axf` (ELF), `Objects/exp4.hex` (Intel HEX)
- **Preprocessor define:** `PART_TM4C1294NCPDT` (set in project options)
- **Toolchain:** ARMCC V5.06 update 7
- **Flash/debug:** Keil built-in debugger via ULINK2 (CMSIS-DAP)
- The `driverlib/Makefile` is independent — it builds `driverlib/gcc/libdriver.a` for GCC toolchains. Not used for the main project.

## Architecture

**No RTOS.** Single main-loop polling model described in `main.c:91-116`.

**Peripherals and pin assignments:**

| Peripheral | Pins | Purpose |
| --- | --- | --- |
| Timer0-A (capture) | PL4 | Measure incoming frequency pulses |
| Timer1-A (periodic, 1Hz) | internal | Triggers frequency readout in ISR |
| UART4 | PA2(RX), PA3(TX) | FM module AT commands at 38400 baud |
| Systick (50Hz) | internal | Display refresh, key scan, software clocks |
| TM1638 | PK4(STB), PK5(DIO), PM0(CLK) | 8-digit LED + 8-LED + 8-key keyboard |
| JLX12864 LCD | PB4(CS), PB5(SCK), PE4(SDA), PK0(RST), PK1(RS), PK2(ROM_IN), PC4(ROM_CS), PC5(ROM_SCK), PC6(ROM_OUT) | 128x64 graphical LCD with Chinese font ROM |
| ADC0 (SS3, CH2) | PE1 | Analog input, PIOSC clock, 64x oversampling |
| PWM0 (Gen2, Out4) | PG0 | Variable-frequency 50% duty square wave output |
| I2C (LM75BD) | — | Temperature sensor |

**Pin headers used:** PK4, PK5, PM0 (TM1638), PB4, PB5, PE4, PK0, PK1, PK2, PC4, PC5, PC6 (LCD), PL4 (frequency input), PE1 (ADC), PG0 (PWM), PA2, PA3 (UART4), PF1 (test pin).

**Key application sources (project root):**

| File | Role |
| --- | --- |
| `main.c` | Entry point, `DevicesInit()`, `SysTick_Handler`, `TIMER1A_Handler`, main loop |
| `uifunction.c` | UI state machine (4 pages, key navigation, frequency editing, FM AT command dispatch) |
| `tm1638.c` | Bit-banged TM1638 LED+keyboard driver |
| `JLX12864.c` | SPI-based 128x64 LCD driver with Chinese font ROM |
| `ADC.c` | ADC0 wrapper (init + single-sample read with 64x oversampling) |
| `PWM.c` | PWM0 wrapper (init, start at frequency, stop) |
| `LM75BD.c` | LM75B I2C temperature sensor driver |

**UI state machine (`uifunction.c`):**

- State 0: Home (temperature from frequency, "settings" entry)
- State 1: Settings selected (ENTER → freq edit; 10s timeout → home)
- States 101-108: Frequency digit editing (hundreds/tens/ones/tenths + cancel/confirm)
- State 200: "Frequency out of range" (auto-return on 2s/10s timeout)
- State 300: "Settings success" (auto-return on 2s/10s timeout)
- Key codes: INC=2, UP=4, ENTER=5, DOWN=6, DEC=8

**Frequency-to-temperature formula:** `T(0.1°C) = (f - 300) * 100 / 925`, valid for f ≥ 300 Hz.

**TivaWare driverlib:** Located in `driverlib/`. Project links the prebuilt `driverlib/rvmdk/driverlib.lib` (ARMCC format). The `inc/` directory holds hardware register definitions.

## Branching Convention

`main` is a generic template branch with common peripherals and driverlib. Feature branches (e.g., `receive`) fork from `main` and add domain-specific logic in `main.c` and `uifunction.c`. Docs remain on feature branches unless relevant to all.
