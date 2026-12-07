// Core/common/cmd_parser.h — separa una línea de texto en un comando y sus argumentos

/* -
 * Define los identificadores de los comandos y la estructura cmd_t con el nombre, los
 * argumentos y el indicador de exceso de argumentos. Declara la función que convierte
 * una línea en esa estructura.
 */

#ifndef CMD_PARSER_H // Guarda de inclusión
#define CMD_PARSER_H // Marca el archivo como ya incluido

#include <stdbool.h> // bool, true y false
#include <stdint.h> // uint8_t

#define CMD_MAX_ARGS  4U // Máximo de argumentos después del nombre del comando

// Identificador de cada comando (la primera palabra)
typedef enum {
    CMD_HELP, // Lista los comandos
    CMD_CLOCK, // Reporta las frecuencias del árbol de reloj
    CMD_MCO, // Controla la salida MCO1
    CMD_ADC, // Captura y lectura de las señales
    CMD_RTC, // Fecha y hora del DS1307
    CMD_I2C, // Búsqueda de dispositivos en el bus I2C1
    CMD_RGB, // LED RGB y efecto de respiración
    CMD_JOY, // Consulta y calibración del joystick
    CMD_UNKNOWN // El comando no está en la tabla
} cmd_id_t; // Nombre del tipo enumerado

// Resultado de interpretar una línea
typedef struct {
    cmd_id_t    id; // Cuál comando es; CMD_UNKNOWN si no está en la tabla
    const char *name; // La primera palabra, tal como se escribió
    uint8_t     argc; // Número de argumentos después del nombre
    const char *argv[CMD_MAX_ARGS]; // Los argumentos, cada uno terminado en '\0'
    bool        too_many_args; // true si se superó CMD_MAX_ARGS
} cmd_t; // Nombre del tipo: comando ya interpretado

// Separa 'line' sobre sí misma: los separadores pasan a ser '\0'. Devuelve false si la línea está vacía.
bool cmd_parse(char *line, cmd_t *cmd); // Prototipo de la función que interpreta la línea

#endif // Fin de la guarda de inclusión
