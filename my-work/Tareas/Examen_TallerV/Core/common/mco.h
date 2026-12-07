// Core/common/mco.h — salida de reloj MCO1 en PA8 y oscilador LSE

/* -
 * Define las fuentes que se pueden sacar por MCO1 y sus divisores válidos. Declara cómo
 * seleccionar la señal, consultar la frecuencia de PA8 y verificar si el LSE está listo.
 */

#ifndef MCO_H // Guarda de inclusión: evita incluir el archivo dos veces
#define MCO_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include <stdint.h> // Tipos enteros de tamaño fijo

#define MCO_DIV_MIN  1U // Divisor mínimo que permite MCO1
#define MCO_DIV_MAX  5U // Divisor máximo que permite MCO1

// Señales que se pueden sacar por MCO1
typedef enum {
    MCO_SRC_HSI, // Oscilador interno de 16 MHz
    MCO_SRC_LSE, // Cristal de 32,768 kHz
    MCO_SRC_PLL, // Salida del PLL principal (100 MHz)
    NUM_MCO_SRC // Cantidad de fuentes (sirve para validar y dimensionar tablas)
} mco_source_t; // Nombre del tipo enumerado

void mco_init(void); // Enciende el LSE (sin esperar) y deja PLL/5 en PA8
bool mco_set_source(mco_source_t source); // false si la fuente no está lista
bool mco_set_div(uint32_t div); // false si div está fuera de 1..5
mco_source_t mco_get_source(void); // Devuelve la fuente seleccionada
uint32_t mco_get_div(void); // Devuelve el divisor seleccionado
uint32_t mco_get_output_hz(void); // Frecuencia nominal esperada en PA8
bool mco_lse_ready(void); // true si el cristal LSE ya está oscilando
const char *mco_source_name(mco_source_t source); // Texto de la fuente: "HSI", "LSE" o "PLL"

#endif // Fin de la guarda de inclusión
