/* Core/common/heartbeat.c */
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "heartbeat.h"
#include "system.h"

#define HB_TIM       TIM2             /* el timer que genera la interrupción de heartbeat */
#define HB_TICK_HZ   10000U        /* el contador corre a 10 kHz: 1 tick = 0.1 ms */
#define HB_LED_PORT  GPIOA
#define HB_LED_PIN   GPIO_PIN_5    /* LD2 */

/* Handle de TIM2 compartido con stm32f4xx_it.c */
TIM_HandleTypeDef htim2;

static volatile uint32_t hb_period_ms;

/* TIM2 está en APB1: su reloj es PCLK1, o 2 x PCLK1 cuando el prescaler de APB1 no es 1 */
static uint32_t hb_timer_clock_hz(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {
        return pclk1;
    }
    return 2U * pclk1;
}

void heartbeat_init(uint32_t toggle_ms)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. Relojes: GPIOA para el LED, TIM2 para el timer */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();

    /* 2. Pin del LED */
    gpio.Pin   = HB_LED_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(HB_LED_PORT, &gpio);

    /* 3. Registros del timer */
    hb_period_ms = toggle_ms;
    htim2.Instance               = HB_TIM;
    htim2.Init.Prescaler         = (hb_timer_clock_hz() / HB_TICK_HZ) - 1U;
    htim2.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim2.Init.Period            = (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U;
    htim2.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) {
        Error_Handler();
    }

    /* 4. Interrupción: primero el NVIC, luego arrancar el timer con su interrupción de update */
    HAL_NVIC_SetPriority(TIM2_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
    if (HAL_TIM_Base_Start_IT(&htim2) != HAL_OK) {
        Error_Handler();
    }
}

bool heartbeat_set_period(uint32_t toggle_ms)
{
    if ((toggle_ms < HEARTBEAT_MIN_MS) || (toggle_ms > HEARTBEAT_MAX_MS)) {
        return false;                  /* rechazar: el heartbeat debe seguir visible */
    }
    hb_period_ms = toggle_ms;
    __HAL_TIM_SET_AUTORELOAD(&htim2, (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U);
    return true;
}

uint32_t heartbeat_get_period(void)
{
    return hb_period_ms;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == HB_TIM) {
        HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN);
    }
}
