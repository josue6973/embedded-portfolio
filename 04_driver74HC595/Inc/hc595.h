#ifndef HC595_H
#define HC595_H

#include <stdint.h>

/* Inicializa los pines GPIOA (PA5=SHCP, PA6=STCP, PA7=DS) por registros */
void hc595_init(void);

/* Envía un byte (8 bits) al registro de corrimiento y actualiza las salidas Q0-Q7 */
void hc595_write_byte(uint8_t data);

#endif /* HC595_H */
