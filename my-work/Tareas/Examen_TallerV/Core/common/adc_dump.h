// Core/common/adc_dump.h — envío por bloques del CSV de la captura, sin bloquear
#ifndef ADC_DUMP_H
#define ADC_DUMP_H

#include <stdbool.h>

bool adc_dump_start(void); // false si no hay datos o ya se está enviando
bool adc_dump_active(void); // Quedan filas por enviar
bool adc_dump_ready(void); // Quedan filas y hay espacio en la transmisión
void adc_dump_step(void); // Encola el siguiente bloque de filas

#endif // ADC_DUMP_H
