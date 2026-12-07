// Core/common/adc_dump.c — 512 filas no caben de una vez en el buffer de transmisión

/* -
 * Convierte la captura guardada en filas CSV con índice, PA4 y PA1. Encola hasta 16
 * filas por pasada cuando hay espacio en la UART, para que la FSM pueda seguir
 * atendiendo otros eventos.
 */

#include <stdio.h> // snprintf()
#include "adc_dump.h" // Prototipos de este módulo
#include "adc_acq.h" // Acceso a las muestras capturadas
#include "uart_link.h" // Cola de transmisión

#define DUMP_ROWS_PER_STEP  16U // Filas que se encolan en cada pasada
#define DUMP_CHUNK_SIZE    256U // 16 filas de 15 caracteres como máximo
#define DUMP_MIN_FREE      512U // Se deja margen para el eco y otras respuestas

static uint16_t next_row = 0U; // Siguiente fila por enviar
static bool active = false; // true mientras hay un envío en curso

bool adc_dump_start(void) // Prepara el envío desde la fila 0
{
    if (active || (adc_acq_state() != ADC_ACQ_READY)) { // No se puede si ya se envía o no hay datos
        return false; // Rechazado
    }
    next_row = 0U; // Empieza en la primera fila
    active = true; // Marca el envío en curso
    return true; // Aceptado
}

bool adc_dump_active(void) // Consulta
{
    return active; // ¿Hay envío en curso?
}

bool adc_dump_ready(void) // Consulta para la FSM
{
    return active && (uart_link_tx_free() >= DUMP_MIN_FREE); // Solo avanza si hay al menos 512 bytes libres
}

void adc_dump_step(void) // Arma y encola hasta 16 filas
{
    static char chunk[DUMP_CHUNK_SIZE]; // Texto de este bloque (static: no ocupa la pila)
    size_t used = 0U; // Caracteres ya escritos
    uint16_t pa4; // Muestra de PA4
    uint16_t pa1; // Muestra de PA1

    chunk[0] = '\0'; // Texto vacío al empezar
    for (uint16_t i = 0U; (i < DUMP_ROWS_PER_STEP) && (next_row < ADC_SAMPLES); i++) { // Hasta 16 filas o hasta la fila 512
        if (!adc_acq_get_sample(next_row, &pa4, &pa1)) { // Lee la muestra; si no se puede...
            break; // ...corta el ciclo
        }
        used += (size_t)snprintf(&chunk[used], sizeof chunk - used, "%u,%u,%u\r\n", // Agrega la fila "índice,PA4,PA1"
                                 (unsigned)next_row, (unsigned)pa4, (unsigned)pa1); // Los tres valores de la fila
        next_row++; // Siguiente fila
    }
    uart_link_send_text(chunk); // Pone el bloque en la cola de envío
    if (next_row >= ADC_SAMPLES) { // ¿Ya se enviaron las 512?
        active = false; // Termina el envío
        uart_link_send_text("# end\r\n> "); // Aquí sale el prompt que quedó pendiente
    }
}
