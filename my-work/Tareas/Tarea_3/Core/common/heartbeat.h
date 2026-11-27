// Core/common/heartbeat.h — LED de latido manejado por TIM2
#ifndef HEARTBEAT_H // Guarda de inclusión
#define HEARTBEAT_H // Marca el archivo como ya incluido

#include <stdbool.h> // bool
#include <stdint.h> // uint32_t

#define HEARTBEAT_MIN_MS    50U // Periodo de conmutación mínimo permitido (ms)
#define HEARTBEAT_MAX_MS  5000U // Periodo de conmutación máximo permitido (ms)

void     heartbeat_init(uint32_t toggle_ms); // Configura el LED y TIM2, y arranca el parpadeo
bool     heartbeat_set_period(uint32_t toggle_ms); // Lo usa el comando "blink" desde la Etapa 2
uint32_t heartbeat_get_period(void); // Devuelve el periodo actual en ms

#endif // HEARTBEAT_H
