// Core/common/cmd_joy.c — consulta y calibración del centro del joystick
#include <stdio.h> // snprintf()
#include <string.h> // strcmp()
#include "cmd_joy.h"
#include "joystick.h"

static void joy_status(char *reply, size_t size);

void cmd_joy(const cmd_t *cmd, char *reply, size_t size)
{
    if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) {
        joystick_update();
        joy_status(reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "cal") == 0)) {
        if (joystick_calibrate_center()) {
            (void)snprintf(reply, size, "ok: center x = %u, y = %u (until reset)",
                           (unsigned)joystick_center_x(), (unsigned)joystick_center_y());
        } else {
            (void)snprintf(reply, size, "error: release the stick and use adc mode joystick");
        }
    } else {
        (void)snprintf(reply, size, "usage: joy status | joy cal");
    }
}

static void joy_status(char *reply, size_t size)
{
    const joystick_t *joy = joystick_state();

    if (!joy->valid) {
        (void)snprintf(reply, size, "error: no joystick reading yet");
        return;
    }
    (void)snprintf(reply, size, "joy: x1 = %u, y1 = %u, center %u/%u, pos %d/%d (%s)",
                   (unsigned)joy->raw_x, (unsigned)joy->raw_y,
                   (unsigned)joystick_center_x(), (unsigned)joystick_center_y(),
                   (int)joy->x, (int)joy->y, joy->live ? "live" : "paused");
}
