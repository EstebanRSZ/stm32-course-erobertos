/**
 ******************************************************************************
 * @file           : main.c
 * @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
 * @brief          : Main program body
 ******************************************************************************
  * @attention
 *
 * Copyright (c) 2025 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
*/

/* Core/Src/main.c — igual para todas las etapas; no se vuelve a editar */
#include "stm32f4xx_hal.h"
#include "system.h"
#include "heartbeat.h"
#include "app.h"

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    heartbeat_init(250U);   /* conmuta cada 250 ms = parpadeo de 2 Hz */
    app_init();             /* lo provee la etapa seleccionada */

    while (1) {
        app_loop();         /* lo provee la etapa seleccionada */
    }
}

 