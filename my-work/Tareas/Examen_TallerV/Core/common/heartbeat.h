// Core/common/heartbeat.h — LED de estado en PH1, temporizado por TIM11
#ifndef HEARTBEAT_H
#define HEARTBEAT_H

#include "stm32f4xx_hal.h"

#define HEARTBEAT_MS  250U // El LED cambia de estado cada 250 ms

extern TIM_HandleTypeDef htim11; // Usado por stm32f4xx_it.c

void heartbeat_init(void); // Configura PH1 y TIM11, y arranca el timer
void heartbeat_toggle(void); // Conmuta el LED

#endif // HEARTBEAT_H
