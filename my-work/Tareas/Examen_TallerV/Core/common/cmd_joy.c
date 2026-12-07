// Core/common/cmd_joy.c — consulta y calibración del centro del joystick

/* -
 * Atiende joy status y joy cal. El primero muestra las lecturas, los centros y la
 * posición del joystick. El segundo pide guardar la lectura actual como centro y reporta
 * si pudo hacerlo.
 */

#include <stdio.h> // snprintf()
#include <string.h> // strcmp()
#include "cmd_joy.h" // Prototipo cmd_joy()
#include "joystick.h" // Lectura y calibración del joystick

static void joy_status(char *reply, size_t size); // Arma la respuesta de "joy status"

void cmd_joy(const cmd_t *cmd, char *reply, size_t size) // Atiende el comando "joy"
{
    if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) { // ¿"status"?
        joystick_update(); // Toma una lectura fresca
        joy_status(reply, size); // La muestra
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "cal") == 0)) { // ¿"cal"?
        if (joystick_calibrate_center()) { // Toma la posición actual como centro
            (void)snprintf(reply, size, "ok: center x = %u, y = %u (until reset)", // Confirma el nuevo centro
                           (unsigned)joystick_center_x(), (unsigned)joystick_center_y()); // Valores guardados
        } else { // No se pudo calibrar
            (void)snprintf(reply, size, "error: release the stick and use adc mode joystick"); // Mensaje de error
        }
    } else { // Ninguna forma válida
        (void)snprintf(reply, size, "usage: joy status | joy cal"); // Explica el uso
    }
}

static void joy_status(char *reply, size_t size) // Escribe lecturas, centro y posición
{
    const joystick_t *joy = joystick_state(); // Estado del joystick

    if (!joy->valid) { // ¿Nunca hubo lectura?
        (void)snprintf(reply, size, "error: no joystick reading yet"); // Mensaje de error
        return; // Termina
    }
    (void)snprintf(reply, size, "joy: x1 = %u, y1 = %u, center %u/%u, pos %d/%d (%s)", // Formato de la respuesta
                   (unsigned)joy->raw_x, (unsigned)joy->raw_y, // Cuentas crudas del ADC
                   (unsigned)joystick_center_x(), (unsigned)joystick_center_y(), // Centro calibrado
                   (int)joy->x, (int)joy->y, joy->live ? "live" : "paused"); // Posición -1000..1000 y si se está actualizando
}
