// Core/common/heartbeat.h — LED de estado en PH1, temporizado por TIM11

/* -
 * Publica el intervalo de 250 ms, las funciones para inicializar y conmutar el LED de
 * estado y el handle de TIM11 que necesita el vector de interrupción.
 */

#ifndef HEARTBEAT_H // Guarda de inclusión: evita incluir el archivo dos veces
#define HEARTBEAT_H // Marca el archivo como ya incluido

#include "stm32f4xx_hal.h" // Tipo TIM_HandleTypeDef

#define HEARTBEAT_MS  250U // El LED cambia de estado cada 250 ms

extern TIM_HandleTypeDef htim11; // Handle de TIM11, definido en heartbeat.c y usado por stm32f4xx_it.c

void heartbeat_init(void); // Configura PH1 y TIM11, y arranca el timer
void heartbeat_toggle(void); // Conmuta el LED

#endif // Fin de la guarda de inclusión
