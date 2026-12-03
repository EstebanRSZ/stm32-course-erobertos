// Core/common/commands.c — qué hace cada comando; en este archivo no hay código de UART
#include <stdio.h> // snprintf()
#include <stdlib.h> // strtol()
#include <string.h> // strcmp()
#include "stm32f4xx_hal.h" // Frecuencias del reloj
#include "commands.h"
#include "mco.h"
#include "system.h" // Reloj de los timers

static void cmd_clock(char *reply, size_t size);
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size);
static void cmd_mco_source(const char *arg, char *reply, size_t size);
static void cmd_mco_div(const char *arg, char *reply, size_t size);
static void mco_report(const char *prefix, char *reply, size_t size);

// Ejecuta un comando ya interpretado y escribe su respuesta en reply (sin salto de línea final).
void commands_execute(const cmd_t *cmd, char *reply, size_t size)
{
    if (cmd->too_many_args) {
        (void)snprintf(reply, size, "error: too many arguments");
        return;
    }
    switch (cmd->id) {
    case CMD_HELP: // Solo se listan los comandos implementados
        (void)snprintf(reply, size,
                       "commands:\r\n"
                       "  help                     this list\r\n"
                       "  clock                    clock tree frequencies\r\n"
                       "  mco source <hsi|lse|pll> select MCO1 signal (PA8)\r\n"
                       "  mco div <1..5>           select MCO1 prescaler\r\n"
                       "  mco status               current MCO1 setting");
        break;
    case CMD_CLOCK:
        cmd_clock(reply, size);
        break;
    case CMD_MCO:
        cmd_mco(cmd, reply, size);
        break;
    case CMD_UNKNOWN: // Comparte la respuesta con default
    default:
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name);
        break;
    }
}

// Frecuencias calculadas por la HAL a partir de los registros de RCC
static void cmd_clock(char *reply, size_t size)
{
    (void)snprintf(reply, size,
                   "SYSCLK %lu Hz, HCLK %lu Hz, PCLK1 %lu Hz, PCLK2 %lu Hz\r\n"
                   "APB1 timers %lu Hz, APB2 timers %lu Hz",
                   (unsigned long)HAL_RCC_GetSysClockFreq(),
                   (unsigned long)HAL_RCC_GetHCLKFreq(),
                   (unsigned long)HAL_RCC_GetPCLK1Freq(),
                   (unsigned long)HAL_RCC_GetPCLK2Freq(),
                   (unsigned long)system_apb1_timer_hz(),
                   (unsigned long)system_apb2_timer_hz());
}

// "mco source <x>", "mco div <n>" y "mco status"
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size)
{
    if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) {
        mco_report("MCO1", reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "source") == 0)) {
        cmd_mco_source(cmd->argv[1], reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "div") == 0)) {
        cmd_mco_div(cmd->argv[1], reply, size);
    } else {
        (void)snprintf(reply, size, "usage: mco source <hsi|lse|pll> | mco div <1..5> | mco status");
    }
}

static void cmd_mco_source(const char *arg, char *reply, size_t size)
{
    mco_source_t source;

    if (strcmp(arg, "hsi") == 0) {
        source = MCO_SRC_HSI;
    } else if (strcmp(arg, "lse") == 0) {
        source = MCO_SRC_LSE;
    } else if (strcmp(arg, "pll") == 0) {
        source = MCO_SRC_PLL;
    } else {
        (void)snprintf(reply, size, "error: source must be hsi, lse or pll");
        return;
    }
    if (!mco_set_source(source)) { // Solo puede fallar el LSE
        (void)snprintf(reply, size, "error: LSE not ready (check 32.768 kHz crystal X2)");
        return;
    }
    mco_report("ok: MCO1", reply, size);
}

static void cmd_mco_div(const char *arg, char *reply, size_t size)
{
    char *end = NULL; // Primer carácter que strtol no convirtió
    long div = strtol(arg, &end, 10);

    if ((end == arg) || (*end != '\0') || (div < 0L) || !mco_set_div((uint32_t)div)) {
        (void)snprintf(reply, size, "error: div must be %u to %u", MCO_DIV_MIN, MCO_DIV_MAX);
        return;
    }
    mco_report("ok: MCO1", reply, size);
}

// Escribe la configuración actual de MCO1 y la frecuencia esperada en PA8
static void mco_report(const char *prefix, char *reply, size_t size)
{
    (void)snprintf(reply, size, "%s = %s / %lu -> %lu Hz (LSE %s)", prefix,
                   mco_source_name(mco_get_source()), (unsigned long)mco_get_div(),
                   (unsigned long)mco_get_output_hz(),
                   mco_lse_ready() ? "ready" : "not ready");
}
