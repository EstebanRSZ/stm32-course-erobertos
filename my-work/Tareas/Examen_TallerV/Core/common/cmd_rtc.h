// Core/common/cmd_rtc.h — comandos "rtc ..." e "i2c scan"
#ifndef CMD_RTC_H
#define CMD_RTC_H

#include <stddef.h>
#include "cmd_parser.h"

void cmd_rtc(const cmd_t *cmd, char *reply, size_t size);
void cmd_i2c(const cmd_t *cmd, char *reply, size_t size);

#endif // CMD_RTC_H
