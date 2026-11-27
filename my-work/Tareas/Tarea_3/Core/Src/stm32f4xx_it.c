// stm32f4xx_it.c
// Rutinas de servicio de interrupción
//
// Cada vector solo delega en el manejador de la HAL; la HAL limpia las banderas
// y llama al callback correspondiente:
//   TIM2_IRQHandler -> HAL_TIM_IRQHandler -> HAL_TIM_PeriodElapsedCallback (heartbeat.c)
//
// Las interrupciones de USART2 y DMA1 están en el app.c de cada etapa.
//
// Los nombres deben coincidir exactamente con la tabla de vectores de
// startup_stm32f411xx.S.

#include "stm32f4xx_hal.h"

// Handle de TIM2, definido en heartbeat.c
extern TIM_HandleTypeDef htim2;

// SysTick: mantiene la base de tiempo de la HAL
void SysTick_Handler(void)
{
    HAL_IncTick(); // Suma 1 ms al contador que usan HAL_GetTick() y los timeouts
}

// TIM2: evento de actualización para el LED PA5
void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim2); // Limpia UIF y llama a HAL_TIM_PeriodElapsedCallback()
}
