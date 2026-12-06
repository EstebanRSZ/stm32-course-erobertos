// Core/common/adc_analysis.c — frecuencia por cruces ascendentes del nivel medio, solo con enteros
#include "adc_analysis.h"
#include "adc_acq.h"

#define MIN_VPP_COUNTS    124U // Unos 100 mV: por debajo se considera que no hay señal
#define HYSTERESIS_DIV      8U // Histéresis = Vpp / 8: el ruido no genera cruces falsos
#define LAST_POS_Q8       ((ADC_SAMPLES - 1U) << 8)

static adc_signal_t results[ADC_SIGNALS];

static uint16_t sample_at(uint8_t signal, uint16_t index);
static void find_limits(uint8_t signal, adc_signal_t *out);
static void measure(uint8_t signal, adc_signal_t *out);

void adc_analysis_run(void)
{
    for (uint8_t signal = 0U; signal < ADC_SIGNALS; signal++) {
        find_limits(signal, &results[signal]);
        measure(signal, &results[signal]);
    }
}

const adc_signal_t *adc_analysis_result(uint8_t signal)
{
    return &results[(signal < ADC_SIGNALS) ? signal : ADC_SIGNAL_PA4];
}

uint16_t adc_analysis_value(uint8_t signal, uint32_t pos_q8)
{
    if (pos_q8 >= LAST_POS_Q8) {
        return sample_at(signal, ADC_SAMPLES - 1U);
    }
    uint16_t index = (uint16_t)(pos_q8 >> 8);
    int32_t a = (int32_t)sample_at(signal, index);
    int32_t b = (int32_t)sample_at(signal, (uint16_t)(index + 1U));

    return (uint16_t)(a + (((b - a) * (int32_t)(pos_q8 & 0xFFU)) / 256));
}

// ---- Funciones privadas ------------------------------------------------

static uint16_t sample_at(uint8_t signal, uint16_t index)
{
    uint16_t pa4 = 0U;
    uint16_t pa1 = 0U;

    (void)adc_acq_get_sample(index, &pa4, &pa1); // Sin datos quedan en 0
    return (signal == ADC_SIGNAL_PA4) ? pa4 : pa1;
}

static void find_limits(uint8_t signal, adc_signal_t *out)
{
    out->min = UINT16_MAX;
    out->max = 0U;
    for (uint16_t i = 0U; i < ADC_SAMPLES; i++) {
        uint16_t value = sample_at(signal, i);
        if (value < out->min) {
            out->min = value;
        }
        if (value > out->max) {
            out->max = value;
        }
    }
}

/*
 * Un cruce ascendente cuenta solo si antes la señal bajó de (medio - histéresis).
 * La posición del cruce se interpola entre las dos muestras que lo rodean.
 * f = Fs * (cruces - 1) / (distancia en muestras entre el primero y el último)
 */
static void measure(uint8_t signal, adc_signal_t *out)
{
    uint32_t vpp = (uint32_t)out->max - out->min;
    uint32_t mid = ((uint32_t)out->max + out->min) / 2U;
    uint32_t first = 0U;
    uint32_t last = 0U;
    uint32_t crossings = 0U;
    uint32_t previous = sample_at(signal, 0U);
    uint8_t armed = 0U;

    out->freq_chz = 0U;
    out->view_start_q8 = 0U; // Sin frecuencia se grafican las 512 muestras
    out->view_span_q8 = LAST_POS_Q8;
    if (vpp < MIN_VPP_COUNTS) {
        return;
    }
    for (uint16_t i = 1U; i < ADC_SAMPLES; i++) {
        uint32_t value = sample_at(signal, i);
        if (previous <= (mid - (vpp / HYSTERESIS_DIV))) {
            armed = 1U;
        }
        if ((armed == 1U) && (previous < mid) && (value >= mid)) {
            last = (((uint32_t)i - 1U) << 8) + (((mid - previous) << 8) / (value - previous));
            if (crossings == 0U) {
                first = last;
            }
            crossings++;
            armed = 0U;
        }
        previous = value;
    }
    if (crossings < 2U) { // Hace falta al menos un periodo completo
        return;
    }
    // En 64 bits: Fs en cHz (hasta 1e7) por cruces por 256 no cabe en 32
    out->freq_chz = (uint32_t)(((uint64_t)adc_acq_data_fs_chz() * (crossings - 1U) * 256U)
                               / (last - first));
    uint32_t span = ((last - first) * ADC_VIEW_PERIODS) / (crossings - 1U);
    if (span < LAST_POS_Q8) {
        out->view_span_q8 = span;
        // La ventana empieza en un cruce ascendente: la gráfica queda estable
        out->view_start_q8 = (first <= (LAST_POS_Q8 - span)) ? first : (LAST_POS_Q8 - span);
    }
}
