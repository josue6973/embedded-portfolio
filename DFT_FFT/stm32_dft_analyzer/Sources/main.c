#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "stm32l476xx.h"

/* =========================================================================
 * Analizador de Espectro DFT Bare-Metal - STM32 Nucleo-L476RG (MB1136)
 * Basado en RM0351 (STM32L476xx) y UM1724 (Nucleo-64)
 *
 * Pinout:
 * - PA0 (Arduino A0) : Entrada Analógica (ADC1_IN5) <- GPIO 25 (DAC1) ESP32
 * - PA2 (ST-LINK TX) : USART2_TX @ 115200 bps -> USB Virtual COM Port
 * - PA5 (Arduino D13): LED Verde de Usuario (LD2) -> Indicador de actividad
 * ========================================================================= */

#define N               128         // Muestras (Resolución = 2000 / 128 = 15.625 Hz)
#define FS_HZ           2000.0f     // Frecuencia de muestreo: 2 kHz
#define SYSCLK_HZ       16000000UL  // Reloj MSI configurado a 16 MHz
#define BAUDRATE        115200UL
#define PI_F            3.14159265358979323846f

// 0 = Teleplot (>Variable:Valor) | 1 = Monitor Serie en texto
#define MODO_MONITOR_SERIE  0

static float muestras[N];
static float amplitud[N / 2];
static volatile uint8_t sample_ready = 0;

/* --- Ejecutado por startup_stm32l476rgtx.s ANTES de main() --- */
void SystemInit(void) {
    /* Habilitar FPU por hardware (CP10 y CP11) antes de cualquier instrucción float
     * Ref: Definitive Guide to ARM Cortex-M3/M4, Cap. 13 (SCB->CPACR) */
    SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));
    __DSB();
    __ISB();
}

/* --- Interrupción SysTick cada 500 us (2000 Hz) --- */
void SysTick_Handler(void) {
    sample_ready = 1;
}

/* --- 1. Configurar Reloj del Sistema: MSI a 16 MHz (RM0351 Sec. 6.2.3) --- */
static void clock_init_16mhz(void) {
    /* Asegurar que MSI esté encendido y listo */
    RCC->CR |= RCC_CR_MSION;
    while ((RCC->CR & RCC_CR_MSIRDY) == 0U) {}

    /* Seleccionar rango 8 (16 MHz) y activar MSIRGSEL para usar RCC->CR */
    uint32_t cr = RCC->CR;
    cr &= ~RCC_CR_MSIRANGE;
    cr |= (8UL << RCC_CR_MSIRANGE_Pos) | RCC_CR_MSIRGSEL;
    RCC->CR = cr;
    while ((RCC->CR & RCC_CR_MSIRDY) == 0U) {}

    /* Seleccionar MSI como reloj del sistema (SW = 00) y prescalers AHB/APB1 = 1 */
    RCC->CFGR &= ~(RCC_CFGR_SW | RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_MSI) {}
}

/* --- 2. Configurar LED LD2 en PA5 para diagnóstico visual (UM1724 Sec. 7.6) --- */
static void led_init(void) {
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    GPIOA->MODER &= ~(3UL << (5U * 2U));
    GPIOA->MODER |=  (1UL << (5U * 2U)); // PA5 salida digital push-pull
}

static void led_toggle(void) {
    GPIOA->ODR ^= (1UL << 5U);
}

/* --- 3. Configurar USART2 en PA2 (AF7) @ 115200 bps (RM0351 Cap. 40 / UM1724 Sec. 7.10) --- */
static void usart2_init(void) {
    RCC->AHB2ENR  |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;

    /* PA2 (TX) y PA3 (RX) en Función Alternativa AF7 */
    GPIOA->MODER   &= ~((3UL << (2U * 2U)) | (3UL << (3U * 2U)));
    GPIOA->MODER   |=  ((2UL << (2U * 2U)) | (2UL << (3U * 2U)));
    GPIOA->OSPEEDR |=  ((3UL << (2U * 2U)) | (3UL << (3U * 2U)));
    GPIOA->AFR[0]  &= ~((0xFUL << (2U * 4U)) | (0xFUL << (3U * 4U)));
    GPIOA->AFR[0]  |=  ((7UL << (2U * 4U)) | (7UL << (3U * 4U)));

    /* Deshabilitar USART2 antes de configurar (UE = 0) */
    USART2->CR1 = 0U;
    USART2->CR2 = 0U;
    USART2->CR3 = 0U;

    /* OVER8 = 0 -> BRR = f_CK / BaudRate = 16,000,000 / 115200 = 138.88 -> 139 */
    USART2->BRR = (SYSCLK_HZ + (BAUDRATE / 2U)) / BAUDRATE;

    /* Habilitar transmisor (TE) y periférico (UE) */
    USART2->CR1 = USART_CR1_TE | USART_CR1_UE;
}

static void uart_send_char(char c) {
    while ((USART2->ISR & USART_ISR_TXE) == 0U) {}
    USART2->TDR = (uint8_t)c;
}

static void uart_send_str(const char *s) {
    while (*s != '\0') {
        uart_send_char(*s++);
    }
}

/* --- 4. Configurar ADC1 en PA0 (Canal 5, 12 bits) (RM0351 Cap. 18) --- */
static void adc1_init(void) {
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_ADCEN;

    /* Seleccionar SYSCLK (16 MHz) como fuente de reloj del ADC en RCC->CCIPR */
    RCC->CCIPR &= ~RCC_CCIPR_ADCSEL;
    RCC->CCIPR |=  (3UL << RCC_CCIPR_ADCSEL_Pos);

    /* PA0 en modo analógico (MODER = 11) + cerrar switch analógico (ASCR = 1) */
    GPIOA->MODER &= ~(3UL << (0U * 2U));
    GPIOA->MODER |=  (3UL << (0U * 2U));
    GPIOA->PUPDR &= ~(3UL << (0U * 2U));
    GPIOA->ASCR  |= GPIO_ASCR_ASC0;

    /* Reloj síncrono HCLK/1 para ADC123 */
    ADC123_COMMON->CCR &= ~ADC_CCR_CKMODE;
    ADC123_COMMON->CCR |=  (1UL << ADC_CCR_CKMODE_Pos);

    /* Salir de Deep-Power-Down y encender regulador de voltaje interno */
    ADC1->CR &= ~ADC_CR_DEEPPWD;
    ADC1->CR |=  ADC_CR_ADVREGEN;
    for (volatile uint32_t i = 0; i < 4000U; i++) {} // > 20 us estabilización

    /* Calibración single-ended */
    ADC1->CR &= ~ADC_CR_ADCALDIF;
    ADC1->CR |=  ADC_CR_ADCAL;
    while ((ADC1->CR & ADC_CR_ADCAL) != 0U) {}

    /* Habilitar ADC1 */
    ADC1->ISR |= ADC_ISR_ADRDY;
    ADC1->CR  |= ADC_CR_ADEN;
    while ((ADC1->ISR & ADC_ISR_ADRDY) == 0U) {}

    /* Secuencia de 1 conversión en Canal 5 (PA0), tiempo muestreo 47.5 ciclos */
    ADC1->SQR1   = (5UL << ADC_SQR1_SQ1_Pos);
    ADC1->SMPR1 &= ~(7UL << ADC_SMPR1_SMP5_Pos);
    ADC1->SMPR1 |=  (4UL << ADC_SMPR1_SMP5_Pos);
}

static uint16_t adc1_read(void) {
    ADC1->CR |= ADC_CR_ADSTART;
    while ((ADC1->ISR & ADC_ISR_EOC) == 0U) {}
    return (uint16_t)(ADC1->DR & 0x0FFFU);
}

/* --- 5. Configurar SysTick a 2000 Hz (500 us) --- */
static void systick_init_2khz(void) {
    SysTick->LOAD = (SYSCLK_HZ / (uint32_t)FS_HZ) - 1U; // 7999
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                    SysTick_CTRL_TICKINT_Msk   |
                    SysTick_CTRL_ENABLE_Msk;
}

static void delay_ms(uint32_t ms) {
    uint32_t ticks = ms * 2U; // 2 ticks de 500 us = 1 ms
    while (ticks > 0U) {
        sample_ready = 0;
        while (sample_ready == 0U) {}
        ticks--;
    }
}

int main(void) {
    char tx_buf[128];

    clock_init_16mhz();
    led_init();
    usart2_init();

    uart_send_str("STM32L476RG_DFT_READY\r\n");

    adc1_init();
    systick_init_2khz();

    while (1) {
        float suma_dc = 0.0f;
        led_toggle(); // Parpadea LD2 en cada ciclo de captura

        /* 1. Capturar N muestras sincronizadas por SysTick a 2000 Hz */
        for (int n = 0; n < N; n++) {
            sample_ready = 0;
            while (sample_ready == 0U) {}
            muestras[n] = (float)adc1_read();
            suma_dc += muestras[n];
        }

        /* 2. Restar componente DC (centrar alrededor de 0) */
        float dc = suma_dc / (float)N;
        for (int n = 0; n < N; n++) {
            muestras[n] -= dc;
        }

        /* 3. Calcular DFT (k = 1 hasta N/2 - 1) */
        float max_amp = 0.0f;
        int k_dom = 0;
        amplitud[0] = 0.0f;

        for (int k = 1; k < N / 2; k++) {
            float real = 0.0f;
            float imag = 0.0f;
            float paso_ang = (2.0f * PI_F * (float)k) / (float)N;

            for (int n = 0; n < N; n++) {
                float ang = paso_ang * (float)n;
                real += muestras[n] * cosf(ang);
                imag -= muestras[n] * sinf(ang);
            }

            amplitud[k] = sqrtf((real * real) + (imag * imag));

            if (amplitud[k] > max_amp) {
                max_amp = amplitud[k];
                k_dom = k;
            }
        }

        /* Filtro de ruido para ADC de 12 bits */
        float freq_detectada = (max_amp < 1200.0f) ? 0.0f : ((float)k_dom * (FS_HZ / (float)N));

        /* 4. Enviar telemetría por USART2 */
#if MODO_MONITOR_SERIE
        for (int k = 0; k < N / 2; k++) {
            snprintf(tx_buf, sizeof(tx_buf), "k=%2d | %6.2f Hz -> Amp: %.1f\r\n",
                     k, (float)k * (FS_HZ / (float)N), amplitud[k]);
            uart_send_str(tx_buf);
        }
        snprintf(tx_buf, sizeof(tx_buf), ">>> Frecuencia dominante: %.2f Hz\r\n====================\r\n", freq_detectada);
        uart_send_str(tx_buf);
        delay_ms(1500);
#else
        for (int i = 0; i < N; i++) {
            float esp = (i < N / 2) ? (amplitud[i] / ((float)N / 2.0f)) : 0.0f;
            snprintf(tx_buf, sizeof(tx_buf),
                     ">Senal_Original:%.1f\r\n>Espectro_DFT:%.1f\r\n>Freq_Hz:%.1f\r\n",
                     muestras[i], esp, freq_detectada);
            uart_send_str(tx_buf);
            delay_ms(10);
        }
#endif
    }
}
