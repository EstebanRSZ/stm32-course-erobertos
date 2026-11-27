// Core/common/heartbeat.c — parpadeo de LD2 con la interrupción de TIM2
#include "stm32f411xe.h" // Definiciones de registros del STM32F411
#include "stm32f4xx_hal.h" // Librería HAL
#include "heartbeat.h" // Prototipos y límites del heartbeat
#include "system.h" // Error_Handler()

#define HB_TIM       TIM2 // El timer que genera la interrupción del heartbeat
#define HB_TICK_HZ   10000U // El contador corre a 10 kHz: 1 tick = 0.1 ms
#define HB_LED_PORT  GPIOA // Puerto del LED
#define HB_LED_PIN   GPIO_PIN_5 // PA5: LD2

// Handle de TIM2 compartido con stm32f4xx_it.c
TIM_HandleTypeDef htim2;

static volatile uint32_t hb_period_ms; // Periodo actual de conmutación en ms

// TIM2 está en APB1: su reloj es PCLK1, o 2 x PCLK1 cuando el prescaler de APB1 no es 1
static uint32_t hb_timer_clock_hz(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq(); // Frecuencia actual de APB1
    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) { // ¿Prescaler de APB1 igual a 1?
        return pclk1; // El timer recibe PCLK1
    }
    return 2U * pclk1; // Con otro prescaler, el timer recibe el doble de PCLK1
}

// Configura el LED y TIM2 para conmutar el LED cada toggle_ms milisegundos.
// A diferencia de heartbeat_set_period(), aquí no se valida el rango.
void heartbeat_init(uint32_t toggle_ms)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración del pin, inicia en ceros

    // 1. Relojes: GPIOA para el LED, TIM2 para el timer
    __HAL_RCC_GPIOA_CLK_ENABLE(); // RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN
    __HAL_RCC_TIM2_CLK_ENABLE(); // RCC->APB1ENR |= RCC_APB1ENR_TIM2EN

    // 2. Pin del LED
    gpio.Pin   = HB_LED_PIN; // Pin PA5
    gpio.Mode  = GPIO_MODE_OUTPUT_PP; // Salida push-pull
    gpio.Pull  = GPIO_NOPULL; // Sin pull-up ni pull-down
    gpio.Speed = GPIO_SPEED_FREQ_LOW; // Baja velocidad, suficiente para un LED
    HAL_GPIO_Init(HB_LED_PORT, &gpio); // Aplica la configuración del pin

    // 3. Registros del timer
    hb_period_ms = toggle_ms; // Guardamos el periodo para poder consultarlo
    htim2.Instance               = HB_TIM; // Selecciona TIM2
    htim2.Init.Prescaler         = (hb_timer_clock_hz() / HB_TICK_HZ) - 1U; // 16 MHz / 10 kHz - 1 = 1599
    htim2.Init.CounterMode       = TIM_COUNTERMODE_UP; // Cuenta ascendente
    htim2.Init.Period            = (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U; // ARR: 10 ticks por cada ms
    htim2.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // Sin división adicional
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // El ARR nuevo se carga en el siguiente update
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) { // Configura la base de tiempo
        Error_Handler(); // Si falla, se queda aquí
    }

    // 4. Interrupción: primero el NVIC, luego arrancar el timer con su interrupción de update
    HAL_NVIC_SetPriority(TIM2_IRQn, 3, 0); // Prioridad 3: menor urgencia que USART2 y DMA (2)
    HAL_NVIC_EnableIRQ(TIM2_IRQn); // Habilita la interrupción de TIM2
    if (HAL_TIM_Base_Start_IT(&htim2) != HAL_OK) { // Habilita UIE y pone CEN = 1
        Error_Handler(); // Si falla, se queda aquí
    }
}

// Cambia el periodo del parpadeo. Devuelve false si está fuera de rango.
bool heartbeat_set_period(uint32_t toggle_ms)
{
    if ((toggle_ms < HEARTBEAT_MIN_MS) || (toggle_ms > HEARTBEAT_MAX_MS)) { // Valida el rango permitido
        return false; // Rechazar: el heartbeat debe seguir visible
    }
    hb_period_ms = toggle_ms; // Guarda el nuevo periodo
    __HAL_TIM_SET_AUTORELOAD(&htim2, (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U); // Escribe el nuevo ARR
    return true; // Cambio aceptado
}

// Devuelve el periodo de conmutación actual en ms
uint32_t heartbeat_get_period(void)
{
    return hb_period_ms; // Periodo guardado
}

// Callback de la HAL en cada evento de actualización de un timer
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == HB_TIM) { // El callback es compartido: verificamos que sea TIM2
        HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN); // Conmutamos LD2
    }
}
