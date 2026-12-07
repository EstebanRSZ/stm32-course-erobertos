// Core/common/adc_analysis.h — mide frecuencia y amplitud de la captura guardada

/* -
 * Define el resultado del análisis de una señal con su mínimo, máximo, frecuencia y
 * ventana de dibujo. Declara las funciones que ejecutan el análisis y consultan
 * resultados o muestras interpoladas.
 */

#ifndef ADC_ANALYSIS_H // Guarda de inclusión
#define ADC_ANALYSIS_H // Marca el archivo como ya incluido

#include <stdint.h> // Tipos enteros de tamaño fijo

#define ADC_SIGNAL_PA4      0U // Señal 1 (rank 1)
#define ADC_SIGNAL_PA1      1U // Señal 2 (rank 2)
#define ADC_SIGNALS         2U // Cantidad de señales
#define ADC_VIEW_PERIODS    3U // Periodos que muestra la gráfica

typedef struct { // Resultado del análisis de una señal
    uint16_t min; // Cuentas del ADC (0..4095)
    uint16_t max; // Valor máximo de la señal, en cuentas
    uint32_t freq_chz; // Frecuencia en centésimas de Hz; 0 = no se pudo medir
    uint32_t view_start_q8; // Primera muestra a graficar, en 1/256 de muestra
    uint32_t view_span_q8; // Ancho de la ventana a graficar, en 1/256 de muestra
} adc_signal_t; // Nombre del tipo

// Acción de la FSM: analiza las dos señales; requiere una captura en estado READY
void adc_analysis_run(void);
// Devuelve el resultado guardado de una señal
const adc_signal_t *adc_analysis_result(uint8_t signal); // signal: ADC_SIGNAL_PA4 o ADC_SIGNAL_PA1

// Muestra interpolada linealmente en la posición pos_q8 (1/256 de muestra)
uint16_t adc_analysis_value(uint8_t signal, uint32_t pos_q8);

#endif // Fin de la guarda de inclusión
