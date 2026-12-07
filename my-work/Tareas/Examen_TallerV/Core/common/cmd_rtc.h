// Core/common/cmd_rtc.h — comandos "rtc ..." e "i2c scan"
#ifndef CMD_RTC_H // Guarda de inclusión
#define CMD_RTC_H // Marca el archivo como ya incluido

#include <stddef.h> // Tipo size_t
#include "cmd_parser.h" // Tipo cmd_t

void cmd_rtc(const cmd_t *cmd, char *reply, size_t size); // Atiende los comandos "rtc ..."
void cmd_i2c(const cmd_t *cmd, char *reply, size_t size); // Atiende el comando "i2c scan"

#endif // CMD_RTC_H
