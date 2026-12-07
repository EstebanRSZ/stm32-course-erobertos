// Core/common/adc_analysis.c — frecuencia por cruces ascendentes del nivel medio, solo con enteros

/* -
 * Busca el mínimo y el máximo de cada señal. Estima su frecuencia midiendo la distancia
 * entre cruces ascendentes del nivel medio y usa histéresis para filtrar cruces por
 * ruido. También interpola valores y prepara la ventana para graficar en la OLED.
 */

#include "adc_analysis.h" // Prototipos de este módulo
#include "adc_acq.h" // Acceso a las muestras

#define MIN_VPP_COUNTS    124U // Unos 100 mV: por debajo se considera que no hay señal
#define HYSTERESIS_DIV      8U // Histéresis = Vpp / 8: el ruido no genera cruces falsos
#define LAST_POS_Q8       ((ADC_SAMPLES - 1U) << 8) // Posición de la última muestra (511) multiplicada por 256 (<< 8)

static adc_signal_t results[ADC_SIGNALS]; // Resultados de PA4 y PA1

static uint16_t sample_at(uint8_t signal, uint16_t index); // Lee una muestra de una señal
static void find_limits(uint8_t signal, adc_signal_t *out); // Busca mínimo y máximo
static void measure(uint8_t signal, adc_signal_t *out); // Mide la frecuencia

void adc_analysis_run(void) // Analiza las dos señales
{
    for (uint8_t signal = 0U; signal < ADC_SIGNALS; signal++) { // Una por una
        find_limits(signal, &results[signal]); // Primero mínimo y máximo
        measure(signal, &results[signal]); // Luego la frecuencia
    }
}

const adc_signal_t *adc_analysis_result(uint8_t signal) // Entrega el resultado
{
    return &results[(signal < ADC_SIGNALS) ? signal : ADC_SIGNAL_PA4]; // Si el número de señal es inválido, devuelve la de PA4
}

uint16_t adc_analysis_value(uint8_t signal, uint32_t pos_q8) // Valor de la señal en una posición fraccionaria
{
    if (pos_q8 >= LAST_POS_Q8) { // ¿Pasa de la última muestra?
        return sample_at(signal, ADC_SAMPLES - 1U); // Devuelve la última
    }
    uint16_t index = (uint16_t)(pos_q8 >> 8); // Parte entera de la posición (/ 256)
    int32_t a = (int32_t)sample_at(signal, index); // Muestra anterior
    int32_t b = (int32_t)sample_at(signal, (uint16_t)(index + 1U)); // Muestra siguiente

    return (uint16_t)(a + (((b - a) * (int32_t)(pos_q8 & 0xFFU)) / 256)); // Interpolación: a + (b - a) * fracción / 256
}

// ---- Funciones privadas ------------------------------------------------

static uint16_t sample_at(uint8_t signal, uint16_t index) // Devuelve la muestra 'index' de PA4 o PA1
{
    uint16_t pa4 = 0U; // Valor de PA4
    uint16_t pa1 = 0U; // Valor de PA1

    (void)adc_acq_get_sample(index, &pa4, &pa1); // Sin datos quedan en 0
    return (signal == ADC_SIGNAL_PA4) ? pa4 : pa1; // Elige la señal pedida
}

static void find_limits(uint8_t signal, adc_signal_t *out) // Recorre la señal buscando sus extremos
{
    out->min = UINT16_MAX; // Empieza con el mayor valor posible
    out->max = 0U; // Empieza en cero
    for (uint16_t i = 0U; i < ADC_SAMPLES; i++) { // Las 512 muestras
        uint16_t value = sample_at(signal, i); // Muestra actual
        if (value < out->min) { // ¿Es menor que el mínimo?
            out->min = value; // Nuevo mínimo
        }
        if (value > out->max) { // ¿Es mayor que el máximo?
            out->max = value; // Nuevo máximo
        }
    }
}

// Un cruce ascendente cuenta solo si antes la señal bajó de (medio - histéresis).
// La posición del cruce se interpola entre las dos muestras que lo rodean.
// f = Fs * (cruces - 1) / (distancia en muestras entre el primero y el último)
static void measure(uint8_t signal, adc_signal_t *out) // Calcula frecuencia y ventana de la gráfica
{
    uint32_t vpp = (uint32_t)out->max - out->min; // Voltaje pico a pico en cuentas
    uint32_t mid = ((uint32_t)out->max + out->min) / 2U; // Nivel medio de la señal
    uint32_t first = 0U; // Posición del primer cruce
    uint32_t last = 0U; // Posición del último cruce
    uint32_t crossings = 0U; // Cruces encontrados
    uint32_t previous = sample_at(signal, 0U); // Muestra anterior
    uint8_t armed = 0U; // 1 = la señal ya bajó lo suficiente para contar un cruce

    out->freq_chz = 0U; // Valor por defecto: sin medición
    out->view_start_q8 = 0U; // Sin frecuencia se grafican las 512 muestras
    out->view_span_q8 = LAST_POS_Q8; // Ancho: todas las muestras
    if (vpp < MIN_VPP_COUNTS) { // ¿Señal demasiado pequeña?
        return; // No se mide
    }
    for (uint16_t i = 1U; i < ADC_SAMPLES; i++) { // Recorre desde la segunda muestra
        uint32_t value = sample_at(signal, i); // Muestra actual
        if (previous <= (mid - (vpp / HYSTERESIS_DIV))) { // ¿Bajó de (medio - Vpp/8)?
            armed = 1U; // Se habilita el siguiente cruce
        }
        if ((armed == 1U) && (previous < mid) && (value >= mid)) { // ¿Cruzó el nivel medio subiendo?
            last = (((uint32_t)i - 1U) << 8) + (((mid - previous) << 8) / (value - previous)); // Posición del cruce en 1/256: muestra anterior + fracción interpolada
            if (crossings == 0U) { // ¿Es el primero?
                first = last; // Se guarda
            }
            crossings++; // Cuenta el cruce
            armed = 0U; // Hay que volver a bajar antes de contar otro
        }
        previous = value; // La actual pasa a ser la anterior
    }
    if (crossings < 2U) { // Hace falta al menos un periodo completo
        return; // Sin medición
    }
    // En 64 bits: Fs en cHz (hasta 1e7) por cruces por 256 no cabe en 32
    out->freq_chz = (uint32_t)(((uint64_t)adc_acq_data_fs_chz() * (crossings - 1U) * 256U) // periodos * Fs / distancia (256 compensa las unidades 1/256)
                               / (last - first)); // Divide entre la distancia entre primer y último cruce
    uint32_t span = ((last - first) * ADC_VIEW_PERIODS) / (crossings - 1U); // Ancho de 3 periodos, en 1/256 de muestra
    if (span < LAST_POS_Q8) { // ¿Caben en la captura?
        out->view_span_q8 = span; // Se grafica esa ventana
        // La ventana empieza en un cruce ascendente: la gráfica queda estable
        out->view_start_q8 = (first <= (LAST_POS_Q8 - span)) ? first : (LAST_POS_Q8 - span);
    }
}
