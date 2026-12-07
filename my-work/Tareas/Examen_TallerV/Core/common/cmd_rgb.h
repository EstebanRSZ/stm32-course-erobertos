// Core/common/cmd_rgb.h — comandos "rgb ..."

/* -
 * Declara la función que recibe un comando rgb ya separado por el parser y escribe la
 * respuesta con el resultado del cambio o el estado actual del LED.
 */

#ifndef CMD_RGB_H // Guarda de inclusión
#define CMD_RGB_H // Marca el archivo como ya incluido

#include <stddef.h> // Tipo size_t
#include "cmd_parser.h" // Tipo cmd_t

void cmd_rgb(const cmd_t *cmd, char *reply, size_t size); // Atiende los comandos "rgb ..."

#endif // Fin de la guarda de inclusión
