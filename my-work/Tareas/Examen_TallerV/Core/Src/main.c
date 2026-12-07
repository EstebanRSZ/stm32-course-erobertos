// ******************************************************************************
// @file           : main.c
// @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
// @brief          : Examen Taller V. Arranque del sistema; la aplicación (FSM) está en Core/app/app.c
// ******************************************************************************
#include "stm32f4xx_hal.h" // Librería HAL de la familia STM32F4
#include "system.h" // SystemClock_Config()
#include "app.h" // app_init() y app_loop()

int main(void) // Punto de entrada: aquí empieza el programa después del reset
{
    HAL_Init(); // SysTick a 1 ms, prioridades del NVIC y caché de la Flash
    SystemClock_Config(); // SYSCLK = 100 MHz (HSI + PLL)
    app_init(); // Periféricos de la aplicación

    while (1) { // Lazo infinito: el programa nunca termina
        app_loop(); // Una pasada de la FSM, sin bloqueos
    }
}
