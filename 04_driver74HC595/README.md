# 04 — Bare-metal driver for the 74HC595 shift register

Drive 8 LEDs with only 3 pins of the STM32 Nucleo-L476RG. The driver
(`Sources/hc595.c`, `Inc/hc595.h`) is bare-metal: it writes the RCC and
GPIO registers directly (RM0351), no HAL in the application code.

## What it does

- `hc595_init()` — enables the GPIOA clock (`RCC_AHB2ENR`) and configures
  PA5, PA6 and PA7 as push-pull outputs.
- `hc595_write_byte(uint8_t data)` — shifts out one byte, **MSB first**:
  for each bit, set DS, pulse SHCP high (the 74HC595 captures DS on the
  rising edge), then pulse STCP high to latch the 8 bits to Q0–Q7.
- `main.c` — binary counter: writes 0, 1, 2, … 255 to the 8 LEDs in a
  loop, so every LED is exercised and a dead Qn output shows up at once.

## Wiring

| 74HC595 pin | Signal | Nucleo-L476RG |
|---|---|---|
| 14 — DS (serial data) | DS | PA7 |
| 11 — SHCP (shift clock) | SHCP | PA5 |
| 12 — STCP (latch clock) | STCP | PA6 |
| 13 — OE (output enable, active low) | OE | GND (outputs always enabled) |
| 10 — MR (master reset, active low) | MR | 3V3 (never reset) |
| 16 — VCC | VCC | 3V3 |
| 8 — GND | GND | GND |
| 15, 1–7 — Q0–Q7 | LEDs | 8 LEDs, each with a 330 Ω resistor to GND |

Note: PA5 is also the on-board LED LD2, so LD2 flickers with the shift
clock — that is expected, it is the same pin doing the work.

## Demo

[STM32 Nucleo L476RG - Driver 74HC595 (YouTube)](https://youtu.be/HXtUvZ7lHMo?si=_D_Z0N9rQbgwK0ES) — binary counter 0–255 on 8 LEDs.

## Memory usage

Measured with `arm-none-eabi-size Debug/04_driver_74HC595.elf`:

```
text  data  bss  dec   hex  filename
 928     0 1568 2496   9c0  Debug/04_driver_74HC595.elf
```

- Flash used (text + data): **928 bytes**, 0.09% of the 1 MB flash.
- RAM used (data + bss): **1,568 bytes** — 28 bytes of real variables
  (`.bss`) plus 1,536 bytes reserved by the linker script for stack
  (1,024) and heap (512).

## Build

Open this folder in STM32CubeIDE, build, and flash to the Nucleo-L476RG
over ST-Link. Build outputs land in `Debug/` and are not tracked (see the
root [`.gitignore`](../.gitignore)).

## Quick test

Write `0x01`, `0x80` and `0xAA` in turn: `0x01` lights only Q0,
`0x80` only Q7 (if they are swapped, the loop is sending LSB first),
and `0xAA` confirms the latch.
