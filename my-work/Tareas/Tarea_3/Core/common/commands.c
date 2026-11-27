// Core/common/commands.c — qué hace cada comando; en este archivo no hay código de UART
#include <stdio.h> // snprintf()
#include <stdlib.h> // strtol()
#include "stm32f4xx_hal.h" // HAL_GetTick()
#include "commands.h" // commands_execute()
#include "heartbeat.h" // Funciones del heartbeat
#include "pwm.h" // pwm_set_duty()

static void cmd_blink(const cmd_t *cmd, char *reply, size_t size); // Comando blink
static void cmd_echo(const cmd_t *cmd, char *reply, size_t size); // Comando echo
static void cmd_pwm(const cmd_t *cmd, char *reply, size_t size); // Comando pwm

// Ejecuta un comando ya interpretado y escribe su respuesta en reply (una línea).
// El enum + switch hace que cada llamada sea directa: sin punteros a funciones.
void commands_execute(const cmd_t *cmd, char *reply, size_t size)
{
    if (cmd->too_many_args) { // Se rechaza antes de ejecutar cualquier comando
        (void)snprintf(reply, size, "error: too many arguments");
        return; // No se ejecuta nada más
    }
    switch (cmd->id) { // Elige según el comando
    case CMD_HELP: // Lista de comandos disponibles
        (void)snprintf(reply, size, "commands: help, info, blink <ms>, echo <text>, pwm <0..100>");
        break;
    case CMD_INFO: // Tiempo desde el arranque y periodo actual del heartbeat
        (void)snprintf(reply, size, "uptime %lu ms, blink %lu ms",
                       (unsigned long)HAL_GetTick(), (unsigned long)heartbeat_get_period());
        break;
    case CMD_BLINK: // Cambia el periodo del heartbeat
        cmd_blink(cmd, reply, size);
        break;
    case CMD_ECHO: // Devuelve el texto
        cmd_echo(cmd, reply, size);
        break;
    case CMD_PWM: // Cambia el duty del PWM
        cmd_pwm(cmd, reply, size);
        break;
    case CMD_UNKNOWN: // Comparte la respuesta con default
    default: // Comando no reconocido
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name);
        break;
    }
}

// "blink <ms>": verifica que el argumento sea un número entero dentro del rango
// permitido y cambia el periodo del heartbeat.
static void cmd_blink(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL; // strtol lo deja apuntando al primer carácter que no convirtió
    long period_ms; // Periodo pedido en ms

    if (cmd->argc != 1U) { // Debe llegar exactamente un argumento
        (void)snprintf(reply, size, "usage: blink <ms>");
        return;
    }
    period_ms = strtol(cmd->argv[0], &end, 10); // Convierte el texto a número en base 10
    if ((end == cmd->argv[0]) || (*end != '\0')) { // No había dígitos, o sobraron caracteres
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((period_ms < 0L) || !heartbeat_set_period((uint32_t)period_ms)) { // Negativo o fuera de rango
        (void)snprintf(reply, size, "error: blink accepts %u to %u ms",
                       HEARTBEAT_MIN_MS, HEARTBEAT_MAX_MS);
    } else {
        (void)snprintf(reply, size, "ok: blink %ld ms", period_ms); // Confirma el cambio
    }
}

// "echo <text>": copia los argumentos de vuelta, separados por un espacio.
// Se detiene antes si reply se llena; el texto siempre termina en '\0'.
static void cmd_echo(const cmd_t *cmd, char *reply, size_t size)
{
    size_t used = 0U; // Caracteres que ya hay en reply

    reply[0] = '\0'; // Sin argumentos: respuesta vacía
    for (uint8_t i = 0U; i < cmd->argc; i++) { // Recorre los argumentos
        // En el primer lugar libre: un espacio (excepto antes de la primera palabra) y la palabra
        int written = snprintf(&reply[used], size - used, "%s%s", // Escribe sin pasarse del espacio libre
                               (i == 0U) ? "" : " ", cmd->argv[i]);
        // snprintf devuelve cuántos caracteres requería el texto, sin el '\0'.
        // Negativo = error; igual o mayor que el espacio libre = se cortó: parar aquí
        if ((written < 0) || ((size_t)written >= (size - used))) { // Hubo error o no cupo completo
            break; // Deja de copiar
        }
        used += (size_t)written; // La siguiente palabra va justo después de esta
    }
}

// "pwm <percent>": verifica que el argumento sea un número entero de 0 a 100
// y cambia el duty cycle de la salida PWM.
static void cmd_pwm(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL; // Primer carácter que strtol no convirtió
    long percent; // Duty pedido en porcentaje

    if (cmd->argc != 1U) { // Debe llegar exactamente un argumento
        (void)snprintf(reply, size, "usage: pwm <0..100>");
        return;
    }
    percent = strtol(cmd->argv[0], &end, 10); // Convierte el texto a número en base 10
    if ((end == cmd->argv[0]) || (*end != '\0')) { // No había dígitos, o sobraron caracteres
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((percent < 0L) || (percent > 100L)) { // Fuera del rango 0 a 100
        (void)snprintf(reply, size, "error: pwm accepts 0 to 100 %%");
    } else if (!pwm_set_duty((uint32_t)percent)) { // Falla si no se llamó a pwm_init()
        (void)snprintf(reply, size, "error: pwm is not started in this application");
    } else {
        (void)snprintf(reply, size, "ok: pwm %ld %%", percent); // Confirma el cambio
    }
}
