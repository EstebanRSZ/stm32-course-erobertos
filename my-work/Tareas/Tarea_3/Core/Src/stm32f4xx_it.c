/*
 * stm32f4xx_it.c
 * Rutinas de servicio de interrupción
 *
 * Cada vector solo delega en el manejador de la HAL; la HAL limpia las banderas
 * y llama al callback correspondiente, que está en main.c:
 *   TIM3_IRQHandler -> HAL_TIM_IRQHandler -> HAL_TIM_PeriodElapsedCallback (LED PA5, 250 ms)
 *
 * Los nombres deben coincidir exactamente con la tabla de vectores de
 * startup_stm32f411xx.S.
 */

#include "stm32f4xx_hal.h"

/* Handle definido en main.c */
extern TIM_HandleTypeDef htim3;

/* SysTick — mantiene la base de tiempo de la HAL */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

/* TIM3 — evento de actualización cada 250 ms para el LED PA5 */
void TIM3_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim3);
}
