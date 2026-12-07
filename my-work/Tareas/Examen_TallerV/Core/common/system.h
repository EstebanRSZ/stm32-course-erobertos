// Core/common/system.h — reloj del sistema y manejo de errores
#ifndef SYSTEM_H // Guarda de inclusión: evita incluir el archivo dos veces
#define SYSTEM_H // Marca el archivo como ya incluido

#include <stdint.h> // Tipos enteros de tamaño fijo (uint32_t)

void SystemClock_Config(void); // SYSCLK = 100 MHz con HSI + PLL
uint32_t system_apb1_timer_hz(void); // Reloj que reciben TIM2..TIM5
uint32_t system_apb2_timer_hz(void); // Reloj que reciben TIM1 y TIM9..TIM11
void Error_Handler(void); // Deshabilita las interrupciones y se queda en un lazo infinito

#endif // SYSTEM_H
