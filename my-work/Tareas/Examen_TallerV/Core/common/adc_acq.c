// Core/common/adc_acq.c — TIM2 TRGO -> ADC1 (scan de 2 canales) -> DMA2 -> memoria
// El mismo hardware sirve al joystick (DMA circular) y a la captura (DMA normal)
#include "adc_acq.h"
#include "system.h" // Error_Handler() y reloj de los timers

#define ADC_CHANNELS        2U
#define ADC_DMA_LENGTH     (ADC_SAMPLES * ADC_CHANNELS) // 1024 conversiones
#define ADC_TIMEOUT_MARGIN_MS 100U // Holgura sobre la duración esperada de la captura

ADC_HandleTypeDef hadc1;
DMA_HandleTypeDef hdma_adc1;
static TIM_HandleTypeDef htim2; // Solo genera TRGO: no usa interrupción

// 12 bits (0..4095): caben en uint16_t
static uint16_t adc_dma_buf[ADC_DMA_LENGTH]; // Intercalado: PA4, PA1, PA4, PA1...
static uint16_t adc_pa4[ADC_SAMPLES]; // Señal 1 (rank 1, ADC1_IN4)
static uint16_t adc_pa1[ADC_SAMPLES]; // Señal 2 (rank 2, ADC1_IN1)
// Buffer aparte para el joystick: nunca toca una captura guardada. [0] = PA4, [1] = PA1
static volatile uint16_t joy_dma_buf[ADC_CHANNELS];

static adc_acq_state_t state = ADC_ACQ_IDLE;
static uint32_t tim_ticks = 0U; // Periodo de TIM2 en ciclos: ARR + 1
static uint32_t data_fs_chz = 0U; // Fs de los datos guardados
static uint32_t start_ms = 0U; // HAL_GetTick() al arrancar la captura
static uint32_t timeout_ms = 0U; // Tiempo máximo de la captura en curso
static adc_mode_t mode = ADC_MODE_JOYSTICK;
static bool joy_running = false; // true: el DMA circular está llenando joy_dma_buf

static volatile uint8_t done_flag = 0U; // La levanta el fin del DMA
static volatile uint8_t error_flag = 0U; // La levanta un overrun o error de DMA

static void adc1_init(void);
static void adc1_config_channel(uint32_t channel, uint32_t rank);
static void tim2_init(void);
static void hardware_stop(void);
static bool dma_configure(uint32_t dma_mode, FunctionalState continuous_requests);
static bool joystick_start(void);
static void joystick_resume(void);

void adc_acq_init(void)
{
    adc1_init();
    tim2_init();
    joystick_resume();
}

bool adc_acq_set_mode(adc_mode_t new_mode)
{
    if (state == ADC_ACQ_CAPTURING) {
        return false;
    }
    hardware_stop();
    mode = new_mode;
    return (mode != ADC_MODE_JOYSTICK) || joystick_start();
}

adc_mode_t adc_acq_mode(void)
{
    return mode;
}

bool adc_acq_joystick_read(uint16_t *pa4, uint16_t *pa1)
{
    if ((state == ADC_ACQ_CAPTURING) || (mode != ADC_MODE_JOYSTICK)) {
        return false;
    }
    if (!joy_running || (error_flag == 1U)) { // Overrun o error: se reinicia el flujo
        hardware_stop();
        (void)joystick_start();
        return false;
    }
    // TCIF queda arriba tras la primera pareja (su interrupción está deshabilitada)
    if (__HAL_DMA_GET_FLAG(&hdma_adc1, DMA_FLAG_TCIF0_4) == RESET) {
        return false;
    }
    *pa4 = joy_dma_buf[0];
    *pa1 = joy_dma_buf[1];
    return true;
}

// ticks = F_TIM2 / fs, truncado: la Fs real nunca queda por debajo de la pedida
bool adc_acq_set_fs(uint32_t fs_hz)
{
    if ((fs_hz < ADC_FS_MIN_HZ) || (fs_hz > ADC_FS_MAX_HZ) || (state == ADC_ACQ_CAPTURING)) {
        return false;
    }
    tim_ticks = system_apb1_timer_hz() / fs_hz; // 100 MHz / 20 kHz = 5000
    // TIM2->ARR se escribe al arrancar la captura: ahora puede estar marcando el joystick
    return true;
}

uint32_t adc_acq_get_fs_chz(void)
{
    // En 64 bits porque 100 MHz * 100 no cabe en 32
    return (uint32_t)(((uint64_t)system_apb1_timer_hz() * 100U) / tim_ticks);
}

uint32_t adc_acq_data_fs_chz(void)
{
    return data_fs_chz;
}

// Orden: primero el ADC y el DMA quedan esperando; de último arranca el timer
bool adc_acq_start(void)
{
    if (state == ADC_ACQ_CAPTURING) {
        return false;
    }
    hardware_stop(); // Detiene el flujo del joystick antes de reconfigurar
    done_flag = 0U;
    error_flag = 0U;
    data_fs_chz = adc_acq_get_fs_chz();
    timeout_ms = ((ADC_SAMPLES * 1000U) / (system_apb1_timer_hz() / tim_ticks))
                 + ADC_TIMEOUT_MARGIN_MS;

    // La HAL pide uint32_t*, pero el DMA escribe medias palabras (ver PDATAALIGN/MDATAALIGN)
    if (!dma_configure(DMA_NORMAL, DISABLE) ||
        (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buf, ADC_DMA_LENGTH) != HAL_OK)) {
        adc_acq_abort();
        return false;
    }
    state = ADC_ACQ_CAPTURING;
    start_ms = HAL_GetTick();
    __HAL_TIM_SET_AUTORELOAD(&htim2, tim_ticks - 1U);
    __HAL_TIM_SET_COUNTER(&htim2, 0U);
    if (HAL_TIM_Base_Start(&htim2) != HAL_OK) { // CEN = 1: empiezan los TRGO
        adc_acq_abort();
        return false;
    }
    return true;
}

adc_acq_state_t adc_acq_state(void)
{
    return state;
}

bool adc_acq_done_pending(void)
{
    return (state == ADC_ACQ_CAPTURING) && (done_flag == 1U);
}

bool adc_acq_error_pending(void)
{
    // Con las 1024 transferencias completas los datos son válidos, haya pasado lo que haya pasado después
    if ((state != ADC_ACQ_CAPTURING) || (done_flag == 1U)) {
        return false;
    }
    return (error_flag == 1U) || ((HAL_GetTick() - start_ms) > timeout_ms);
}

void adc_acq_process(void)
{
    hardware_stop();
    done_flag = 0U;
    for (uint16_t i = 0U; i < ADC_SAMPLES; i++) {
        adc_pa4[i] = adc_dma_buf[ADC_CHANNELS * i]; // Posiciones pares: rank 1
        adc_pa1[i] = adc_dma_buf[(ADC_CHANNELS * i) + 1U]; // Impares: rank 2
    }
    state = ADC_ACQ_READY;
    joystick_resume(); // Los resultados ya están a salvo en sus dos arreglos
}

void adc_acq_abort(void)
{
    hardware_stop();
    done_flag = 0U;
    error_flag = 0U;
    state = ADC_ACQ_ERROR;
    joystick_resume();
}

bool adc_acq_get_sample(uint16_t index, uint16_t *pa4, uint16_t *pa1)
{
    if ((state != ADC_ACQ_READY) || (index >= ADC_SAMPLES)) {
        return false;
    }
    *pa4 = adc_pa4[index];
    *pa1 = adc_pa1[index];
    return true;
}

// ---- Callbacks de la HAL ------------------------------------------------

// Pines, relojes, DMA y NVIC del ADC; la llama HAL_ADC_Init()
void HAL_ADC_MspInit(ADC_HandleTypeDef *hadc)
{
    GPIO_InitTypeDef gpio = {0};

    if (hadc->Instance != ADC1) {
        return;
    }
    __HAL_RCC_ADC1_CLK_ENABLE(); // RCC->APB2ENR |= RCC_APB2ENR_ADC1EN
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE(); // ADC1 solo está conectado a DMA2

    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_1; // PA4 = IN4, PA1 = IN1
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);

    hdma_adc1.Instance                 = DMA2_Stream0;
    hdma_adc1.Init.Channel             = DMA_CHANNEL_0; // Solicitud de ADC1
    hdma_adc1.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_adc1.Init.PeriphInc           = DMA_PINC_DISABLE; // Siempre ADC1->DR
    hdma_adc1.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode                = DMA_NORMAL; // Captura finita
    hdma_adc1.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_adc1.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(hadc, DMA_Handle, hdma_adc1);

    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 1, 0); // La mayor urgencia del proyecto
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    HAL_NVIC_SetPriority(ADC_IRQn, 1, 1); // Overrun
    HAL_NVIC_EnableIRQ(ADC_IRQn);
}

// El DMA completó las 1024 transferencias
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        done_flag = 1U;
    }
}

// Overrun del ADC o error del DMA
void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        error_flag = 1U;
    }
}

// ---- Funciones privadas ------------------------------------------------

static void adc1_init(void)
{
    hadc1.Instance = ADC1;
    hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4; // 100 / 4 = 25 MHz (máximo 36)
    hadc1.Init.Resolution = ADC_RESOLUTION_12B; // CR1.RES = 00
    hadc1.Init.ScanConvMode = ENABLE; // CR1.SCAN: recorre los 2 ranks
    hadc1.Init.ContinuousConvMode = DISABLE; // Cada secuencia espera su trigger
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING; // CR2.EXTEN = 01
    hadc1.Init.ExternalTrigConv = ADC_EXTERNALTRIGCONV_T2_TRGO; // CR2.EXTSEL = 0110
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = ADC_CHANNELS; // SQR1.L = 1 (dos conversiones)
    hadc1.Init.DMAContinuousRequests = DISABLE; // CR2.DDS = 0: sin pedidos tras el último
    hadc1.Init.EOCSelection = ADC_EOC_SEQ_CONV;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        Error_Handler();
    }
    adc1_config_channel(ADC_CHANNEL_4, 1U); // PA4 primero
    adc1_config_channel(ADC_CHANNEL_1, 2U); // PA1 después
}

static void adc1_config_channel(uint32_t channel, uint32_t rank)
{
    ADC_ChannelConfTypeDef config = {0};

    config.Channel = channel;
    config.Rank = rank; // Posición en SQR3
    config.SamplingTime = ADC_SAMPLETIME_84CYCLES; // (84 + 12) / 25 MHz = 3,84 us
    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK) {
        Error_Handler();
    }
}

static void tim2_init(void)
{
    TIM_MasterConfigTypeDef master = {0};

    __HAL_RCC_TIM2_CLK_ENABLE(); // RCC->APB1ENR |= RCC_APB1ENR_TIM2EN
    tim_ticks = system_apb1_timer_hz() / ADC_FS_DEFAULT_HZ;

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 0U; // Cuenta a 100 MHz: máxima resolución de Fs
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = tim_ticks - 1U; // 5000 - 1 = 20 kHz
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) {
        Error_Handler();
    }
    master.MasterOutputTrigger = TIM_TRGO_UPDATE; // CR2.MMS = 010: TRGO en cada update
    master.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &master) != HAL_OK) {
        Error_Handler();
    }
}

// Primero se detienen los triggers; después el ADC y el DMA
static void hardware_stop(void)
{
    (void)HAL_TIM_Base_Stop(&htim2);
    (void)HAL_ADC_Stop_DMA(&hadc1); // ADON = 0 y CR2.DMA = 0
    joy_running = false;
}

// Cambia el modo del stream (normal o circular) y el bit DDS; solo con el ADC detenido
static bool dma_configure(uint32_t dma_mode, FunctionalState continuous_requests)
{
    hdma_adc1.Init.Mode = dma_mode; // DMA2_Stream0->CR.CIRC
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) {
        return false;
    }
    hadc1.Init.DMAContinuousRequests = continuous_requests;
    if (continuous_requests == ENABLE) {
        SET_BIT(hadc1.Instance->CR2, ADC_CR2_DDS); // Sigue pidiendo DMA tras la última transferencia
    } else {
        CLEAR_BIT(hadc1.Instance->CR2, ADC_CR2_DDS);
    }
    return true;
}

// TIM2 a 100 Hz -> ADC1 (PA4, PA1) -> DMA circular de 2 datos; sin interrupciones de DMA
static bool joystick_start(void)
{
    error_flag = 0U;
    if (!dma_configure(DMA_CIRCULAR, ENABLE) ||
        (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)joy_dma_buf, ADC_CHANNELS) != HAL_OK)) {
        hardware_stop();
        return false;
    }
    // Con TIM2 aún detenido: la CPU solo lee el buffer cuando redibuja la pantalla
    __HAL_DMA_DISABLE_IT(&hdma_adc1, DMA_IT_TC | DMA_IT_HT);
    __HAL_TIM_SET_AUTORELOAD(&htim2, (system_apb1_timer_hz() / ADC_JOY_FS_HZ) - 1U);
    __HAL_TIM_SET_COUNTER(&htim2, 0U);
    if (HAL_TIM_Base_Start(&htim2) != HAL_OK) {
        hardware_stop();
        return false;
    }
    joy_running = true;
    return true;
}

// Después de una captura vuelve al modo elegido; si falla, adc_acq_joystick_read() reintenta
static void joystick_resume(void)
{
    if (mode == ADC_MODE_JOYSTICK) {
        (void)joystick_start();
    }
}
