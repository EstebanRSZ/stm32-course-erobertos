// Core/common/adc_analysis.h — mide frecuencia y amplitud de la captura guardada
#ifndef ADC_ANALYSIS_H
#define ADC_ANALYSIS_H

#include <stdint.h>

#define ADC_SIGNAL_PA4      0U // Señal 1 (rank 1)
#define ADC_SIGNAL_PA1      1U // Señal 2 (rank 2)
#define ADC_SIGNALS         2U
#define ADC_VIEW_PERIODS    3U // Periodos que muestra la gráfica

typedef struct {
    uint16_t min; // Cuentas del ADC (0..4095)
    uint16_t max;
    uint32_t freq_chz; // Frecuencia en centésimas de Hz; 0 = no se pudo medir
    uint32_t view_start_q8; // Primera muestra a graficar, en 1/256 de muestra
    uint32_t view_span_q8; // Ancho de la ventana a graficar, en 1/256 de muestra
} adc_signal_t;

// Acción de la FSM: analiza las dos señales; requiere una captura en estado READY
void adc_analysis_run(void);
const adc_signal_t *adc_analysis_result(uint8_t signal); // signal: ADC_SIGNAL_PA4 o ADC_SIGNAL_PA1

// Muestra interpolada linealmente en la posición pos_q8 (1/256 de muestra)
uint16_t adc_analysis_value(uint8_t signal, uint32_t pos_q8);

#endif // ADC_ANALYSIS_H
