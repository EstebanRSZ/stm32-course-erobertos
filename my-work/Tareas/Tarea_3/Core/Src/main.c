//******************************************************************************
// @file           : main.c
// @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
// @brief          : Main program body
//******************************************************************************
// @attention
//
// Copyright (c) 2025 STMicroelectronics.
// All rights reserved.
//
// This software is licensed under terms that can be found in the LICENSE file
// in the root directory of this software component.
// If no LICENSE file comes with this software, it is provided AS-IS.
//
//******************************************************************************

// Core/Src/main.c — igual para todas las etapas; no se vuelve a editar
#include "stm32f4xx_hal.h"  // Librería HAL de la familia STM32F4
#include "system.h" // SystemClock_Config() y Error_Handler()
#include "heartbeat.h"// LED de latido (heartbeat)
#include "app.h"// app_init() y app_loop() de la etapa seleccionada

int main(void)
{
    HAL_Init(); // Inicializa la HAL: SysTick a 1 ms y prioridades del NVIC
    SystemClock_Config();   // Reloj del sistema: HSI a 16 MHz sin PLL
    heartbeat_init(250U);   // Conmuta cada 250 ms = parpadeo de 2 Hz
    app_init();// Lo provee la etapa seleccionada

    while (1) {
        app_loop();// Lo provee la etapa seleccionada
    }
}
