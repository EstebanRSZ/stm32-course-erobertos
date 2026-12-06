// Core/common/rgb_led.c — guía "DMA + PWM Breathing LED" del curso, extendida a tres colores
#include <math.h> // sinf()
#include "rgb_led.h"
#include "system.h" // Error_Handler() y reloj de los timers

#define PWM_TICK_HZ      1000000U // 100 MHz / 100 = 1 MHz
#define PWM_STEPS        1000U // ARR + 1: PWM de 1 kHz y 1000 niveles de duty
#define PWM_HZ           (PWM_TICK_HZ / PWM_STEPS)
#define BURST_REGS       4U // CCR1, CCR2, CCR3 y CCR4 por cada update
#define BREATH_MAX_STEPS ((RGB_PERIOD_MAX_MS * PWM_HZ) / 1000U) // 8000 updates
#define WAVE_SIZE        500U // Puntos de la curva de referencia (de 0 a pi)
#define PI_F             3.14159265f

DMA_HandleTypeDef hdma_tim3_up; // Global: htim3 guarda un puntero a él (guía, paso 3)
static TIM_HandleTypeDef htim3;

static uint16_t wave[WAVE_SIZE]; // Factor de respiración 0..PWM_STEPS (de 0 a pi)
// Una fila por update de TIM3: {CCR1 rojo, CCR2 sin uso, CCR3 verde, CCR4 azul}
static uint16_t breath_table[BREATH_MAX_STEPS][BURST_REGS];

static rgb_config_t config = {
    .red = 100U, .green = 0U, .blue = 50U,
    .period_ms = RGB_PERIOD_DEFAULT_MS, .mode = RGB_MODE_BREATH
};
static rgb_mode_t last_on_mode = RGB_MODE_BREATH; // Modo que recupera "rgb on"

static void wave_build(void);
static void tim3_init(void);
static void tim3_config_channel(uint32_t channel);
static uint16_t level_to_ccr(uint8_t level);
static uint32_t breath_build_table(void);
static void rgb_stop_dma(void);
static void rgb_write_ccr(uint16_t red, uint16_t green, uint16_t blue);
static bool rgb_apply(void);

void rgb_led_init(void)
{
    wave_build();
    tim3_init();
    if (!rgb_apply()) {
        Error_Handler();
    }
}

bool rgb_led_set_color(uint8_t red, uint8_t green, uint8_t blue)
{
    if ((red > RGB_LEVEL_MAX) || (green > RGB_LEVEL_MAX) || (blue > RGB_LEVEL_MAX)) {
        return false;
    }
    config.red = red;
    config.green = green;
    config.blue = blue;
    return rgb_apply();
}

bool rgb_led_set_period(uint16_t period_ms)
{
    if ((period_ms < RGB_PERIOD_MIN_MS) || (period_ms > RGB_PERIOD_MAX_MS)) {
        return false;
    }
    config.period_ms = period_ms;
    return rgb_apply();
}

bool rgb_led_set_mode(rgb_mode_t mode)
{
    if (mode >= NUM_RGB_MODES) {
        return false;
    }
    config.mode = mode;
    if (mode != RGB_MODE_OFF) {
        last_on_mode = mode;
    }
    return rgb_apply();
}

bool rgb_led_enable(void)
{
    return rgb_led_set_mode(last_on_mode);
}

const rgb_config_t *rgb_led_config(void)
{
    return &config;
}

// ---- Callbacks de la HAL ------------------------------------------------

// Relojes, pines, DMA y NVIC de TIM3; la llama HAL_TIM_PWM_Init()
void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *htim)
{
    GPIO_InitTypeDef gpio = {0};

    if (htim->Instance != TIM3) {
        return;
    }
    __HAL_RCC_TIM3_CLK_ENABLE(); // RCC->APB1ENR |= RCC_APB1ENR_TIM3EN
    __HAL_RCC_GPIOC_CLK_ENABLE(); // RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN
    __HAL_RCC_DMA1_CLK_ENABLE(); // Antes de HAL_DMA_Init() (guía, paso 3)

    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_8 | GPIO_PIN_9; // CH1, CH3 y CH4
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF2_TIM3;
    HAL_GPIO_Init(GPIOC, &gpio);

    hdma_tim3_up.Instance                 = DMA1_Stream2; // TIM3_UP: stream 2, canal 5
    hdma_tim3_up.Init.Channel             = DMA_CHANNEL_5;
    hdma_tim3_up.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_tim3_up.Init.PeriphInc           = DMA_PINC_DISABLE; // Siempre TIM3->DMAR
    hdma_tim3_up.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_tim3_up.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; // CCR de 16 bits
    hdma_tim3_up.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD; // Tabla uint16_t
    hdma_tim3_up.Init.Mode                = DMA_CIRCULAR; // La respiración se repite sola
    hdma_tim3_up.Init.Priority            = DMA_PRIORITY_MEDIUM;
    hdma_tim3_up.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_tim3_up) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(htim, hdma[TIM_DMA_ID_UPDATE], hdma_tim3_up); // Guía, paso 4

    HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 4, 0); // Solo avisa HT y TC de la tabla
    HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);
}

// ---- Funciones privadas ------------------------------------------------

/*
 * Un barrido de 0 a pi ya es una respiración completa: sube y baja (guía, paso 2).
 * Se usa sin^4 en lugar de sin: la senoidal sola llega a 0 con pendiente máxima y
 * el ojo (respuesta no lineal) casi no percibe el apagado. sin^2 suaviza ambos
 * extremos y el segundo cuadrado compensa la percepción (gamma de aproximadamente 2).
 */
static void wave_build(void)
{
    for (uint32_t i = 0U; i < WAVE_SIZE; i++) {
        float angle = ((float)i / (float)(WAVE_SIZE - 1U)) * PI_F;
        float s = sinf(angle);
        float squared = s * s;
        wave[i] = (uint16_t)((squared * squared * (float)PWM_STEPS) + 0.5f);
    }
}

static void tim3_init(void)
{
    htim3.Instance = TIM3;
    htim3.Init.Prescaler = (system_apb1_timer_hz() / PWM_TICK_HZ) - 1U; // 100 - 1 = 99
    htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim3.Init.Period = PWM_STEPS - 1U; // 1000 ticks de 1 us = 1 ms
    htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&htim3) != HAL_OK) { // Llama a HAL_TIM_PWM_MspInit()
        Error_Handler();
    }
    tim3_config_channel(TIM_CHANNEL_1);
    tim3_config_channel(TIM_CHANNEL_3);
    tim3_config_channel(TIM_CHANNEL_4);
    if ((HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK) || // CCxE = 1 y CEN = 1
        (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK) ||
        (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4) != HAL_OK)) {
        Error_Handler();
    }
}

static void tim3_config_channel(uint32_t channel)
{
    TIM_OC_InitTypeDef oc = {0};

    oc.OCMode = TIM_OCMODE_PWM1; // Alto mientras CNT < CCR
    oc.Pulse = 0U;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH; // Cátodo común: más duty, más brillo
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &oc, channel) != HAL_OK) { // Activa también OCxPE
        Error_Handler();
    }
}

// 100 % -> CCR = 1000 = ARR + 1: salida siempre en alto
static uint16_t level_to_ccr(uint8_t level)
{
    return (uint16_t)(((uint32_t)level * PWM_STEPS) / RGB_LEVEL_MAX);
}

/*
 * Duty(i) = intensidad del color * factor(i). Todos los colores usan el mismo
 * factor, así que conservan su proporción. La tabla tiene una fila por update:
 * su longitud (y no la frecuencia del PWM) fija el periodo de respiración.
 */
static uint32_t breath_build_table(void)
{
    uint32_t steps = ((uint32_t)config.period_ms * PWM_HZ) / 1000U; // 2000 ms -> 2000 filas
    uint32_t red = level_to_ccr(config.red);
    uint32_t green = level_to_ccr(config.green);
    uint32_t blue = level_to_ccr(config.blue);

    for (uint32_t i = 0U; i < steps; i++) { // steps <= BREATH_MAX_STEPS
        uint32_t factor = wave[(i * (WAVE_SIZE - 1U)) / (steps - 1U)];
        breath_table[i][0] = (uint16_t)((red * factor) / PWM_STEPS);
        breath_table[i][1] = 0U; // CCR2: PC7 no está configurado
        breath_table[i][2] = (uint16_t)((green * factor) / PWM_STEPS);
        breath_table[i][3] = (uint16_t)((blue * factor) / PWM_STEPS);
    }
    return steps;
}

// Con el contador detenido no nacen updates, así que no queda una ráfaga a medias
static void rgb_stop_dma(void)
{
    CLEAR_BIT(htim3.Instance->CR1, TIM_CR1_CEN); // __HAL_TIM_DISABLE no apaga con CCxE = 1
    __HAL_TIM_DISABLE_DMA(&htim3, TIM_DMA_UPDATE); // DIER UDE = 0
    if (hdma_tim3_up.State == HAL_DMA_STATE_BUSY) {
        (void)HAL_DMA_Abort(&hdma_tim3_up); // Espera a que EN = 0 (microsegundos)
    }
}

static void rgb_write_ccr(uint16_t red, uint16_t green, uint16_t blue)
{
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, red);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, green);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, blue);
}

// Lleva la configuración actual al hardware
static bool rgb_apply(void)
{
    bool ok = true;

    rgb_stop_dma();
    if (config.mode == RGB_MODE_STATIC) {
        rgb_write_ccr(level_to_ccr(config.red), level_to_ccr(config.green),
                      level_to_ccr(config.blue));
    } else {
        rgb_write_ccr(0U, 0U, 0U); // OFF, o punto de partida de la respiración
    }
    // UG pasa los CCR precargados a los activos y reinicia CNT (UDE = 0: no pide DMA)
    htim3.Instance->EGR = TIM_EGR_UG;

    if (config.mode == RGB_MODE_BREATH) {
        uint32_t steps = breath_build_table();
        /*
         * HAL_TIM_PWM_Start_DMA() usa la petición CC, no la de update (guía, paso 5),
         * así que se arranca a mano. DCR: ráfaga de 4 registros a partir de CCR1;
         * cada acceso del DMA a DMAR cae en el registro siguiente.
         */
        htim3.Instance->DCR = TIM_DMABASE_CCR1 | TIM_DMABURSTLENGTH_4TRANSFERS;
        ok = HAL_DMA_Start_IT(&hdma_tim3_up, (uint32_t)breath_table,
                              (uint32_t)&htim3.Instance->DMAR, steps * BURST_REGS) == HAL_OK;
        if (ok) {
            __HAL_TIM_ENABLE_DMA(&htim3, TIM_DMA_UPDATE); // DIER UDE = 1
        }
    }
    __HAL_TIM_ENABLE(&htim3); // CEN = 1
    return ok;
}
