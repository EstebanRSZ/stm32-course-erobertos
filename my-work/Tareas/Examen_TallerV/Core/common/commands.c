// Core/common/commands.c — qué hace cada comando; en este archivo no hay código de UART
#include <stdio.h> // snprintf()
#include <stdlib.h> // strtol()
#include <string.h> // strcmp()
#include "stm32f4xx_hal.h" // Frecuencias del reloj
#include "commands.h"
#include "adc_acq.h"
#include "adc_dump.h"
#include "cmd_joy.h"
#include "cmd_rgb.h"
#include "cmd_rtc.h"
#include "display_ui.h"
#include "mco.h"
#include "system.h" // Reloj de los timers

static void cmd_clock(char *reply, size_t size);
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size);
static void cmd_mco_source(const char *arg, char *reply, size_t size);
static void cmd_mco_div(const char *arg, char *reply, size_t size);
static void mco_report(const char *prefix, char *reply, size_t size);
static bool cmd_adc(const cmd_t *cmd, char *reply, size_t size);
static void cmd_adc_fs(const char *arg, char *reply, size_t size);
static void cmd_adc_mode(const char *arg, char *reply, size_t size);
static void cmd_adc_capture(char *reply, size_t size);
static bool cmd_adc_read(char *reply, size_t size);
static void cmd_adc_status(char *reply, size_t size);

// Ejecuta un comando ya interpretado y escribe su respuesta en reply (sin salto de línea final).
bool commands_execute(const cmd_t *cmd, char *reply, size_t size)
{
    bool show_prompt = true;

    if (cmd->too_many_args) {
        (void)snprintf(reply, size, "error: too many arguments");
        return show_prompt;
    }
    switch (cmd->id) {
    case CMD_HELP: // Solo se listan los comandos implementados
        (void)snprintf(reply, size,
                       "commands:\r\n"
                       "  help                     this list\r\n"
                       "  clock                    clock tree frequencies\r\n"
                       "  mco source <hsi|lse|pll> select MCO1 signal (PA8)\r\n"
                       "  mco div <1..5>           select MCO1 prescaler\r\n"
                       "  mco status               current MCO1 setting\r\n"
                       "  adc fs <6000..100000>    sampling frequency in Hz\r\n"
                       "  adc capture              capture 512 samples of PA4 and PA1\r\n"
                       "  adc read                 print captured data (CSV)\r\n"
                       "  adc status               acquisition state\r\n"
                       "  adc mode <joystick|capture> ADC use between captures\r\n"
                       "  joy status               joystick readings\r\n"
                       "  joy cal                  take current position as center\r\n"
                       "  rtc settime <hh:mm:ss>   set time (24 h)\r\n"
                       "  rtc gettime              read time\r\n"
                       "  rtc setdate <yyyy-mm-dd> set date (2000..2099)\r\n"
                       "  rtc getdate              read date\r\n"
                       "  rtc status               DS1307 registers state\r\n"
                       "  i2c scan                 list I2C1 addresses\r\n"
                       "  rgb color <r> <g> <b>    intensities 0..100\r\n"
                       "  rgb period <500..8000>   breathing period in ms\r\n"
                       "  rgb mode <breath|static> output mode\r\n"
                       "  rgb on | rgb off         enable or disable LED\r\n"
                       "  rgb status               current RGB setting");
        break;
    case CMD_CLOCK:
        cmd_clock(reply, size);
        break;
    case CMD_MCO:
        cmd_mco(cmd, reply, size);
        break;
    case CMD_ADC:
        show_prompt = cmd_adc(cmd, reply, size);
        break;
    case CMD_RTC:
        cmd_rtc(cmd, reply, size);
        break;
    case CMD_I2C:
        cmd_i2c(cmd, reply, size);
        break;
    case CMD_RGB:
        cmd_rgb(cmd, reply, size);
        break;
    case CMD_JOY:
        cmd_joy(cmd, reply, size);
        break;
    case CMD_UNKNOWN: // Comparte la respuesta con default
    default:
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name);
        break;
    }
    // Durante un envío CSV el prompt quedaría pegado a la fila siguiente
    return show_prompt && !adc_dump_active();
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

// "adc fs <hz>", "adc capture", "adc read", "adc status" y "adc mode <x>"
static bool cmd_adc(const cmd_t *cmd, char *reply, size_t size)
{
    bool show_prompt = true;

    if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "fs") == 0)) {
        cmd_adc_fs(cmd->argv[1], reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "capture") == 0)) {
        cmd_adc_capture(reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "read") == 0)) {
        show_prompt = cmd_adc_read(reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) {
        cmd_adc_status(reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "mode") == 0)) {
        cmd_adc_mode(cmd->argv[1], reply, size);
    } else {
        (void)snprintf(reply, size,
                       "usage: adc fs <hz> | adc capture | adc read | adc status | adc mode <x>");
    }
    return show_prompt;
}

static void cmd_adc_fs(const char *arg, char *reply, size_t size)
{
    char *end = NULL;
    long fs = strtol(arg, &end, 10);

    if ((end == arg) || (*end != '\0') || (fs < (long)ADC_FS_MIN_HZ) || (fs > (long)ADC_FS_MAX_HZ)) {
        (void)snprintf(reply, size, "error: fs must be %u to %u Hz", ADC_FS_MIN_HZ, ADC_FS_MAX_HZ);
        return;
    }
    if (!adc_acq_set_fs((uint32_t)fs)) { // Dentro del rango solo falla si está capturando
        (void)snprintf(reply, size, "error: capture in progress");
        return;
    }
    uint32_t chz = adc_acq_get_fs_chz();
    (void)snprintf(reply, size, "ok: fs = %lu.%02lu Hz per channel",
                   (unsigned long)(chz / 100U), (unsigned long)(chz % 100U));
}

static void cmd_adc_capture(char *reply, size_t size)
{
    if (adc_dump_active()) { // Una captura nueva sobrescribiría los datos que se envían
        (void)snprintf(reply, size, "error: busy sending data");
    } else if (adc_acq_state() == ADC_ACQ_CAPTURING) {
        (void)snprintf(reply, size, "error: capture in progress");
    } else if (!adc_acq_start()) {
        (void)snprintf(reply, size, "error: ADC did not start");
    } else {
        display_ui_show_page(PAGE_CAPTURE); // Con el joystick retirado no hay pulsador
        (void)snprintf(reply, size, "ok: capture started");
    }
}

// Solo escribe el encabezado; las filas las envía adc_dump_step() desde la FSM
static bool cmd_adc_read(char *reply, size_t size)
{
    if (!adc_dump_start()) {
        (void)snprintf(reply, size, "%s", adc_dump_active() ? "error: busy sending data"
                                                            : "error: no data (run adc capture)");
        return true;
    }
    display_ui_show_page(PAGE_CAPTURE); // La gráfica acompaña al CSV
    uint32_t chz = adc_acq_data_fs_chz();
    (void)snprintf(reply, size, "# Fs=%lu.%02lu Hz\r\n# Samples=%u\r\nIndex,PA4,PA1",
                   (unsigned long)(chz / 100U), (unsigned long)(chz % 100U), ADC_SAMPLES);
    return false;
}

static void cmd_adc_status(char *reply, size_t size)
{
    static const char *const names[] = { "IDLE", "CAPTURING", "READY", "ERROR" };
    uint32_t chz = adc_acq_get_fs_chz();

    (void)snprintf(reply, size, "adc: %s, mode %s, fs = %lu.%02lu Hz, %u samples per channel (PA4, PA1)",
                   names[adc_acq_state()],
                   (adc_acq_mode() == ADC_MODE_JOYSTICK) ? "joystick" : "capture",
                   (unsigned long)(chz / 100U), (unsigned long)(chz % 100U), ADC_SAMPLES);
}

static void cmd_adc_mode(const char *arg, char *reply, size_t size)
{
    adc_mode_t mode;

    if (strcmp(arg, "joystick") == 0) {
        mode = ADC_MODE_JOYSTICK;
    } else if (strcmp(arg, "capture") == 0) {
        mode = ADC_MODE_CAPTURE;
    } else {
        (void)snprintf(reply, size, "error: mode must be joystick or capture");
        return;
    }
    if (!adc_acq_set_mode(mode)) {
        (void)snprintf(reply, size, "error: capture in progress or ADC did not start");
        return;
    }
    display_ui_show_page((mode == ADC_MODE_CAPTURE) ? PAGE_CAPTURE : PAGE_JOYSTICK);
    (void)snprintf(reply, size, "ok: adc mode = %s", arg);
}
