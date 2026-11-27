/* Core/common/pwm.h — una salida PWM: TIM3 canal 1 en PA6 (Arduino D12), 1 kHz */
#ifndef PWM_H
#define PWM_H

#include <stdbool.h>
#include <stdint.h>

void     pwm_init(void);                     /* arranca la salida en 0 % */
bool     pwm_set_duty(uint32_t percent);     /* 0..100; false si no se ha arrancado */
uint32_t pwm_get_duty(void);

#endif