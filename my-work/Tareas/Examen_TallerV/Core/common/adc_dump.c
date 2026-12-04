// Core/common/adc_dump.c — 512 filas no caben de una vez en el buffer de transmisión
#include <stdio.h> // snprintf()
#include "adc_dump.h"
#include "adc_acq.h"
#include "uart_link.h"

#define DUMP_ROWS_PER_STEP  16U // Filas que se encolan en cada pasada
#define DUMP_CHUNK_SIZE    256U // 16 filas de 15 caracteres como máximo
#define DUMP_MIN_FREE      512U // Se deja margen para el eco y otras respuestas

static uint16_t next_row = 0U; // Siguiente fila por enviar
static bool active = false;

bool adc_dump_start(void)
{
    if (active || (adc_acq_state() != ADC_ACQ_READY)) {
        return false;
    }
    next_row = 0U;
    active = true;
    return true;
}

bool adc_dump_active(void)
{
    return active;
}

bool adc_dump_ready(void)
{
    return active && (uart_link_tx_free() >= DUMP_MIN_FREE);
}

void adc_dump_step(void)
{
    static char chunk[DUMP_CHUNK_SIZE];
    size_t used = 0U;
    uint16_t pa4;
    uint16_t pa1;

    chunk[0] = '\0';
    for (uint16_t i = 0U; (i < DUMP_ROWS_PER_STEP) && (next_row < ADC_SAMPLES); i++) {
        if (!adc_acq_get_sample(next_row, &pa4, &pa1)) {
            break;
        }
        used += (size_t)snprintf(&chunk[used], sizeof chunk - used, "%u,%u,%u\r\n",
                                 (unsigned)next_row, (unsigned)pa4, (unsigned)pa1);
        next_row++;
    }
    uart_link_send_text(chunk);
    if (next_row >= ADC_SAMPLES) {
        active = false;
        uart_link_send_text("# end\r\n> "); // Aquí sale el prompt que quedó pendiente
    }
}
