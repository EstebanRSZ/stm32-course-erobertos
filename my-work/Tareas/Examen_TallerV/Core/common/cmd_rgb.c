// Core/common/cmd_rgb.c — valida los argumentos y llama al driver del LED RGB
#include <stdio.h> // snprintf()
#include <stdlib.h> // strtol()
#include <string.h> // strcmp()
#include "cmd_rgb.h"
#include "rgb_led.h"

static void rgb_color(const cmd_t *cmd, char *reply, size_t size);
static void rgb_period(const char *arg, char *reply, size_t size);
static void rgb_mode(rgb_mode_t mode, char *reply, size_t size);
static void rgb_report(const char *prefix, char *reply, size_t size);
static bool parse_number(const char *text, uint32_t min, uint32_t max, uint32_t *value);

void cmd_rgb(const cmd_t *cmd, char *reply, size_t size)
{
    if ((cmd->argc == 4U) && (strcmp(cmd->argv[0], "color") == 0)) {
        rgb_color(cmd, reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "period") == 0)) {
        rgb_period(cmd->argv[1], reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "mode") == 0) &&
               (strcmp(cmd->argv[1], "breath") == 0)) {
        rgb_mode(RGB_MODE_BREATH, reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "mode") == 0) &&
               (strcmp(cmd->argv[1], "static") == 0)) {
        rgb_mode(RGB_MODE_STATIC, reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "off") == 0)) {
        rgb_mode(RGB_MODE_OFF, reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "on") == 0)) {
        if (rgb_led_enable()) {
            rgb_report("ok: rgb", reply, size);
        } else {
            (void)snprintf(reply, size, "error: RGB DMA did not start");
        }
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) {
        rgb_report("rgb", reply, size);
    } else {
        (void)snprintf(reply, size, "usage: rgb color <r> <g> <b> | rgb period <ms> | "
                                    "rgb mode <breath|static> | rgb on | rgb off | rgb status");
    }
}

static void rgb_color(const cmd_t *cmd, char *reply, size_t size)
{
    uint32_t level[3];

    for (uint8_t i = 0U; i < 3U; i++) { // Se validan los tres antes de cambiar algo
        if (!parse_number(cmd->argv[i + 1U], 0U, RGB_LEVEL_MAX, &level[i])) {
            (void)snprintf(reply, size, "error: each color must be 0 to %u", RGB_LEVEL_MAX);
            return;
        }
    }
    if (!rgb_led_set_color((uint8_t)level[0], (uint8_t)level[1], (uint8_t)level[2])) {
        (void)snprintf(reply, size, "error: RGB DMA did not start");
        return;
    }
    rgb_report("ok: rgb", reply, size);
}

static void rgb_period(const char *arg, char *reply, size_t size)
{
    uint32_t period;

    if (!parse_number(arg, RGB_PERIOD_MIN_MS, RGB_PERIOD_MAX_MS, &period)) {
        (void)snprintf(reply, size, "error: period must be %u to %u ms",
                       RGB_PERIOD_MIN_MS, RGB_PERIOD_MAX_MS);
        return;
    }
    if (!rgb_led_set_period((uint16_t)period)) {
        (void)snprintf(reply, size, "error: RGB DMA did not start");
        return;
    }
    rgb_report("ok: rgb", reply, size);
}

static void rgb_mode(rgb_mode_t mode, char *reply, size_t size)
{
    if (!rgb_led_set_mode(mode)) {
        (void)snprintf(reply, size, "error: RGB DMA did not start");
        return;
    }
    rgb_report("ok: rgb", reply, size);
}

static void rgb_report(const char *prefix, char *reply, size_t size)
{
    static const char *const names[NUM_RGB_MODES] = { "OFF", "BREATH", "STATIC" };
    const rgb_config_t *config = rgb_led_config();

    (void)snprintf(reply, size, "%s = %u, %u, %u, period %u ms, mode %s", prefix,
                   (unsigned)config->red, (unsigned)config->green, (unsigned)config->blue,
                   (unsigned)config->period_ms, names[config->mode]);
}

// Solo acepta un número decimal completo dentro de [min, max]
static bool parse_number(const char *text, uint32_t min, uint32_t max, uint32_t *value)
{
    char *end = NULL;
    long number = strtol(text, &end, 10);

    if ((end == text) || (*end != '\0') || (number < (long)min) || (number > (long)max)) {
        return false;
    }
    *value = (uint32_t)number;
    return true;
}
