// Core/common/pwm.h — una salida PWM: TIM3 canal 1 en PA6 (Arduino D12), 1 kHz
#ifndef PWM_H // Guarda de inclusión
#define PWM_H // Marca el archivo como ya incluido

#include <stdbool.h> // bool
#include <stdint.h> // uint32_t

void     pwm_init(void); // Arranca la salida en 0 %
bool     pwm_set_duty(uint32_t percent); // 0..100; false si está fuera de rango o no se ha arrancado
uint32_t pwm_get_duty(void); // Devuelve el último duty en porcentaje

#endif // PWM_H
