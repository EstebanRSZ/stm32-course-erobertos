// Core/common/button.h — pulsador SW del joystick (PA0, EXTI0) con debounce por TIM10

/* -
 * Declara cómo inicializar el pulsador y validar una pulsación. Define el pin PA0, la
 * ventana de 30 ms, las dos ventanas de liberación y el handle de TIM10 que usa la
 * interrupción.
 */

#ifndef BUTTON_H // Guarda de inclusión
#define BUTTON_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include "stm32f4xx_hal.h" // Tipos y constantes de GPIO y TIM

#define BUTTON_PIN          GPIO_PIN_0 // PA0
#define BUTTON_DEBOUNCE_MS  30U // Ventana de TIM10
#define BUTTON_RELEASE_WINDOWS 2U // Ventanas seguidas en alto para aceptar la liberación

extern TIM_HandleTypeDef htim10; // Usado por stm32f4xx_it.c

void button_init(void); // PA0 con pull-up y EXTI0; TIM10 en one-pulse

// Acciones de los estados de la FSM
void button_start_debounce(void); // Enmascara EXTI0 y abre la ventana
bool button_end_window(void); // true una sola vez por pulsación confirmada

#endif // Fin de la guarda de inclusión
