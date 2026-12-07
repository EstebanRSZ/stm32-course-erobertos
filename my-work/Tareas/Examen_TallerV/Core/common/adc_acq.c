// Core/common/adc_acq.c — TIM2 TRGO -> ADC1 (scan de 2 canales) -> DMA2 -> memoria
// El mismo hardware sirve al joystick (DMA circular) y a la captura (DMA normal)

/* -
 * TIM2 dispara el ADC1 por hardware. El ADC convierte primero PA4 y después PA1. El DMA
 * guarda 1024 valores intercalados y la FSM los separa en dos arreglos de 512 muestras.
 * Entre capturas, el mismo hardware puede leer el joystick con DMA circular.
 */

#include "adc_acq.h" // Definiciones y prototipos del ADC
#include "system.h" // Error_Handler() y reloj de los timers

#define ADC_CHANNELS        2U // PA4 y PA1
#define ADC_DMA_LENGTH     (ADC_SAMPLES * ADC_CHANNELS) // 1024 conversiones
#define ADC_TIMEOUT_MARGIN_MS 100U // Holgura sobre la duración esperada de la captura

ADC_HandleTypeDef hadc1; // Handle global de ADC1
DMA_HandleTypeDef hdma_adc1; // Handle global del DMA2 Stream0
static TIM_HandleTypeDef htim2; // Solo genera TRGO: no usa interrupción

// 12 bits (0..4095): caben en uint16_t
static uint16_t adc_dma_buf[ADC_DMA_LENGTH]; // Intercalado: PA4, PA1, PA4, PA1...
static uint16_t adc_pa4[ADC_SAMPLES]; // Señal 1 (rank 1, ADC1_IN4)
static uint16_t adc_pa1[ADC_SAMPLES]; // Señal 2 (rank 2, ADC1_IN1)
// Buffer aparte para el joystick: nunca toca una captura guardada. [0] = PA4, [1] = PA1
static volatile uint16_t joy_dma_buf[ADC_CHANNELS];

static adc_acq_state_t state = ADC_ACQ_IDLE; // Estado actual de la captura
static uint32_t tim_ticks = 0U; // Periodo de TIM2 en ciclos: ARR + 1
static uint32_t data_fs_chz = 0U; // Fs de los datos guardados
static uint32_t start_ms = 0U; // HAL_GetTick() al arrancar la captura
static uint32_t timeout_ms = 0U; // Tiempo máximo de la captura en curso
static adc_mode_t mode = ADC_MODE_JOYSTICK; // Modo actual: arranca como joystick
static bool joy_running = false; // true: el DMA circular está llenando joy_dma_buf

static volatile uint8_t done_flag = 0U; // La levanta el fin del DMA
static volatile uint8_t error_flag = 0U; // La levanta un overrun o error de DMA

static void adc1_init(void); // Configura ADC1
static void adc1_config_channel(uint32_t channel, uint32_t rank); // Configura un canal en su turno (rank)
static void tim2_init(void); // Configura TIM2 como disparador
static void hardware_stop(void); // Detiene timer, ADC y DMA
static bool dma_configure(uint32_t dma_mode, FunctionalState continuous_requests); // Cambia el DMA entre normal y circular
static bool joystick_start(void); // Arranca la lectura continua del joystick
static void joystick_resume(void); // Reanuda el joystick si ese es el modo

void adc_acq_init(void) // Inicialización completa de la adquisición
{
    adc1_init(); // Pines, DMA y ADC1
    tim2_init(); // Timer que dispara las conversiones
    joystick_resume(); // Empieza a leer el joystick
}

bool adc_acq_set_mode(adc_mode_t new_mode) // Cambia entre modo joystick y modo captura
{
    if (state == ADC_ACQ_CAPTURING) { // No se puede cambiar a mitad de una captura
        return false; // Rechazado
    }
    hardware_stop(); // Detiene lo que esté corriendo
    mode = new_mode; // Guarda el nuevo modo
    return (mode != ADC_MODE_JOYSTICK) || joystick_start(); // En joystick, true solo si arranca; en captura siempre true
}

adc_mode_t adc_acq_mode(void) // Consulta del modo
{
    return mode; // Devuelve el modo
}

bool adc_acq_joystick_read(uint16_t *pa4, uint16_t *pa1) // Entrega la última lectura del joystick
{
    if ((state == ADC_ACQ_CAPTURING) || (mode != ADC_MODE_JOYSTICK)) { // ¿El ADC está ocupado o no está en modo joystick?
        return false; // No hay lectura
    }
    if (!joy_running || (error_flag == 1U)) { // Overrun o error: se reinicia el flujo
        hardware_stop(); // Detiene todo
        (void)joystick_start(); // Y vuelve a arrancar
        return false; // Esta vez no hay dato
    }
    // TCIF queda arriba tras la primera pareja (su interrupción está deshabilitada)
    if (__HAL_DMA_GET_FLAG(&hdma_adc1, DMA_FLAG_TCIF0_4) == RESET) { // ¿El DMA aún no ha escrito la primera pareja?
        return false; // No hay dato todavía
    }
    *pa4 = joy_dma_buf[0]; // Primer dato del buffer: PA4
    *pa1 = joy_dma_buf[1]; // Segundo dato: PA1
    return true; // Lectura válida
}

// ticks = F_TIM2 / fs, truncado: la Fs real nunca queda por debajo de la pedida
bool adc_acq_set_fs(uint32_t fs_hz)
{
    if ((fs_hz < ADC_FS_MIN_HZ) || (fs_hz > ADC_FS_MAX_HZ) || (state == ADC_ACQ_CAPTURING)) { // ¿Fuera de rango o capturando?
        return false; // Se rechaza
    }
    tim_ticks = system_apb1_timer_hz() / fs_hz; // 100 MHz / 20 kHz = 5000
    // TIM2->ARR se escribe al arrancar la captura: ahora puede estar marcando el joystick
    return true; // Aceptada
}

uint32_t adc_acq_get_fs_chz(void) // Frecuencia de muestreo real
{
    // En 64 bits porque 100 MHz * 100 no cabe en 32
    return (uint32_t)(((uint64_t)system_apb1_timer_hz() * 100U) / tim_ticks);
}

uint32_t adc_acq_data_fs_chz(void) // Frecuencia de la última captura
{
    return data_fs_chz; // Devuelve el valor guardado
}

// Orden: primero el ADC y el DMA quedan esperando; de último arranca el timer
bool adc_acq_start(void)
{
    if (state == ADC_ACQ_CAPTURING) { // Solo una captura a la vez
        return false; // Rechazado
    }
    hardware_stop(); // Detiene el flujo del joystick antes de reconfigurar
    done_flag = 0U; // Borra la bandera de fin
    error_flag = 0U; // Borra la bandera de error
    data_fs_chz = adc_acq_get_fs_chz(); // Recuerda con qué Fs se tomarán los datos
    timeout_ms = ((ADC_SAMPLES * 1000U) / (system_apb1_timer_hz() / tim_ticks)) // Duración esperada en ms = 512 muestras * 1000 / Fs...
                 + ADC_TIMEOUT_MARGIN_MS; // ...más un margen de 100 ms

    // La HAL pide uint32_t*, pero el DMA escribe medias palabras (ver PDATAALIGN/MDATAALIGN)
    if (!dma_configure(DMA_NORMAL, DISABLE) || // DMA en modo normal (se detiene al llenar el buffer)
        (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buf, ADC_DMA_LENGTH) != HAL_OK)) { // ADC esperando disparos; el DMA hará 1024 transferencias
        adc_acq_abort(); // Si algo falló, se limpia
        return false; // Captura no iniciada
    }
    state = ADC_ACQ_CAPTURING; // Estado: capturando
    start_ms = HAL_GetTick(); // Marca la hora de inicio (ms) para el timeout
    __HAL_TIM_SET_AUTORELOAD(&htim2, tim_ticks - 1U); // ARR de TIM2: fija la Fs pedida
    __HAL_TIM_SET_COUNTER(&htim2, 0U); // Contador desde cero
    if (HAL_TIM_Base_Start(&htim2) != HAL_OK) { // Arranca TIM2 (bit CEN): desde aquí cada desborde dispara el ADC
        adc_acq_abort(); // Si el timer no arrancó, se limpia
        return false; // Captura no iniciada
    }
    return true; // Captura en marcha
}

adc_acq_state_t adc_acq_state(void) // Consulta del estado
{
    return state; // Devuelve el estado
}

bool adc_acq_done_pending(void)
{
    return (state == ADC_ACQ_CAPTURING) && (done_flag == 1U); // Capturando y el DMA ya avisó que terminó
}

bool adc_acq_error_pending(void)
{
    // Con las 1024 transferencias completas los datos son válidos, haya pasado lo que haya pasado después
    if ((state != ADC_ACQ_CAPTURING) || (done_flag == 1U)) { // ¿No se está capturando, o ya terminó bien?
        return false; // Entonces no hay error que reportar
    }
    return (error_flag == 1U) || ((HAL_GetTick() - start_ms) > timeout_ms); // Error reportado, o pasó demasiado tiempo
}

void adc_acq_process(void) // Separa el buffer intercalado en dos arreglos
{
    hardware_stop(); // Detiene TIM2, ADC y DMA
    done_flag = 0U; // Borra la bandera de fin
    for (uint16_t i = 0U; i < ADC_SAMPLES; i++) { // Recorre las 512 parejas
        adc_pa4[i] = adc_dma_buf[ADC_CHANNELS * i]; // Posiciones pares: rank 1
        adc_pa1[i] = adc_dma_buf[(ADC_CHANNELS * i) + 1U]; // Impares: rank 2
    }
    state = ADC_ACQ_READY; // Los datos ya se pueden leer
    joystick_resume(); // Los resultados ya están a salvo en sus dos arreglos
}

void adc_acq_abort(void) // Cancela una captura fallida
{
    hardware_stop(); // Detiene todo
    done_flag = 0U; // Borra la bandera de fin
    error_flag = 0U; // Borra la bandera de error
    state = ADC_ACQ_ERROR; // Queda registrado el fallo
    joystick_resume(); // Vuelve a leer el joystick si corresponde
}

bool adc_acq_get_sample(uint16_t index, uint16_t *pa4, uint16_t *pa1) // Entrega una muestra guardada
{
    if ((state != ADC_ACQ_READY) || (index >= ADC_SAMPLES)) { // ¿No hay datos o el índice no existe?
        return false; // No se entrega nada
    }
    *pa4 = adc_pa4[index]; // Copia la muestra de PA4
    *pa1 = adc_pa1[index]; // Copia la muestra de PA1
    return true; // Muestra válida
}

// ---- Callbacks de la HAL ------------------------------------------------

// Pines, relojes, DMA y NVIC del ADC; la llama HAL_ADC_Init()
void HAL_ADC_MspInit(ADC_HandleTypeDef *hadc)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    if (hadc->Instance != ADC1) { // Esta función es para cualquier ADC: solo actúa con ADC1
        return; // Sale si no es ADC1
    }
    __HAL_RCC_ADC1_CLK_ENABLE(); // Da reloj al ADC1 (RCC->APB2ENR, bit ADC1EN)
    __HAL_RCC_GPIOA_CLK_ENABLE(); // Da reloj al puerto A
    __HAL_RCC_DMA2_CLK_ENABLE(); // ADC1 solo está conectado a DMA2

    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_1; // PA4 = IN4, PA1 = IN1
    gpio.Mode = GPIO_MODE_ANALOG; // Modo analógico: desconecta la parte digital del pin
    gpio.Pull = GPIO_NOPULL; // Sin pull-up/down para no alterar el voltaje
    HAL_GPIO_Init(GPIOA, &gpio); // Aplica la configuración

    hdma_adc1.Instance                 = DMA2_Stream0; // Stream 0 del DMA2
    hdma_adc1.Init.Channel             = DMA_CHANNEL_0; // Solicitud de ADC1
    hdma_adc1.Init.Direction           = DMA_PERIPH_TO_MEMORY; // Del ADC hacia la memoria
    hdma_adc1.Init.PeriphInc           = DMA_PINC_DISABLE; // Siempre lee la misma dirección: el registro de datos del ADC
    hdma_adc1.Init.MemInc              = DMA_MINC_ENABLE; // Avanza en el arreglo después de cada dato
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; // Lee 16 bits del ADC
    hdma_adc1.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD; // Escribe 16 bits en memoria
    hdma_adc1.Init.Mode                = DMA_NORMAL; // Captura finita
    hdma_adc1.Init.Priority            = DMA_PRIORITY_HIGH; // Prioridad alta entre streams: no perder muestras
    hdma_adc1.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // Sin FIFO: cada dato pasa directo
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) { // Escribe la configuración del DMA
        Error_Handler(); // Si falla, se detiene
    }
    __HAL_LINKDMA(hadc, DMA_Handle, hdma_adc1); // Une el DMA con el ADC dentro de la HAL

    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 1, 0); // La mayor urgencia del proyecto
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn); // Habilita la interrupción del DMA en el NVIC
    HAL_NVIC_SetPriority(ADC_IRQn, 1, 1); // Overrun
    HAL_NVIC_EnableIRQ(ADC_IRQn); // Habilita la interrupción del ADC en el NVIC
}

// El DMA completó las 1024 transferencias
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) { // ¿Es ADC1?
        done_flag = 1U; // Avisa a la FSM que la captura terminó
    }
}

// Overrun del ADC o error del DMA
void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) { // ¿Es ADC1?
        error_flag = 1U; // Avisa a la FSM que hubo un error
    }
}

// ---- Funciones privadas ------------------------------------------------

static void adc1_init(void) // Configura el modo de operación de ADC1
{
    hadc1.Instance = ADC1; // El handle corresponde a ADC1
    hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4; // 100 / 4 = 25 MHz (máximo 36)
    hadc1.Init.Resolution = ADC_RESOLUTION_12B; // Resolución de 12 bits, valores 0..4095 (campo RES de ADC1->CR1)
    hadc1.Init.ScanConvMode = ENABLE; // Modo scan: convierte los 2 canales uno tras otro en cada disparo (bit SCAN)
    hadc1.Init.ContinuousConvMode = DISABLE; // Cada secuencia espera su trigger
    hadc1.Init.DiscontinuousConvMode = DISABLE; // Sin conversión discontinua
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING; // El disparo externo actúa en el flanco de subida (campo EXTEN de ADC1->CR2)
    hadc1.Init.ExternalTrigConv = ADC_EXTERNALTRIGCONV_T2_TRGO; // El disparo viene de TIM2, sin usar su interrupción (campo EXTSEL de ADC1->CR2)
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT; // Dato alineado a la derecha (bits 11..0)
    hadc1.Init.NbrOfConversion = ADC_CHANNELS; // La secuencia tiene 2 conversiones (campo L de ADC1->SQR1)
    hadc1.Init.DMAContinuousRequests = DISABLE; // Tras la última transferencia no pide más DMA (bit DDS de ADC1->CR2)
    hadc1.Init.EOCSelection = ADC_EOC_SEQ_CONV; // Fin de conversión se marca al terminar la secuencia completa
    if (HAL_ADC_Init(&hadc1) != HAL_OK) { // Escribe la configuración en el ADC
        Error_Handler(); // Si falla, se detiene
    }
    adc1_config_channel(ADC_CHANNEL_4, 1U); // PA4 primero
    adc1_config_channel(ADC_CHANNEL_1, 2U); // PA1 después
}

static void adc1_config_channel(uint32_t channel, uint32_t rank) // Asigna un canal a una posición de la secuencia
{
    ADC_ChannelConfTypeDef config = {0}; // Configuración del canal

    config.Channel = channel; // Número de canal (IN4 o IN1)
    config.Rank = rank; // Turno del canal en la secuencia (registro SQR3)
    config.SamplingTime = ADC_SAMPLETIME_84CYCLES; // (84 + 12) / 25 MHz = 3,84 us
    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK) { // Escribe la configuración del canal
        Error_Handler(); // Si falla, se detiene
    }
}

static void tim2_init(void) // Configura TIM2 como generador de disparos
{
    TIM_MasterConfigTypeDef master = {0}; // Configuración de la salida de disparo (TRGO)

    __HAL_RCC_TIM2_CLK_ENABLE(); // Da reloj a TIM2 (RCC->APB1ENR, bit TIM2EN)
    tim_ticks = system_apb1_timer_hz() / ADC_FS_DEFAULT_HZ; // Periodo en ciclos: 100 MHz / 20 kHz = 5000

    htim2.Instance = TIM2; // El handle corresponde a TIM2
    htim2.Init.Prescaler = 0U; // Cuenta a 100 MHz: máxima resolución de Fs
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP; // Cuenta hacia arriba
    htim2.Init.Period = tim_ticks - 1U; // ARR = 5000 - 1: TIM2 desborda 20000 veces por segundo
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1; // Sin división adicional del reloj
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE; // El nuevo ARR aplica de inmediato
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) { // Escribe en TIM2 el prescaler y el periodo
        Error_Handler(); // Si falla, se detiene
    }
    master.MasterOutputTrigger = TIM_TRGO_UPDATE; // Cada desborde de TIM2 emite el pulso TRGO que dispara el ADC (campo MMS de TIM2->CR2)
    master.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE; // Sin modo maestro/esclavo sincronizado
    if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &master) != HAL_OK) { // Escribe la configuración de TRGO
        Error_Handler(); // Si falla, se detiene
    }
}

// Primero se detienen los triggers; después el ADC y el DMA
static void hardware_stop(void)
{
    (void)HAL_TIM_Base_Stop(&htim2); // Detiene TIM2: no más disparos
    (void)HAL_ADC_Stop_DMA(&hadc1); // Apaga el ADC y sus pedidos de DMA
    joy_running = false; // El joystick dejó de leerse
}

// Cambia el modo del stream (normal o circular) y el bit DDS; solo con el ADC detenido
static bool dma_configure(uint32_t dma_mode, FunctionalState continuous_requests)
{
    hdma_adc1.Init.Mode = dma_mode; // Modo del DMA: normal o circular (bit CIRC del stream)
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) { // Reescribe la configuración del stream
        return false; // Falló
    }
    hadc1.Init.DMAContinuousRequests = continuous_requests; // Mantiene el handle de la HAL coherente con el registro
    if (continuous_requests == ENABLE) { // ¿Se quieren pedidos continuos?
        SET_BIT(hadc1.Instance->CR2, ADC_CR2_DDS); // Sigue pidiendo DMA tras la última transferencia
    } else { // Caso contrario: captura finita
        CLEAR_BIT(hadc1.Instance->CR2, ADC_CR2_DDS); // DDS = 0: deja de pedir DMA tras la última transferencia
    }
    return true; // Configurado
}

// TIM2 a 100 Hz -> ADC1 (PA4, PA1) -> DMA circular de 2 datos; sin interrupciones de DMA
static bool joystick_start(void)
{
    error_flag = 0U; // Borra errores anteriores
    if (!dma_configure(DMA_CIRCULAR, ENABLE) || // DMA circular: al llegar al final vuelve al principio
        (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)joy_dma_buf, ADC_CHANNELS) != HAL_OK)) { // 2 transferencias que se repiten en joy_dma_buf
        hardware_stop(); // Si falla, se detiene todo
        return false; // No arrancó
    }
    // Con TIM2 aún detenido: la CPU solo lee el buffer cuando redibuja la pantalla
    __HAL_DMA_DISABLE_IT(&hdma_adc1, DMA_IT_TC | DMA_IT_HT); // Apaga las interrupciones de fin y mitad: no se necesitan
    __HAL_TIM_SET_AUTORELOAD(&htim2, (system_apb1_timer_hz() / ADC_JOY_FS_HZ) - 1U); // ARR para 100 disparos por segundo
    __HAL_TIM_SET_COUNTER(&htim2, 0U); // Contador desde cero
    if (HAL_TIM_Base_Start(&htim2) != HAL_OK) { // Arranca TIM2
        hardware_stop(); // Si falla, se detiene todo
        return false; // No arrancó
    }
    joy_running = true; // El joystick se está leyendo
    return true; // Arrancó bien
}

// Después de una captura vuelve al modo elegido; si falla, adc_acq_joystick_read() reintenta
static void joystick_resume(void)
{
    if (mode == ADC_MODE_JOYSTICK) { // Solo en modo joystick
        (void)joystick_start(); // Reinicia la lectura continua
    }
}
