// Core/common/cmd_rtc.c — interpreta los textos de fecha y hora y llama al driver DS1307

/* -
 * Interpreta las órdenes para ajustar o consultar fecha y hora. Comprueba el formato del
 * texto, llama al driver DS1307 y convierte su resultado en un mensaje. También atiende
 * i2c scan.
 */

#include <stdio.h> // snprintf()
#include <string.h> // strcmp() y strlen()
#include "cmd_rtc.h" // Prototipos cmd_rtc() y cmd_i2c()
#include "ds1307.h" // Funciones del reloj DS1307
#include "i2c_bus.h" // Búsqueda en el bus I2C

#define SCAN_MAX_FOUND 8U // Direcciones que se listan como máximo

static void rtc_set_time(const char *arg, char *reply, size_t size); // "rtc settime"
static void rtc_set_date(const char *arg, char *reply, size_t size); // "rtc setdate"
static void rtc_get(bool want_date, char *reply, size_t size); // "rtc gettime" y "rtc getdate"
static void rtc_status(char *reply, size_t size); // "rtc status"
static void rtc_error(ds1307_status_t status, char *reply, size_t size); // Traduce un código de error a texto
static bool match_pattern(const char *text, const char *pattern); // Valida el formato de un texto
static uint16_t digits_value(const char *text, uint8_t count); // Convierte dígitos de texto a número

void cmd_rtc(const cmd_t *cmd, char *reply, size_t size) // Elige la acción según los argumentos
{
    if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "settime") == 0)) { // ¿"settime hh:mm:ss"?
        rtc_set_time(cmd->argv[1], reply, size); // Pone la hora
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "setdate") == 0)) { // ¿"setdate yyyy-mm-dd"?
        rtc_set_date(cmd->argv[1], reply, size); // Pone la fecha
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "gettime") == 0)) { // ¿"gettime"?
        rtc_get(false, reply, size); // false = mostrar la hora
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "getdate") == 0)) { // ¿"getdate"?
        rtc_get(true, reply, size); // true = mostrar la fecha
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) { // ¿"status"?
        rtc_status(reply, size); // Estado de los registros
    } else { // Ninguna forma válida
        (void)snprintf(reply, size, "usage: rtc settime <hh:mm:ss> | rtc setdate <yyyy-mm-dd> | " // Explica el uso
                                    "rtc gettime | rtc getdate | rtc status"); // Continuación del texto de ayuda
    }
}

void cmd_i2c(const cmd_t *cmd, char *reply, size_t size) // Atiende "i2c scan"
{
    uint8_t found[SCAN_MAX_FOUND]; // Direcciones encontradas
    int count; // Cuántas respondieron
    size_t used; // Caracteres ya escritos en reply

    if ((cmd->argc != 1U) || (strcmp(cmd->argv[0], "scan") != 0)) { // Solo se acepta "scan"
        (void)snprintf(reply, size, "usage: i2c scan"); // Explica el uso
        return; // Termina
    }
    count = i2c_bus_scan(found, SCAN_MAX_FOUND); // Prueba todas las direcciones del bus
    if (count < 0) { // -1 significa bus trabado
        (void)snprintf(reply, size, "error: I2C bus busy (check SDA/SCL, pull-ups and power)"); // Mensaje de error
        return; // Termina
    }
    used = (size_t)snprintf(reply, size, "i2c: %d device(s)", count); // Primera parte de la respuesta
    for (int i = 0; (i < count) && (used < size); i++) { // Agrega cada dirección mientras quede espacio
        used += (size_t)snprintf(&reply[used], size - used, " 0x%02X", (unsigned)found[i]); // Escribe a continuación, en hexadecimal
    }
}

static void rtc_set_time(const char *arg, char *reply, size_t size) // Valida el texto y escribe la hora en el RTC
{
    rtc_time_t time; // Hora a escribir
    ds1307_status_t status; // Resultado del driver

    if (!match_pattern(arg, "dd:dd:dd")) { // 'd' = dígito; los ':' deben estar en su sitio
        (void)snprintf(reply, size, "error: time format is hh:mm:ss"); // Mensaje de error
        return; // Termina
    }
    time.hours = (uint8_t)digits_value(&arg[0], 2U); // Caracteres 0-1: horas
    time.minutes = (uint8_t)digits_value(&arg[3], 2U); // Caracteres 3-4: minutos
    time.seconds = (uint8_t)digits_value(&arg[6], 2U); // Caracteres 6-7: segundos
    status = ds1307_set_time(&time); // Escribe la hora (el driver valida los rangos)
    if (status != DS1307_OK) { // ¿Falló?
        rtc_error(status, reply, size); // Explica por qué
        return; // Termina
    }
    (void)snprintf(reply, size, "ok: time = %02u:%02u:%02u", (unsigned)time.hours, // Confirmación con la hora escrita
                   (unsigned)time.minutes, (unsigned)time.seconds); // Minutos y segundos
}

static void rtc_set_date(const char *arg, char *reply, size_t size) // Valida el texto y escribe la fecha en el RTC
{
    rtc_date_t date; // Fecha a escribir
    ds1307_status_t status; // Resultado del driver

    if (!match_pattern(arg, "dddd-dd-dd")) { // Exige el formato yyyy-mm-dd
        (void)snprintf(reply, size, "error: date format is yyyy-mm-dd"); // Mensaje de error
        return; // Termina
    }
    date.year = digits_value(&arg[0], 4U); // Caracteres 0-3: año
    date.month = (uint8_t)digits_value(&arg[5], 2U); // Caracteres 5-6: mes
    date.day = (uint8_t)digits_value(&arg[8], 2U); // Caracteres 8-9: día
    status = ds1307_set_date(&date); // Escribe la fecha (el driver valida que exista)
    if (status != DS1307_OK) { // ¿Falló?
        rtc_error(status, reply, size); // Explica por qué
        return; // Termina
    }
    (void)snprintf(reply, size, "ok: date = %04u-%02u-%02u", (unsigned)date.year, // Confirmación con la fecha escrita
                   (unsigned)date.month, (unsigned)date.day); // Mes y día
}

static void rtc_get(bool want_date, char *reply, size_t size) // Lee el RTC y muestra fecha u hora
{
    rtc_time_t time; // Hora leída
    rtc_date_t date; // Fecha leída
    ds1307_status_t status = ds1307_read(&time, &date); // Lee ambas del DS1307

    if (status != DS1307_OK) { // ¿Falló la lectura?
        rtc_error(status, reply, size); // Explica por qué
    } else if (want_date) { // ¿Pidieron la fecha?
        (void)snprintf(reply, size, "date: %04u-%02u-%02u", (unsigned)date.year, // Imprime la fecha
                       (unsigned)date.month, (unsigned)date.day); // Mes y día
    } else { // Si no, la hora
        (void)snprintf(reply, size, "time: %02u:%02u:%02u", (unsigned)time.hours, // Imprime la hora
                       (unsigned)time.minutes, (unsigned)time.seconds); // Minutos y segundos
    }
}

static void rtc_status(char *reply, size_t size) // Muestra el estado interno del DS1307
{
    ds1307_info_t info; // Estado del chip
    ds1307_status_t status = ds1307_read_info(&info); // Lee sus registros

    if (status != DS1307_OK) { // ¿Falló la lectura?
        rtc_error(status, reply, size); // Explica por qué
        return; // Termina
    }
    (void)snprintf(reply, size, "rtc: oscillator %s, %s mode, control 0x%02X", // Oscilador, formato de hora y registro de control
                   info.halted ? "HALTED" : "running", info.mode_12h ? "12 h" : "24 h", // Texto según cada bit
                   (unsigned)info.control); // Valor del registro de control en hexadecimal
}

static void rtc_error(ds1307_status_t status, char *reply, size_t size) // Escribe el mensaje que corresponde al error
{
    const char *text; // Texto elegido

    switch (status) { // Según el código
    case DS1307_BUS_ERROR: // El chip no contesta por I2C
        text = "DS1307 not responding (try i2c scan)"; // Mensaje
        break; // Sale del switch
    case DS1307_HALTED: // El oscilador del RTC está detenido
        text = "clock halted, time not valid (run rtc setdate and rtc settime)"; // Mensaje
        break; // Sale del switch
    case DS1307_BAD_DATA: // Los registros tienen valores imposibles
        text = "invalid data in DS1307 (run rtc setdate and rtc settime)"; // Mensaje
        break; // Sale del switch
    case DS1307_BAD_ARG: // Valor fuera de rango
    default: // Cualquier otro caso
        text = "value out of range"; // Mensaje
        break; // Sale del switch
    }
    (void)snprintf(reply, size, "error: %s", text); // Respuesta final con el prefijo "error:"
}

// 'd' en el patrón exige un dígito; cualquier otro carácter debe ser idéntico
static bool match_pattern(const char *text, const char *pattern) // Compara el texto contra un molde
{
    size_t length = strlen(pattern); // Largo esperado

    if (strlen(text) != length) { // Si el largo no coincide...
        return false; // ...no es válido
    }
    for (size_t i = 0U; i < length; i++) { // Revisa carácter por carácter
        if (pattern[i] == 'd') { // Posición que debe ser dígito
            if ((text[i] < '0') || (text[i] > '9')) { // ¿No está entre '0' y '9'?
                return false; // No es válido
            }
        } else if (text[i] != pattern[i]) { // Posición fija (':' o '-') que no coincide
            return false; // No es válido
        }
    }
    return true; // Todo coincidió
}

// Convierte 'count' dígitos ya validados por match_pattern()
static uint16_t digits_value(const char *text, uint8_t count) // Convierte texto numérico a entero
{
    uint16_t value = 0U; // Resultado acumulado

    for (uint8_t i = 0U; i < count; i++) { // Recorre los dígitos
        value = (uint16_t)((value * 10U) + (uint16_t)(text[i] - '0')); // Desplaza una cifra decimal y suma la nueva (carácter - '0' = valor)
    }
    return value; // Devuelve el número
}
