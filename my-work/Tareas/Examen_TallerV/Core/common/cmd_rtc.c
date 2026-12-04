// Core/common/cmd_rtc.c — interpreta los textos de fecha y hora y llama al driver DS1307
#include <stdio.h> // snprintf()
#include <string.h> // strcmp() y strlen()
#include "cmd_rtc.h"
#include "ds1307.h"
#include "i2c_bus.h"

#define SCAN_MAX_FOUND 8U // Direcciones que se listan como máximo

static void rtc_set_time(const char *arg, char *reply, size_t size);
static void rtc_set_date(const char *arg, char *reply, size_t size);
static void rtc_get(bool want_date, char *reply, size_t size);
static void rtc_status(char *reply, size_t size);
static void rtc_error(ds1307_status_t status, char *reply, size_t size);
static bool match_pattern(const char *text, const char *pattern);
static uint16_t digits_value(const char *text, uint8_t count);

void cmd_rtc(const cmd_t *cmd, char *reply, size_t size)
{
    if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "settime") == 0)) {
        rtc_set_time(cmd->argv[1], reply, size);
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "setdate") == 0)) {
        rtc_set_date(cmd->argv[1], reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "gettime") == 0)) {
        rtc_get(false, reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "getdate") == 0)) {
        rtc_get(true, reply, size);
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) {
        rtc_status(reply, size);
    } else {
        (void)snprintf(reply, size, "usage: rtc settime <hh:mm:ss> | rtc setdate <yyyy-mm-dd> | "
                                    "rtc gettime | rtc getdate | rtc status");
    }
}

void cmd_i2c(const cmd_t *cmd, char *reply, size_t size)
{
    uint8_t found[SCAN_MAX_FOUND];
    int count;
    size_t used;

    if ((cmd->argc != 1U) || (strcmp(cmd->argv[0], "scan") != 0)) {
        (void)snprintf(reply, size, "usage: i2c scan");
        return;
    }
    count = i2c_bus_scan(found, SCAN_MAX_FOUND);
    if (count < 0) {
        (void)snprintf(reply, size, "error: I2C bus busy (check SDA/SCL, pull-ups and power)");
        return;
    }
    used = (size_t)snprintf(reply, size, "i2c: %d device(s)", count);
    for (int i = 0; (i < count) && (used < size); i++) {
        used += (size_t)snprintf(&reply[used], size - used, " 0x%02X", (unsigned)found[i]);
    }
}

static void rtc_set_time(const char *arg, char *reply, size_t size)
{
    rtc_time_t time;
    ds1307_status_t status;

    if (!match_pattern(arg, "dd:dd:dd")) {
        (void)snprintf(reply, size, "error: time format is hh:mm:ss");
        return;
    }
    time.hours = (uint8_t)digits_value(&arg[0], 2U);
    time.minutes = (uint8_t)digits_value(&arg[3], 2U);
    time.seconds = (uint8_t)digits_value(&arg[6], 2U);
    status = ds1307_set_time(&time);
    if (status != DS1307_OK) {
        rtc_error(status, reply, size);
        return;
    }
    (void)snprintf(reply, size, "ok: time = %02u:%02u:%02u", (unsigned)time.hours,
                   (unsigned)time.minutes, (unsigned)time.seconds);
}

static void rtc_set_date(const char *arg, char *reply, size_t size)
{
    rtc_date_t date;
    ds1307_status_t status;

    if (!match_pattern(arg, "dddd-dd-dd")) {
        (void)snprintf(reply, size, "error: date format is yyyy-mm-dd");
        return;
    }
    date.year = digits_value(&arg[0], 4U);
    date.month = (uint8_t)digits_value(&arg[5], 2U);
    date.day = (uint8_t)digits_value(&arg[8], 2U);
    status = ds1307_set_date(&date);
    if (status != DS1307_OK) {
        rtc_error(status, reply, size);
        return;
    }
    (void)snprintf(reply, size, "ok: date = %04u-%02u-%02u", (unsigned)date.year,
                   (unsigned)date.month, (unsigned)date.day);
}

static void rtc_get(bool want_date, char *reply, size_t size)
{
    rtc_time_t time;
    rtc_date_t date;
    ds1307_status_t status = ds1307_read(&time, &date);

    if (status != DS1307_OK) {
        rtc_error(status, reply, size);
    } else if (want_date) {
        (void)snprintf(reply, size, "date: %04u-%02u-%02u", (unsigned)date.year,
                       (unsigned)date.month, (unsigned)date.day);
    } else {
        (void)snprintf(reply, size, "time: %02u:%02u:%02u", (unsigned)time.hours,
                       (unsigned)time.minutes, (unsigned)time.seconds);
    }
}

static void rtc_status(char *reply, size_t size)
{
    ds1307_info_t info;
    ds1307_status_t status = ds1307_read_info(&info);

    if (status != DS1307_OK) {
        rtc_error(status, reply, size);
        return;
    }
    (void)snprintf(reply, size, "rtc: oscillator %s, %s mode, control 0x%02X",
                   info.halted ? "HALTED" : "running", info.mode_12h ? "12 h" : "24 h",
                   (unsigned)info.control);
}

static void rtc_error(ds1307_status_t status, char *reply, size_t size)
{
    const char *text;

    switch (status) {
    case DS1307_BUS_ERROR:
        text = "DS1307 not responding (try i2c scan)";
        break;
    case DS1307_HALTED:
        text = "clock halted, time not valid (run rtc setdate and rtc settime)";
        break;
    case DS1307_BAD_DATA:
        text = "invalid data in DS1307 (run rtc setdate and rtc settime)";
        break;
    case DS1307_BAD_ARG:
    default:
        text = "value out of range";
        break;
    }
    (void)snprintf(reply, size, "error: %s", text);
}

// 'd' en el patrón exige un dígito; cualquier otro carácter debe ser idéntico
static bool match_pattern(const char *text, const char *pattern)
{
    size_t length = strlen(pattern);

    if (strlen(text) != length) {
        return false;
    }
    for (size_t i = 0U; i < length; i++) {
        if (pattern[i] == 'd') {
            if ((text[i] < '0') || (text[i] > '9')) {
                return false;
            }
        } else if (text[i] != pattern[i]) {
            return false;
        }
    }
    return true;
}

// Convierte 'count' dígitos ya validados por match_pattern()
static uint16_t digits_value(const char *text, uint8_t count)
{
    uint16_t value = 0U;

    for (uint8_t i = 0U; i < count; i++) {
        value = (uint16_t)((value * 10U) + (uint16_t)(text[i] - '0'));
    }
    return value;
}
