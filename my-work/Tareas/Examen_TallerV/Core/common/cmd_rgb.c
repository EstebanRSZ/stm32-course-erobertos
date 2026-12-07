// Core/common/cmd_rgb.c — valida los argumentos y llama al driver del LED RGB

/* -
 * Interpreta los comandos de color, periodo, modo, encendido y apagado del RGB.
 * Comprueba los argumentos, llama al driver del LED y prepara la respuesta para la
 * terminal.
 */

#include <stdio.h> // snprintf()
#include <stdlib.h> // strtol()
#include <string.h> // strcmp()
#include "cmd_rgb.h" // Prototipo cmd_rgb()
#include "rgb_led.h" // Driver del LED RGB

static void rgb_color(const cmd_t *cmd, char *reply, size_t size); // "rgb color"
static void rgb_period(const char *arg, char *reply, size_t size); // "rgb period"
static void rgb_mode(rgb_mode_t mode, char *reply, size_t size); // "rgb mode", "rgb off"
static void rgb_report(const char *prefix, char *reply, size_t size); // Escribe la configuración actual
static bool parse_number(const char *text, uint32_t min, uint32_t max, uint32_t *value); // Convierte y valida un número

void cmd_rgb(const cmd_t *cmd, char *reply, size_t size) // Elige la acción según los argumentos
{
    if ((cmd->argc == 4U) && (strcmp(cmd->argv[0], "color") == 0)) { // ¿"color r g b"?
        rgb_color(cmd, reply, size); // Cambia el color
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "period") == 0)) { // ¿"period ms"?
        rgb_period(cmd->argv[1], reply, size); // Cambia el periodo
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "mode") == 0) && // ¿"mode"...
               (strcmp(cmd->argv[1], "breath") == 0)) { // ..."breath"?
        rgb_mode(RGB_MODE_BREATH, reply, size); // Activa la respiración
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "mode") == 0) && // ¿"mode"...
               (strcmp(cmd->argv[1], "static") == 0)) { // ..."static"?
        rgb_mode(RGB_MODE_STATIC, reply, size); // Color fijo
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "off") == 0)) { // ¿"off"?
        rgb_mode(RGB_MODE_OFF, reply, size); // Apaga
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "on") == 0)) { // ¿"on"?
        if (rgb_led_enable()) { // Enciende en el último modo
            rgb_report("ok: rgb", reply, size); // Confirma
        } else { // Falló el DMA
            (void)snprintf(reply, size, "error: RGB DMA did not start"); // Mensaje de error
        }
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) { // ¿"status"?
        rgb_report("rgb", reply, size); // Muestra la configuración
    } else { // Ninguna forma válida
        (void)snprintf(reply, size, "usage: rgb color <r> <g> <b> | rgb period <ms> | " // Explica el uso
                                    "rgb mode <breath|static> | rgb on | rgb off | rgb status"); // Continuación del texto
    }
}

static void rgb_color(const cmd_t *cmd, char *reply, size_t size) // Valida y aplica un color
{
    uint32_t level[3]; // R, G y B convertidos

    for (uint8_t i = 0U; i < 3U; i++) { // Se validan los tres antes de cambiar algo
        if (!parse_number(cmd->argv[i + 1U], 0U, RGB_LEVEL_MAX, &level[i])) { // argv[1..3] son los colores; ¿alguno inválido?
            (void)snprintf(reply, size, "error: each color must be 0 to %u", RGB_LEVEL_MAX); // Mensaje de error
            return; // Termina
        }
    }
    if (!rgb_led_set_color((uint8_t)level[0], (uint8_t)level[1], (uint8_t)level[2])) { // Aplica el color
        (void)snprintf(reply, size, "error: RGB DMA did not start"); // Mensaje si falló el DMA
        return; // Termina
    }
    rgb_report("ok: rgb", reply, size); // Confirma
}

static void rgb_period(const char *arg, char *reply, size_t size) // Valida y aplica el periodo
{
    uint32_t period; // Periodo en ms

    if (!parse_number(arg, RGB_PERIOD_MIN_MS, RGB_PERIOD_MAX_MS, &period)) { // ¿Inválido?
        (void)snprintf(reply, size, "error: period must be %u to %u ms", // Mensaje de error
                       RGB_PERIOD_MIN_MS, RGB_PERIOD_MAX_MS); // Con el rango permitido
        return; // Termina
    }
    if (!rgb_led_set_period((uint16_t)period)) { // Aplica el periodo
        (void)snprintf(reply, size, "error: RGB DMA did not start"); // Mensaje si falló el DMA
        return; // Termina
    }
    rgb_report("ok: rgb", reply, size); // Confirma
}

static void rgb_mode(rgb_mode_t mode, char *reply, size_t size) // Aplica un modo
{
    if (!rgb_led_set_mode(mode)) { // ¿Falló?
        (void)snprintf(reply, size, "error: RGB DMA did not start"); // Mensaje de error
        return; // Termina
    }
    rgb_report("ok: rgb", reply, size); // Confirma
}

static void rgb_report(const char *prefix, char *reply, size_t size) // Arma el resumen del LED
{
    static const char *const names[NUM_RGB_MODES] = { "OFF", "BREATH", "STATIC" }; // Textos en el orden de rgb_mode_t
    const rgb_config_t *config = rgb_led_config(); // Configuración actual

    (void)snprintf(reply, size, "%s = %u, %u, %u, period %u ms, mode %s", prefix, // Formato: colores, periodo y modo
                   (unsigned)config->red, (unsigned)config->green, (unsigned)config->blue, // Los tres colores
                   (unsigned)config->period_ms, names[config->mode]); // Periodo y nombre del modo
}

// Solo acepta un número decimal completo dentro de [min, max]
static bool parse_number(const char *text, uint32_t min, uint32_t max, uint32_t *value) // Texto -> número dentro de un rango
{
    char *end = NULL; // Primer carácter no convertido
    long number = strtol(text, &end, 10); // Convierte en base 10

    if ((end == text) || (*end != '\0') || (number < (long)min) || (number > (long)max)) { // ¿No es número, sobran letras o está fuera de rango?
        return false; // Inválido
    }
    *value = (uint32_t)number; // Entrega el valor
    return true; // Válido
}
