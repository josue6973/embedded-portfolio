/*
 * hc595.c
 *
 *  Created on: 29 nov 2026
 *      Author: josue
 */

#include "hc595.h"

/* Registros del STM32L476RG (RM0351) */
#define RCC_AHB2ENR     (*(volatile uint32_t *)(0x40021000UL + 0x4CUL))
#define GPIOA_MODER     (*(volatile uint32_t *)(0x48000000UL + 0x00UL))
#define GPIOA_BSRR      (*(volatile uint32_t *)(0x48000000UL + 0x18UL))

/* Macros privadas para controlar cada línea de forma atómica */
#define SHCP_HIGH()     (GPIOA_BSRR = (1UL << 5))
#define SHCP_LOW()      (GPIOA_BSRR = (1UL << 21))

#define STCP_HIGH()     (GPIOA_BSRR = (1UL << 6))
#define STCP_LOW()      (GPIOA_BSRR = (1UL << 22))

#define DS_HIGH()       (GPIOA_BSRR = (1UL << 7))
#define DS_LOW()        (GPIOA_BSRR = (1UL << 23))

void hc595_init(void)
{
    /* 1. Habilitar reloj de GPIOA en bus AHB2 */
    RCC_AHB2ENR |= (1UL << 0);

    /* 2. Limpiar bits de modo para PA5 [11:10], PA6 [13:12] y PA7 [15:14] */
    GPIOA_MODER &= ~((3UL << 10) | (3UL << 12) | (3UL << 14));

    /* 3. Configurar PA5, PA6 y PA7 como salidas digitales (01) */
    GPIOA_MODER |=  ((1UL << 10) | (1UL << 12) | (1UL << 14));

    /* 4. Asegurar estado inicial en bajo para reloj y latch */
    SHCP_LOW();
    STCP_LOW();
    DS_LOW();
}

void hc595_write_byte(uint8_t data)
{
    /* Asegurar latch en bajo mientras desplazamos los 8 bits */
    STCP_LOW();

    /* Enviar 8 bits, empezando por el bit más significativo (bit 7 -> bit 0) */
    for (int8_t bit = 7; bit >= 0; bit--) {
        SHCP_LOW();

        /* Extraer el bit actual usando máscara (1U << bit) */
        if ((data & (1U << (uint8_t)bit)) != 0U) {
            DS_HIGH();
        } else {
            DS_LOW();
        }

        /* Flanco de subida en SHCP: el 74HC595 captura el bit de DS */
        SHCP_HIGH();
    }

    /* Flanco de subida en STCP: el 74HC595 copia los 8 bits a las salidas Q0-Q7 */
    STCP_HIGH();
    STCP_LOW();
}
