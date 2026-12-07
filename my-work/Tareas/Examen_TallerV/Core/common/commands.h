// Core/common/commands.h — qué hace cada comando

/* -
 * Declara commands_execute(), que recibe un comando, escribe su respuesta en un buffer e
 * indica si ya se puede mostrar el prompt de la terminal.
 */

#ifndef COMMANDS_H // Guarda de inclusión
#define COMMANDS_H // Marca el archivo como ya incluido

#include <stdbool.h> // bool
#include <stddef.h> // size_t
#include "cmd_parser.h" // Tipo cmd_t

// Ejecuta 'cmd' y escribe la respuesta (sin salto de línea final) en 'reply'.
// Devuelve false si el prompt debe esperar porque sigue una salida larga.
bool commands_execute(const cmd_t *cmd, char *reply, size_t reply_size); // Prototipo del ejecutor de comandos

#endif // Fin de la guarda de inclusión
