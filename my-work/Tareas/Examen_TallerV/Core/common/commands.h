// Core/common/commands.h — qué hace cada comando
#ifndef COMMANDS_H // Guarda de inclusión
#define COMMANDS_H // Marca el archivo como ya incluido

#include <stddef.h> // size_t
#include "cmd_parser.h" // Tipo cmd_t

// Ejecuta 'cmd' y escribe la respuesta (una línea, sin salto de línea) en 'reply'
void commands_execute(const cmd_t *cmd, char *reply, size_t reply_size);

#endif // COMMANDS_H
