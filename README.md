# Embedded Systems Portfolio

Bare-metal firmware projects on the STM32 Nucleo-L476RG (ARM Cortex-M4)
and the ESP32 DevKit v1, built as part of my training in mechatronics
engineering. Every STM32 driver here is written at register level — no HAL
in the application code — so the hardware behaviour is explicit and
explainable in an interview.

**Rule of this repo:** nothing counts as done without compiled code, a
working demo on the board, and a commit.

## Hardware

- Boards: STM32 Nucleo-L476RG (STM32L476RG, Cortex-M4); ESP32 DevKit v1 (DFT_FFT generator)
- IDE: STM32CubeIDE (CubeIDE project files included per STM32 project); ESP-IDF for the ESP32 generator
- Language: C (C11), compiled with `-Wall -Wextra -Werror` where applicable
- Static analysis: `cppcheck --enable=all --std=c11`

## Projects

| # | Project | What it does | Status |
|---|---------|--------------|--------|
| 01 | [`01_baremetal_gpio_led`](01_baremetal_gpio_led) | Blinks the on-board LED LD2 (PA5) by writing directly to `RCC_AHB2ENR`, `GPIOA_MODER` and `GPIOA_BSRR` (RM0351). No HAL, no libraries — the first proof that the toolchain, the board and the register map all work. | Done — 21 Nov 2026 (`2ceb340`) |
| 02 | [`02_baremetal_gpio_button`](02_baremetal_gpio_button) | Reads the user button B1 (PC13) by polling `GPIOC_IDR` and drives LD2 (PA5) from it. Same register-level style as 01, now with an input: clock enable for GPIOA and GPIOC, MODER setup, and a polled read loop. | Done — 22 Nov 2026 (`ea31e5f`) |
| 03 | [`03_cortexm_hardfault_debug`](03_cortexm_hardfault_debug) | Deliberately triggers a bus fault and diagnoses it from the Cortex-M4 System Control Block: `SCB_CFSR`, `SCB_HFSR` and `SCB_BFAR`. Includes a `cppcheck.txt` report. The point is not the crash — it is reading the fault registers and explaining exactly why it happened. | Done — 23 Nov 2026 (`9d16203`) |
| 04 | [`04_driver74HC595`](04_driver74HC595) | Bare-metal driver for the 74HC595 shift register (`hc595_init` / `hc595_write_byte`). Three Nucleo pins — PA5 = SHCP, PA6 = STCP, PA7 = DS — drive 8 LEDs: the demo counts in binary from 0 to 255 on Q0–Q7, MSB first, latched with STCP. | Done — 30 Nov 2026 (`dadba5f`) |
| 05 | [`DFT_FFT`](DFT_FFT) | Dual-MCU DSP system: the ESP32 generates sine/triangle/square by DDS (20 kHz timer, 8-bit DAC on GPIO 25, Wi-Fi SoftAP web control) and the STM32 samples it on ADC1 PA0 at 2 kHz and computes a 128-point DFT on the Cortex-M4 FPU, streamed over USART2 at 115200 bps for Teleplot. | Done — 4 Dec 2026 (`687c8b3`) |

## Demo

- **04 — 74HC595 driver:** [STM32 Nucleo L476RG - Driver 74HC595 (YouTube)](https://youtu.be/HXtUvZ7lHMo?si=_D_Z0N9rQbgwK0ES) — binary counter 0–255 on 8 LEDs.
- **DFT_FFT — Waveform generator & DFT analyzer:** [Distributed Arbitrary Waveform Generator & Bare-Metal DFT Spectrum Analyzer (YouTube)](https://youtu.be/Y_kIqlcG4-w) — ESP32 web control with live time- and frequency-domain plots from the STM32 in Teleplot.

## How to build

1. Open the project folder in STM32CubeIDE.
2. Build the project (the `.cproject` / `.project` files are included).
3. Flash to the Nucleo-L476RG over ST-Link and watch the demo on the board.

For `DFT_FFT`, see its [README](DFT_FFT/README.md): the ESP32 generator builds with ESP-IDF, the STM32 analyzer builds as a CubeIDE CMake project.

Build outputs (`Debug/`, `*.elf`, `*.map`, `*.o`) are not tracked — see
[`.gitignore`](.gitignore).

## Author

**Josué Godínez Pérez**, mechatronics engineering student.

- GitHub: [@josue6973](https://github.com/josue6973)
- LinkedIn: [Josué Godínez Pérez](https://www.linkedin.com/in/josue-godinez-perez-9a1927319)
