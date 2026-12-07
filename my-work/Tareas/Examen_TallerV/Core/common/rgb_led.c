// Core/common/rgb_led.c — guía "DMA + PWM Breathing LED" del curso, extendida a tres colores

/* -
 * Controla los tres colores con PWM de TIM3 a 1 kHz. En modo estático fija el duty de
 * cada color. En modo respiración prepara una tabla que el DMA circular recorre para
 * hacer subir y bajar el brillo.
 */

#include <math.h> // sinf()
#include "rgb_led.h" // Prototipos y tipos de este módulo
#include "system.h" // Error_Handler() y reloj de los timers

#define PWM_TICK_HZ      1000000U // 100 MHz / 100 = 1 MHz
#define PWM_STEPS        1000U // ARR + 1: PWM de 1 kHz y 1000 niveles de duty
#define PWM_HZ           (PWM_TICK_HZ / PWM_STEPS) // Frecuencia del PWM: 1 MHz / 1000 = 1 kHz
#define BURST_REGS       4U // CCR1, CCR2, CCR3 y CCR4 por cada update
#define BREATH_MAX_STEPS ((RGB_PERIOD_MAX_MS * PWM_HZ) / 1000U) // 8000 updates
#define WAVE_SIZE        500U // Puntos de la curva de referencia (de 0 a pi)
#define PI_F             3.14159265f // Número pi en float

DMA_HandleTypeDef hdma_tim3_up; // Global: htim3 guarda un puntero a él (guía, paso 3)
static TIM_HandleTypeDef htim3; // Handle de TIM3

static uint16_t wave[WAVE_SIZE]; // Factor de respiración 0..PWM_STEPS (de 0 a pi)
// Una fila por update de TIM3: {CCR1 rojo, CCR2 sin uso, CCR3 verde, CCR4 azul}
static uint16_t breath_table[BREATH_MAX_STEPS][BURST_REGS];

static rgb_config_t config = { // Configuración inicial
    .red = 100U, .green = 0U, .blue = 50U, // Color: rojo 100 %, verde 0 %, azul 50 %
    .period_ms = RGB_PERIOD_DEFAULT_MS, .mode = RGB_MODE_BREATH // 2 s por respiración, en modo respiración
};
static rgb_mode_t last_on_mode = RGB_MODE_BREATH; // Modo que recupera "rgb on"

static void wave_build(void); // Calcula la curva de brillo
static void tim3_init(void); // Configura el PWM
static void tim3_config_channel(uint32_t channel); // Configura un canal PWM
static uint16_t level_to_ccr(uint8_t level); // Porcentaje -> valor de CCR
static uint32_t breath_build_table(void); // Llena la tabla que lee el DMA
static void rgb_stop_dma(void); // Detiene las ráfagas
static void rgb_write_ccr(uint16_t red, uint16_t green, uint16_t blue); // Escribe los tres CCR
static bool rgb_apply(void); // Aplica la configuración

void rgb_led_init(void) // Inicialización del LED
{
    wave_build(); // Curva de respiración (una sola vez)
    tim3_init(); // Pines, DMA y PWM
    if (!rgb_apply()) { // Arranca con la configuración inicial
        Error_Handler(); // Si el DMA falla, se detiene
    }
}

bool rgb_led_set_color(uint8_t red, uint8_t green, uint8_t blue) // Cambia el color
{
    if ((red > RGB_LEVEL_MAX) || (green > RGB_LEVEL_MAX) || (blue > RGB_LEVEL_MAX)) { // ¿Algún color pasa de 100?
        return false; // Se rechaza
    }
    config.red = red; // Guarda rojo
    config.green = green; // Guarda verde
    config.blue = blue; // Guarda azul
    return rgb_apply(); // Lo lleva al hardware
}

bool rgb_led_set_period(uint16_t period_ms) // Cambia el periodo
{
    if ((period_ms < RGB_PERIOD_MIN_MS) || (period_ms > RGB_PERIOD_MAX_MS)) { // ¿Fuera de 500..8000 ms?
        return false; // Se rechaza
    }
    config.period_ms = period_ms; // Guarda el periodo
    return rgb_apply(); // Lo lleva al hardware
}

bool rgb_led_set_mode(rgb_mode_t mode) // Cambia el modo
{
    if (mode >= NUM_RGB_MODES) { // ¿Modo inexistente?
        return false; // Se rechaza
    }
    config.mode = mode; // Guarda el modo
    if (mode != RGB_MODE_OFF) { // Si es un modo encendido...
        last_on_mode = mode; // ...se recuerda para "rgb on"
    }
    return rgb_apply(); // Lo lleva al hardware
}

bool rgb_led_enable(void) // Enciende de nuevo
{
    return rgb_led_set_mode(last_on_mode); // Usa el último modo encendido
}

const rgb_config_t *rgb_led_config(void) // Consulta de la configuración
{
    return &config; // Puntero a la configuración
}

// ---- Callbacks de la HAL ------------------------------------------------

// Relojes, pines, DMA y NVIC de TIM3; la llama HAL_TIM_PWM_Init()
void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *htim)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    if (htim->Instance != TIM3) { // Solo TIM3
        return; // Sale si es otro
    }
    __HAL_RCC_TIM3_CLK_ENABLE(); // Da reloj a TIM3 (RCC->APB1ENR, bit TIM3EN)
    __HAL_RCC_GPIOC_CLK_ENABLE(); // Da reloj al puerto C (RCC->AHB1ENR, bit GPIOCEN)
    __HAL_RCC_DMA1_CLK_ENABLE(); // Antes de HAL_DMA_Init() (guía, paso 3)

    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_8 | GPIO_PIN_9; // CH1, CH3 y CH4
    gpio.Mode = GPIO_MODE_AF_PP; // Función alternativa push-pull: el timer maneja el pin
    gpio.Pull = GPIO_NOPULL; // Sin pull
    gpio.Speed = GPIO_SPEED_FREQ_LOW; // Basta para un PWM de 1 kHz
    gpio.Alternate = GPIO_AF2_TIM3; // AF2 = TIM3
    HAL_GPIO_Init(GPIOC, &gpio); // Aplica en el puerto C

    hdma_tim3_up.Instance                 = DMA1_Stream2; // TIM3_UP: stream 2, canal 5
    hdma_tim3_up.Init.Channel             = DMA_CHANNEL_5; // Canal 5 del stream
    hdma_tim3_up.Init.Direction           = DMA_MEMORY_TO_PERIPH; // De la memoria al timer
    hdma_tim3_up.Init.PeriphInc           = DMA_PINC_DISABLE; // Siempre escribe en el mismo registro del timer (TIM3->DMAR)
    hdma_tim3_up.Init.MemInc              = DMA_MINC_ENABLE; // Avanza por la tabla
    hdma_tim3_up.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; // CCR de 16 bits
    hdma_tim3_up.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD; // Tabla uint16_t
    hdma_tim3_up.Init.Mode                = DMA_CIRCULAR; // La respiración se repite sola
    hdma_tim3_up.Init.Priority            = DMA_PRIORITY_MEDIUM; // Prioridad media
    hdma_tim3_up.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // Sin FIFO
    if (HAL_DMA_Init(&hdma_tim3_up) != HAL_OK) { // Escribe la configuración del DMA
        Error_Handler(); // Si falla, se detiene
    }
    __HAL_LINKDMA(htim, hdma[TIM_DMA_ID_UPDATE], hdma_tim3_up); // Guía, paso 4

    HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 4, 0); // Solo avisa HT y TC de la tabla
    HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn); // Habilita la interrupción del stream en el NVIC
}

// ---- Funciones privadas ------------------------------------------------

// Un barrido de 0 a pi ya es una respiración completa: sube y baja (guía, paso 2).
// Se usa sin^4 en lugar de sin: la senoidal sola llega a 0 con pendiente máxima y
// el ojo (respuesta no lineal) casi no percibe el apagado. sin^2 suaviza ambos
// extremos y el segundo cuadrado compensa la percepción (gamma de aproximadamente 2).
static void wave_build(void)
{
    for (uint32_t i = 0U; i < WAVE_SIZE; i++) { // 500 puntos
        float angle = ((float)i / (float)(WAVE_SIZE - 1U)) * PI_F; // Ángulo de 0 a pi proporcional a i
        float s = sinf(angle); // Seno del ángulo
        float squared = s * s; // seno al cuadrado
        wave[i] = (uint16_t)((squared * squared * (float)PWM_STEPS) + 0.5f); // sin^4 escalado a 0..1000; + 0.5 redondea
    }
}

static void tim3_init(void) // Configura TIM3 como generador PWM
{
    htim3.Instance = TIM3; // El handle corresponde a TIM3
    htim3.Init.Prescaler = (system_apb1_timer_hz() / PWM_TICK_HZ) - 1U; // Prescaler: 100 MHz / 1 MHz - 1 = 99, el contador avanza cada 1 us
    htim3.Init.CounterMode = TIM_COUNTERMODE_UP; // Cuenta hacia arriba
    htim3.Init.Period = PWM_STEPS - 1U; // 1000 ticks de 1 us = 1 ms
    htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1; // Sin división adicional
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // Cambios de ARR se aplican al final del periodo
    if (HAL_TIM_PWM_Init(&htim3) != HAL_OK) { // Llama a HAL_TIM_PWM_MspInit()
        Error_Handler(); // Si falla, se detiene
    }
    tim3_config_channel(TIM_CHANNEL_1); // Canal 1: rojo
    tim3_config_channel(TIM_CHANNEL_3); // Canal 3: verde
    tim3_config_channel(TIM_CHANNEL_4); // Canal 4: azul
    if ((HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK) || // Enciende la salida PWM del canal 1 y el timer
        (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK) || // Arranca el canal 3
        (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4) != HAL_OK)) { // Arranca el canal 4
        Error_Handler(); // Si alguno falla, se detiene
    }
}

static void tim3_config_channel(uint32_t channel) // Configura un canal de TIM3 en PWM
{
    TIM_OC_InitTypeDef oc = {0}; // Configuración de comparación de salida

    oc.OCMode = TIM_OCMODE_PWM1; // Alto mientras CNT < CCR
    oc.Pulse = 0U; // Duty inicial 0 (apagado)
    oc.OCPolarity = TIM_OCPOLARITY_HIGH; // Cátodo común: más duty, más brillo
    oc.OCFastMode = TIM_OCFAST_DISABLE; // Sin modo rápido
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &oc, channel) != HAL_OK) { // Activa también OCxPE
        Error_Handler(); // Si falla, se detiene
    }
}

// 100 % -> CCR = 1000 = ARR + 1: salida siempre en alto
static uint16_t level_to_ccr(uint8_t level) // Convierte 0..100 % a 0..1000
{
    return (uint16_t)(((uint32_t)level * PWM_STEPS) / RGB_LEVEL_MAX); // level * 1000 / 100
}

// Duty(i) = intensidad del color * factor(i). Todos los colores usan el mismo
// factor, así que conservan su proporción. La tabla tiene una fila por update:
// su longitud (y no la frecuencia del PWM) fija el periodo de respiración.
static uint32_t breath_build_table(void) // Calcula la tabla según color y periodo
{
    uint32_t steps = ((uint32_t)config.period_ms * PWM_HZ) / 1000U; // 2000 ms -> 2000 filas
    uint32_t red = level_to_ccr(config.red); // CCR máximo del rojo
    uint32_t green = level_to_ccr(config.green); // CCR máximo del verde
    uint32_t blue = level_to_ccr(config.blue); // CCR máximo del azul

    for (uint32_t i = 0U; i < steps; i++) { // Una fila por cada ms del periodo
        uint32_t factor = wave[(i * (WAVE_SIZE - 1U)) / (steps - 1U)]; // Punto de la curva que corresponde a esta fila
        breath_table[i][0] = (uint16_t)((red * factor) / PWM_STEPS); // Rojo escalado por la curva
        breath_table[i][1] = 0U; // CCR2: PC7 no está configurado
        breath_table[i][2] = (uint16_t)((green * factor) / PWM_STEPS); // Verde escalado
        breath_table[i][3] = (uint16_t)((blue * factor) / PWM_STEPS); // Azul escalado
    }
    return steps; // Número de filas generadas
}

// Con el contador detenido no nacen updates, así que no queda una ráfaga a medias
static void rgb_stop_dma(void) // Detiene TIM3 y el DMA
{
    CLEAR_BIT(htim3.Instance->CR1, TIM_CR1_CEN); // Detiene el contador (bit CEN); la macro de la HAL no lo apaga si hay canales activos
    __HAL_TIM_DISABLE_DMA(&htim3, TIM_DMA_UPDATE); // El timer deja de pedir datos al DMA (bit UDE = 0)
    if (hdma_tim3_up.State == HAL_DMA_STATE_BUSY) { // ¿Hay una transferencia en curso?
        (void)HAL_DMA_Abort(&hdma_tim3_up); // Cancela el DMA y espera a que quede apagado (microsegundos)
    }
}

static void rgb_write_ccr(uint16_t red, uint16_t green, uint16_t blue) // Escribe el duty de los tres colores
{
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, red); // CCR1: rojo
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, green); // CCR3: verde
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, blue); // CCR4: azul
}

// Lleva la configuración actual al hardware
static bool rgb_apply(void)
{
    bool ok = true; // Resultado

    rgb_stop_dma(); // Detiene antes de cambiar
    if (config.mode == RGB_MODE_STATIC) { // ¿Color fijo?
        rgb_write_ccr(level_to_ccr(config.red), level_to_ccr(config.green), // Escribe el color directamente
                      level_to_ccr(config.blue)); // Componente azul
    } else {
        rgb_write_ccr(0U, 0U, 0U); // OFF, o punto de partida de la respiración
    }
    // UG pasa los CCR precargados a los activos y reinicia CNT (UDE = 0: no pide DMA)
    htim3.Instance->EGR = TIM_EGR_UG; // Fuerza un update (UG): los CCR nuevos entran en vigor y el contador vuelve a 0

    if (config.mode == RGB_MODE_BREATH) { // Solo en respiración se usa el DMA
        uint32_t steps = breath_build_table(); // Genera la tabla
        // HAL_TIM_PWM_Start_DMA() usa la petición CC, no la de update (guía, paso 5),
        // así que se arranca a mano. DCR: ráfaga de 4 registros a partir de CCR1;
        // cada acceso del DMA a DMAR cae en el registro siguiente.
        htim3.Instance->DCR = TIM_DMABASE_CCR1 | TIM_DMABURSTLENGTH_4TRANSFERS; // Configura la ráfaga: cada pedido escribe 4 registros seguidos desde CCR1
        ok = HAL_DMA_Start_IT(&hdma_tim3_up, (uint32_t)breath_table, // DMA: de la tabla...
                              (uint32_t)&htim3.Instance->DMAR, steps * BURST_REGS) == HAL_OK; // ...al registro DMAR, filas * 4 datos
        if (ok) { // Si el DMA arrancó...
            __HAL_TIM_ENABLE_DMA(&htim3, TIM_DMA_UPDATE); // En cada desborde el timer pide datos al DMA (bit UDE = 1)
        }
    }
    __HAL_TIM_ENABLE(&htim3); // Arranca el timer (bit CEN)
    return ok; // Informa el resultado
}
