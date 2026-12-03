// Core/common/heartbeat.c — LED de estado de la Breadboard v2
#include "heartbeat.h"
#include "system.h"

#define HB_TICK_HZ    10000U // El contador corre a 10 kHz: 1 tick = 0,1 ms
#define HB_LED_PORT   GPIOH
#define HB_LED_PIN    GPIO_PIN_1

TIM_HandleTypeDef htim11;

void heartbeat_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOH_CLK_ENABLE(); // RCC->AHB1ENR |= RCC_AHB1ENR_GPIOHEN
    __HAL_RCC_TIM11_CLK_ENABLE(); // RCC->APB2ENR |= RCC_APB2ENR_TIM11EN

    gpio.Pin = HB_LED_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(HB_LED_PORT, &gpio);

    htim11.Instance = TIM11;
    htim11.Init.Prescaler = (system_apb2_timer_hz() / HB_TICK_HZ) - 1U; // 100 MHz / 10 kHz - 1 = 9999
    htim11.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim11.Init.Period = (HEARTBEAT_MS * (HB_TICK_HZ / 1000U)) - 1U; // 2500 - 1 = 250 ms
    htim11.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim11.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim11) != HAL_OK) {
        Error_Handler();
    }
    __HAL_TIM_CLEAR_FLAG(&htim11, TIM_FLAG_UPDATE); // El UG de la inicialización deja UIF en 1

    HAL_NVIC_SetPriority(TIM1_TRG_COM_TIM11_IRQn, 5, 0); // La menor urgencia del proyecto
    HAL_NVIC_EnableIRQ(TIM1_TRG_COM_TIM11_IRQn);
    if (HAL_TIM_Base_Start_IT(&htim11) != HAL_OK) { // UIE = 1 y CEN = 1
        Error_Handler();
    }
}

void heartbeat_toggle(void)
{
    HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN);
}
