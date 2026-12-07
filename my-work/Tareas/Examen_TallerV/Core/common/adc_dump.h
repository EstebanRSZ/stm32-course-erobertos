// Core/common/adc_dump.h — envío por bloques del CSV de la captura, sin bloquear

/* -
 * Declara las funciones para empezar a exportar una captura, comprobar si el envío puede
 * avanzar y encolar el siguiente bloque de filas CSV.
 */

#ifndef ADC_DUMP_H // Guarda de inclusión
#define ADC_DUMP_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool

bool adc_dump_start(void); // false si no hay datos o ya se está enviando
bool adc_dump_active(void); // Quedan filas por enviar
bool adc_dump_ready(void); // Quedan filas y hay espacio en la transmisión
void adc_dump_step(void); // Encola el siguiente bloque de filas

#endif // Fin de la guarda de inclusión
