// Core/common/adc_acq.h — captura de dos canales (PA4 y PA1) disparada por TIM2 TRGO

/* -
 * Declara cómo configurar la frecuencia, iniciar una captura y leer sus muestras o la
 * pareja del joystick. Define los estados de captura, los modos de uso del ADC y los
 * handles que necesitan las interrupciones.
 */

#ifndef ADC_ACQ_H // Guarda de inclusión: evita incluir el archivo dos veces
#define ADC_ACQ_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include <stdint.h> // Tipos enteros de tamaño fijo
#include "stm32f4xx_hal.h" // Tipos de handle de ADC y DMA

#define ADC_SAMPLES        512U // Muestras por señal
#define ADC_FS_MIN_HZ     6000U // Más del doble de 3000 Hz (Nyquist)
#define ADC_FS_MAX_HZ   100000U // Periodo 10 us; los dos canales tardan 7,68 us
#define ADC_FS_DEFAULT_HZ 20000U // Frecuencia de muestreo al encender: 20 kHz
#define ADC_JOY_FS_HZ      100U // Lecturas del joystick por segundo (TIM2 ARR = 999999)

// Estado de la captura
typedef enum {
    ADC_ACQ_IDLE, // Todavía no hay datos
    ADC_ACQ_CAPTURING, // El DMA está llenando el buffer
    ADC_ACQ_READY, // Hay 512 muestras válidas por canal
    ADC_ACQ_ERROR // Overrun, error de DMA o tiempo agotado
} adc_acq_state_t; // Nombre del tipo

// Qué hace el ADC mientras no hay una captura en curso
typedef enum {
    ADC_MODE_JOYSTICK, // Lectura continua de PA4/PA1 con DMA circular
    ADC_MODE_CAPTURE // ADC en reposo entre capturas (generador conectado)
} adc_mode_t; // Nombre del tipo

// Handles usados por stm32f4xx_it.c
extern ADC_HandleTypeDef hadc1; // Handle del ADC1
extern DMA_HandleTypeDef hdma_adc1; // Handle del DMA del ADC

void adc_acq_init(void); // Configura PA4/PA1, ADC1, DMA2 y TIM2; arranca en modo joystick

bool adc_acq_set_mode(adc_mode_t new_mode); // false si hay una captura en curso o no arranca
adc_mode_t adc_acq_mode(void); // Devuelve el modo actual
// Última pareja del joystick; false si el ADC está capturando, en reposo o aún sin datos
bool adc_acq_joystick_read(uint16_t *pa4, uint16_t *pa1);

bool adc_acq_set_fs(uint32_t fs_hz); // false si está fuera de rango o capturando
uint32_t adc_acq_get_fs_chz(void); // Fs real configurada, en centésimas de Hz
uint32_t adc_acq_data_fs_chz(void); // Fs con la que se tomaron los datos guardados

bool adc_acq_start(void); // Arranca una captura; false si ya hay una o no arranca
adc_acq_state_t adc_acq_state(void); // Devuelve el estado de la captura

// Consultas para get_next_event() (no modifican nada)
bool adc_acq_done_pending(void); // true si el DMA terminó y falta procesar
bool adc_acq_error_pending(void); // true si hubo error o se agotó el tiempo

// Acciones de los estados de la FSM
void adc_acq_process(void); // Detiene el hardware y separa las dos señales
void adc_acq_abort(void); // Detiene el hardware y marca la captura como fallida

// Lee la muestra 'index' de cada señal; false si no hay datos o el índice no existe
bool adc_acq_get_sample(uint16_t index, uint16_t *pa4, uint16_t *pa1);

#endif // Fin de la guarda de inclusión
