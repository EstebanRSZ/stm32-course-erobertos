// Core/common/mco.h — salida de reloj MCO1 en PA8 y oscilador LSE
#ifndef MCO_H
#define MCO_H

#include <stdbool.h>
#include <stdint.h>

#define MCO_DIV_MIN  1U
#define MCO_DIV_MAX  5U

// Señales que se pueden sacar por MCO1
typedef enum {
    MCO_SRC_HSI, // Oscilador interno de 16 MHz
    MCO_SRC_LSE, // Cristal de 32,768 kHz
    MCO_SRC_PLL, // Salida del PLL principal (100 MHz)
    NUM_MCO_SRC
} mco_source_t;

void mco_init(void); // Enciende el LSE (sin esperar) y deja PLL/5 en PA8
bool mco_set_source(mco_source_t source); // false si la fuente no está lista
bool mco_set_div(uint32_t div); // false si div está fuera de 1..5
mco_source_t mco_get_source(void);
uint32_t mco_get_div(void);
uint32_t mco_get_output_hz(void); // Frecuencia nominal esperada en PA8
bool mco_lse_ready(void);
const char *mco_source_name(mco_source_t source);

#endif // MCO_H
