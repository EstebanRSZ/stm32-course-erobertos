// Core/common/rgb_led.h — LED RGB: TIM3 en PWM y respiración con ráfagas DMA en cada update

/* -
 * Define los modos apagado, respiración y estático, junto con los límites de intensidad
 * y periodo. Declara cómo consultar o cambiar el RGB y expone el handle de su DMA para
 * la interrupción.
 */

#ifndef RGB_LED_H // Guarda de inclusión
#define RGB_LED_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include <stdint.h> // Tipos enteros de tamaño fijo
#include "stm32f4xx_hal.h" // Tipo DMA_HandleTypeDef

#define RGB_LEVEL_MAX        100U // Intensidad por color, en porcentaje
#define RGB_PERIOD_MIN_MS    500U // Periodo de respiración mínimo (ms)
#define RGB_PERIOD_MAX_MS   8000U // Limita la tabla a 64 KB de RAM
#define RGB_PERIOD_DEFAULT_MS 2000U // Periodo al encender (ms)

typedef enum { // Modos de la salida
    RGB_MODE_OFF, // Apagado
    RGB_MODE_BREATH, // Respiración: el DMA actualiza los CCR
    RGB_MODE_STATIC, // Color fijo: la CPU escribe los CCR una sola vez
    NUM_RGB_MODES // Cantidad de modos
} rgb_mode_t; // Nombre del tipo

typedef struct { // Configuración elegida por el usuario
    uint8_t red; // 0..100
    uint8_t green; // 0..100
    uint8_t blue; // 0..100
    uint16_t period_ms; // Duración de una respiración completa
    rgb_mode_t mode; // Modo actual
} rgb_config_t; // Nombre del tipo

extern DMA_HandleTypeDef hdma_tim3_up; // Usado por stm32f4xx_it.c

void rgb_led_init(void); // Configura PC6/PC8/PC9, TIM3 y DMA1 Stream2, y arranca la respiración

// Aplican el cambio de inmediato; devuelven false si el valor está fuera de rango o falla el DMA
bool rgb_led_set_color(uint8_t red, uint8_t green, uint8_t blue);
bool rgb_led_set_period(uint16_t period_ms); // Cambia la duración de la respiración
bool rgb_led_set_mode(rgb_mode_t mode); // OFF apaga; BREATH o STATIC encienden
bool rgb_led_enable(void); // Vuelve al último modo encendido

const rgb_config_t *rgb_led_config(void); // Devuelve la configuración (solo lectura)

#endif // Fin de la guarda de inclusión
