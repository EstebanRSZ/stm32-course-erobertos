// Core/common/cmd_joy.h — comando "joy"
#ifndef CMD_JOY_H
#define CMD_JOY_H

#include <stddef.h>
#include "cmd_parser.h"

void cmd_joy(const cmd_t *cmd, char *reply, size_t size); // "joy status" y "joy cal"

#endif // CMD_JOY_H
