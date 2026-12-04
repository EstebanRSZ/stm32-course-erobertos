/*
 * stm32f4xx_it.c
 * Cada vector solo delega en el manejador de la HAL; la HAL limpia las banderas
 * y llama al callback correspondiente:
 *   TIM1_TRG_COM_TIM11 -> HAL_TIM_IRQHandler  -> HAL_TIM_PeriodElapsedCallback (app.c)
 *   USART2             -> HAL_UART_IRQHandler -> callbacks de UART (uart_link.c)
 *   DMA1_Stream5       -> HAL_DMA_IRQHandler  -> USART2 RX
 *   DMA1_Stream6       -> HAL_DMA_IRQHandler  -> USART2 TX
 *   DMA2_Stream0       -> HAL_DMA_IRQHandler  -> HAL_ADC_ConvCpltCallback (adc_acq.c)
 *   ADC                -> HAL_ADC_IRQHandler  -> HAL_ADC_ErrorCallback (overrun)
 *   DMA1_Stream2       -> HAL_DMA_IRQHandler  -> TIM3_UP (tabla de respiración RGB)
 *   EXTI0              -> HAL_GPIO_EXTI_IRQHandler -> HAL_GPIO_EXTI_Callback (app.c)
 *   TIM1_UP_TIM10      -> HAL_TIM_IRQHandler  -> HAL_TIM_PeriodElapsedCallback (app.c)
 * Los nombres deben coincidir con la tabla de vectores de startup_stm32f411xx.S
 */
#include "stm32f4xx_hal.h"
#include "adc_acq.h" // hadc1 y hdma_adc1
#include "button.h" // htim10 y BUTTON_PIN
#include "heartbeat.h" // htim11
#include "rgb_led.h" // hdma_tim3_up
#include "uart_link.h" // huart2 y sus handles de DMA

void SysTick_Handler(void)
{
    HAL_IncTick(); // Requerido por HAL_GetTick() y los timeouts de la HAL
}

// Vector compartido con TIM1 (trigger y commutation)
void TIM1_TRG_COM_TIM11_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim11);
}

void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2); // Línea IDLE, errores y fin de transmisión
}

void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_tx);
}

void DMA2_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc1);
}

void ADC_IRQHandler(void)
{
    HAL_ADC_IRQHandler(&hadc1);
}

// TIM3_UP: sin este vector la primera interrupción del DMA caería en el Default_Handler
void DMA1_Stream2_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_tim3_up); // Limpia las banderas HT/TC; la tabla se repite sola
}

// SW del joystick (PA0)
void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(BUTTON_PIN); // Borra EXTI->PR y llama al callback
}

// Vector compartido con el update de TIM1
void TIM1_UP_TIM10_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim10); // Fin de la ventana de debounce
}
