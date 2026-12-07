// Core/common/joystick.h — calibración, zona muerta y escala del joystick

/* -
 * Define qué lectura del ADC corresponde a cada eje, los centros iniciales y la escala
 * de posición. Publica las cuentas crudas, las posiciones normalizadas y las funciones
 * de consulta y calibración.
 */

#ifndef JOYSTICK_H // Guarda de inclusión
#define JOYSTICK_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include <stdint.h> // Tipos enteros de tamaño fijo

// Orientación del montaje: tengo VRX -> PA4, VRY -> PA1 luego los ejes quedan intercambiados.
// 1: horizontal = PA1 y vertical = PA4; 0: horizontal = PA4 y vertical = PA1.
#define JOY_SWAP_AXES    1

// Calibración en cuentas del ADC, por eje de pantalla (X horizontal, Y vertical).
#define JOY_X_MIN        0U // X: cuenta mínima
#define JOY_X_CENTER  2064U // X: cuenta en reposo (centro)
#define JOY_X_MAX     4095U // X: cuenta máxima
#define JOY_Y_MIN        0U // Y: cuenta mínima
#define JOY_Y_CENTER  2159U // Y: cuenta en reposo (centro)
#define JOY_Y_MAX     4095U // Y: cuenta máxima

#define JOY_FULL_SCALE  1000 // Posición normalizada: -1000..+1000 por eje
#define JOY_DEADZONE      60 // 6 % alrededor del centro; solo afecta al dibujo

typedef struct { // Estado del joystick
    uint16_t raw_x; // Eje horizontal, lectura de 12 bits sin tratar
    uint16_t raw_y; // Eje vertical, lectura de 12 bits sin tratar
    int16_t x; // -1000 (izquierda) .. +1000 (derecha), con zona muerta
    int16_t y; // -1000 (abajo) .. +1000 (arriba), con zona muerta
    bool live; // false: pausado, se conserva la última lectura válida
    bool valid; // false: todavía no hubo ninguna lectura
} joystick_t; // Nombre del tipo

void joystick_update(void); // Toma la última pareja del ADC
const joystick_t *joystick_state(void); // Devuelve el estado (solo lectura)
bool joystick_calibrate_center(void); // La posición actual pasa a ser el centro (solo en RAM)
uint16_t joystick_center_x(void); // Centro actual del eje horizontal
uint16_t joystick_center_y(void); // Centro actual del eje vertical

// Función pura: cuentas del ADC -> -1000..+1000
int16_t joystick_normalize(uint16_t raw, uint16_t min, uint16_t center, uint16_t max);

#endif // Fin de la guarda de inclusión
