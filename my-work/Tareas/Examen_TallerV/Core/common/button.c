// Core/common/button.c — misma lógica de la Tarea_2 (EXTI + one-pulse), con HAL y
// validando además la liberación antes de aceptar otra pulsación
#include "button.h"
#include "system.h" // Error_Handler() y reloj de los timers

#define BUTTON_PORT     GPIOA
#define DEBOUNCE_TICK_HZ 10000U // 1 tick = 0,1 ms

TIM_HandleTypeDef htim10;

static bool held = false; // true: pulsación aceptada y todavía sin liberar
static uint8_t release_count = 0U; // Ventanas seguidas con el pin en alto

static void window_start(void);
static void edge_unmask(void);

void button_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_TIM10_CLK_ENABLE(); // RCC->APB2ENR |= RCC_APB2ENR_TIM10EN

    htim10.Instance = TIM10;
    htim10.Init.Prescaler = (system_apb2_timer_hz() / DEBOUNCE_TICK_HZ) - 1U; // 10000 - 1
    htim10.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim10.Init.Period = (BUTTON_DEBOUNCE_MS * (DEBOUNCE_TICK_HZ / 1000U)) - 1U; // 300 - 1
    htim10.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim10.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&htim10) != HAL_OK) {
        Error_Handler();
    }
    SET_BIT(htim10.Instance->CR1, TIM_CR1_OPM); // One-pulse: CEN se borra solo en el update
    __HAL_TIM_CLEAR_FLAG(&htim10, TIM_FLAG_UPDATE); // El UG de la inicialización deja UIF en 1
    __HAL_TIM_ENABLE_IT(&htim10, TIM_IT_UPDATE);
    HAL_NVIC_SetPriority(TIM1_UP_TIM10_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(TIM1_UP_TIM10_IRQn);

    gpio.Pin = BUTTON_PIN;
    gpio.Mode = GPIO_MODE_IT_FALLING; // SYSCFG->EXTICR, EXTI->FTSR y EXTI->IMR
    gpio.Pull = GPIO_PULLUP; // Suelto = alto; presionado = GND
    HAL_GPIO_Init(BUTTON_PORT, &gpio);
    __HAL_GPIO_EXTI_CLEAR_IT(BUTTON_PIN); // Al activar el pull-up pudo quedar un pendiente
    HAL_NVIC_SetPriority(EXTI0_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

void button_start_debounce(void)
{
    CLEAR_BIT(EXTI->IMR, BUTTON_PIN); // Los rebotes dejan de interrumpir
    window_start();
}

/*
 * Se llama al vencer la ventana.
 *  - Sin pulsación aceptada: si el pin sigue en bajo es válida; si no, era ruido.
 *  - Con pulsación aceptada: se abren ventanas hasta ver el pin en alto dos veces seguidas.
 */
bool button_end_window(void)
{
    bool pressed = (HAL_GPIO_ReadPin(BUTTON_PORT, BUTTON_PIN) == GPIO_PIN_RESET);

    if (!held) {
        if (!pressed) {
            edge_unmask();
            return false;
        }
        held = true;
        release_count = 0U;
        window_start();
        return true;
    }
    release_count = pressed ? 0U : (uint8_t)(release_count + 1U);
    if (release_count >= BUTTON_RELEASE_WINDOWS) {
        held = false;
        edge_unmask();
    } else {
        window_start();
    }
    return false;
}

// ---- Funciones privadas ------------------------------------------------

static void window_start(void)
{
    __HAL_TIM_SET_COUNTER(&htim10, 0U);
    __HAL_TIM_ENABLE(&htim10); // CR1.CEN = 1
}

static void edge_unmask(void)
{
    __HAL_GPIO_EXTI_CLEAR_IT(BUTTON_PIN); // EXTI->PR: descarta los flancos de los rebotes
    SET_BIT(EXTI->IMR, BUTTON_PIN);
}
