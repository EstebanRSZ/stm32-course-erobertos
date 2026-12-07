// Core/common/cmd_joy.h — comando "joy"

/* -
 * Declara la función que recibe un comando joy ya separado por el parser y escribe la
 * respuesta de consulta o calibración para el usuario.
 */

#ifndef CMD_JOY_H // Guarda de inclusión
#define CMD_JOY_H // Marca el archivo como ya incluido

#include <stddef.h> // Tipo size_t
#include "cmd_parser.h" // Tipo cmd_t

void cmd_joy(const cmd_t *cmd, char *reply, size_t size); // "joy status" y "joy cal"

#endif // Fin de la guarda de inclusión
