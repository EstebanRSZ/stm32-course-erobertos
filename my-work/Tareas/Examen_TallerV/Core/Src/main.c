// ******************************************************************************
// @file           : main.c
// @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
// @brief          : Examen Taller V
// ******************************************************************************
#include "stm32f4xx_hal.h" // Librería HAL de la familia STM32F4
#include "system.h" // SystemClock_Config()
#include "app.h" // app_init() y app_loop()

int main(void) // Inicio del Programa
{
    HAL_Init(); // Inicializamos la librería HAL
    SystemClock_Config(); // Configuramos el reloj del microcontrolador y los buses de periféricos
    app_init(); // Periféricos de la aplicación

    while (1) { // Lazo infinito: el programa nunca termina
        app_loop(); // Una pasada de la FSM, sin bloqueos
    }
}
