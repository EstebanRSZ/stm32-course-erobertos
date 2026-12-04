// Core/common/joystick.h — calibración, zona muerta y escala del joystick
#ifndef JOYSTICK_H
#define JOYSTICK_H

#include <stdbool.h>
#include <stdint.h>

// Calibración en cuentas del ADC. Centros: medidos el 2026-12-03 (PA4 ~2159, PA1 ~2064 con
// los cables sin cruzar); verificar con "joy status" y ajustar. Después del cruce X = PA4.
#define JOY_X_MIN        0U
#define JOY_X_CENTER  2064U
#define JOY_X_MAX     4095U
#define JOY_Y_MIN        0U
#define JOY_Y_CENTER  2159U
#define JOY_Y_MAX     4095U

#define JOY_FULL_SCALE  1000 // Posición normalizada: -1000..+1000 por eje
#define JOY_DEADZONE      60 // 6 % alrededor del centro; solo afecta al dibujo

typedef struct {
    uint16_t raw_x; // PA4, lectura de 12 bits sin tratar
    uint16_t raw_y; // PA1, lectura de 12 bits sin tratar
    int16_t x; // -1000 (izquierda) .. +1000 (derecha), con zona muerta
    int16_t y; // -1000 (abajo) .. +1000 (arriba), con zona muerta
    bool live; // false: pausado, se conserva la última lectura válida
    bool valid; // false: todavía no hubo ninguna lectura
} joystick_t;

void joystick_update(void); // Toma la última pareja del ADC
const joystick_t *joystick_state(void);
bool joystick_calibrate_center(void); // La posición actual pasa a ser el centro (solo en RAM)
uint16_t joystick_center_x(void);
uint16_t joystick_center_y(void);

// Función pura: cuentas del ADC -> -1000..+1000
int16_t joystick_normalize(uint16_t raw, uint16_t min, uint16_t center, uint16_t max);

#endif // JOYSTICK_H
