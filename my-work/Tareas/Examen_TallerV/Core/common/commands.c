// Core/common/commands.c — qué hace cada comando; en este archivo no hay código de UART

/* -
 * Recibe el comando que armó el parser, valida sus argumentos y decide qué función debe
 * atenderlo. Prepara la respuesta y le indica a la UART cuándo corresponde mostrar el
 * prompt.
 */

#include <stdio.h> // snprintf()
#include <stdlib.h> // strtol()
#include <string.h> // strcmp()
#include "stm32f4xx_hal.h" // Frecuencias del reloj
#include "commands.h" // Prototipo de commands_execute()
#include "adc_acq.h" // Funciones de captura ADC
#include "adc_dump.h" // Envío del CSV
#include "cmd_joy.h" // Comando "joy"
#include "cmd_rgb.h" // Comando "rgb"
#include "cmd_rtc.h" // Comandos "rtc" e "i2c"
#include "display_ui.h" // Cambio de pantalla de la OLED
#include "mco.h" // Control de MCO1
#include "system.h" // Reloj de los timers

static void cmd_clock(char *reply, size_t size); // Reporta frecuencias
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size); // Comando "mco"
static void cmd_mco_source(const char *arg, char *reply, size_t size); // "mco source"
static void cmd_mco_div(const char *arg, char *reply, size_t size); // "mco div"
static void mco_report(const char *prefix, char *reply, size_t size); // Escribe el estado de MCO1
static bool cmd_adc(const cmd_t *cmd, char *reply, size_t size); // Comando "adc"
static void cmd_adc_fs(const char *arg, char *reply, size_t size); // "adc fs"
static void cmd_adc_mode(const char *arg, char *reply, size_t size); // "adc mode"
static void cmd_adc_capture(char *reply, size_t size); // "adc capture"
static bool cmd_adc_read(char *reply, size_t size); // "adc read"
static void cmd_adc_status(char *reply, size_t size); // "adc status"

// Ejecuta un comando ya interpretado y escribe su respuesta en reply (sin salto de línea final).
bool commands_execute(const cmd_t *cmd, char *reply, size_t size)
{
    bool show_prompt = true; // Por defecto se imprime el prompt "> " al terminar

    if (cmd->too_many_args) { // El analizador detectó más de 4 argumentos
        (void)snprintf(reply, size, "error: too many arguments"); // Escribe el error en la respuesta (snprintf nunca se pasa del tamaño)
        return show_prompt; // Termina sin ejecutar nada
    }
    switch (cmd->id) { // Ejecuta según el comando reconocido
    case CMD_HELP: // Solo se listan los comandos implementados
        (void)snprintf(reply, size, // Escribe la ayuda en reply
                       // Las líneas entre comillas se unen en un solo texto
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
        break; // Fin del caso help
    case CMD_CLOCK: // Comando "clock"
        cmd_clock(reply, size); // Escribe las frecuencias
        break; // Sale del switch
    case CMD_MCO: // Comando "mco"
        cmd_mco(cmd, reply, size); // Interpreta sus argumentos
        break; // Sale del switch
    case CMD_ADC: // Comando "adc"
        show_prompt = cmd_adc(cmd, reply, size); // "adc read" pide aplazar el prompt
        break; // Sale del switch
    case CMD_RTC: // Comando "rtc"
        cmd_rtc(cmd, reply, size); // Fecha y hora
        break; // Sale del switch
    case CMD_I2C: // Comando "i2c"
        cmd_i2c(cmd, reply, size); // Búsqueda de dispositivos
        break; // Sale del switch
    case CMD_RGB: // Comando "rgb"
        cmd_rgb(cmd, reply, size); // LED RGB
        break; // Sale del switch
    case CMD_JOY: // Comando "joy"
        cmd_joy(cmd, reply, size); // Joystick
        break; // Sale del switch
    case CMD_UNKNOWN: // Comparte la respuesta con default
    default: // Cualquier otro valor
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name); // Informa que el comando no existe, con el nombre escrito
        break; // Sale del switch
    }
    // Durante un envío CSV el prompt quedaría pegado a la fila siguiente
    return show_prompt && !adc_dump_active(); // Se muestra el prompt solo si no hay un envío CSV en curso
}

// Frecuencias calculadas por la HAL a partir de los registros de RCC
static void cmd_clock(char *reply, size_t size) // Responde al comando "clock"
{
    (void)snprintf(reply, size, // Arma el texto con las seis frecuencias
                   "SYSCLK %lu Hz, HCLK %lu Hz, PCLK1 %lu Hz, PCLK2 %lu Hz\r\n" // Primer renglón: reloj del sistema y buses (%lu = entero sin signo largo)
                   "APB1 timers %lu Hz, APB2 timers %lu Hz", // Segundo renglón: reloj de los timers
                   (unsigned long)HAL_RCC_GetSysClockFreq(), // Frecuencia del procesador
                   (unsigned long)HAL_RCC_GetHCLKFreq(), // Frecuencia del bus AHB
                   (unsigned long)HAL_RCC_GetPCLK1Freq(), // Frecuencia del bus APB1
                   (unsigned long)HAL_RCC_GetPCLK2Freq(), // Frecuencia del bus APB2
                   (unsigned long)system_apb1_timer_hz(), // Reloj de TIM2..TIM5
                   (unsigned long)system_apb2_timer_hz()); // Reloj de TIM1 y TIM9..TIM11
}

// "mco source <x>", "mco div <n>" y "mco status"
static void cmd_mco(const cmd_t *cmd, char *reply, size_t size)
{
    if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) { // ¿Un argumento y es "status"? (strcmp da 0 si son iguales)
        mco_report("MCO1", reply, size); // Muestra la configuración actual
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "source") == 0)) { // ¿"source" más un valor?
        cmd_mco_source(cmd->argv[1], reply, size); // Cambia la fuente
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "div") == 0)) { // ¿"div" más un valor?
        cmd_mco_div(cmd->argv[1], reply, size); // Cambia el divisor
    } else { // Ninguna forma válida
        (void)snprintf(reply, size, "usage: mco source <hsi|lse|pll> | mco div <1..5> | mco status"); // Explica cómo se usa el comando
    }
}

static void cmd_mco_source(const char *arg, char *reply, size_t size) // Convierte el texto en una fuente y la aplica
{
    mco_source_t source; // Fuente elegida

    if (strcmp(arg, "hsi") == 0) { // ¿Escribió "hsi"?
        source = MCO_SRC_HSI; // Oscilador interno
    } else if (strcmp(arg, "lse") == 0) { // ¿Escribió "lse"?
        source = MCO_SRC_LSE; // Cristal de 32,768 kHz
    } else if (strcmp(arg, "pll") == 0) { // ¿Escribió "pll"?
        source = MCO_SRC_PLL; // Salida del PLL
    } else { // Texto no reconocido
        (void)snprintf(reply, size, "error: source must be hsi, lse or pll"); // Mensaje de error
        return; // No se cambia nada
    }
    if (!mco_set_source(source)) { // Solo puede fallar el LSE
        (void)snprintf(reply, size, "error: LSE not ready (check 32.768 kHz crystal X2)"); // Mensaje de error
        return; // Termina
    }
    mco_report("ok: MCO1", reply, size); // Confirma con la nueva configuración
}

static void cmd_mco_div(const char *arg, char *reply, size_t size) // Convierte el texto en número y lo aplica como divisor
{
    char *end = NULL; // Primer carácter que strtol no convirtió
    long div = strtol(arg, &end, 10); // Convierte el texto a número en base 10

    if ((end == arg) || (*end != '\0') || (div < 0L) || !mco_set_div((uint32_t)div)) { // Error si no hay número, sobran letras, es negativo o mco_set_div lo rechaza
        (void)snprintf(reply, size, "error: div must be %u to %u", MCO_DIV_MIN, MCO_DIV_MAX); // Mensaje de error con el rango válido
        return; // Termina
    }
    mco_report("ok: MCO1", reply, size); // Confirma con la nueva configuración
}

// Escribe la configuración actual de MCO1 y la frecuencia esperada en PA8
static void mco_report(const char *prefix, char *reply, size_t size)
{
    (void)snprintf(reply, size, "%s = %s / %lu -> %lu Hz (LSE %s)", prefix, // Formato: fuente / divisor -> frecuencia (estado del LSE)
                   mco_source_name(mco_get_source()), (unsigned long)mco_get_div(), // Nombre de la fuente y divisor
                   (unsigned long)mco_get_output_hz(), // Frecuencia calculada en PA8
                   mco_lse_ready() ? "ready" : "not ready"); // Texto según si el cristal está listo
}

// "adc fs <hz>", "adc capture", "adc read", "adc status" y "adc mode <x>"
static bool cmd_adc(const cmd_t *cmd, char *reply, size_t size)
{
    bool show_prompt = true; // Por defecto sí va el prompt

    if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "fs") == 0)) { // ¿"fs <valor>"?
        cmd_adc_fs(cmd->argv[1], reply, size); // Cambia la frecuencia de muestreo
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "capture") == 0)) { // ¿"capture"?
        cmd_adc_capture(reply, size); // Inicia una captura
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "read") == 0)) { // ¿"read"?
        show_prompt = cmd_adc_read(reply, size); // Inicia el envío CSV
    } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "status") == 0)) { // ¿"status"?
        cmd_adc_status(reply, size); // Reporta el estado
    } else if ((cmd->argc == 2U) && (strcmp(cmd->argv[0], "mode") == 0)) { // ¿"mode <valor>"?
        cmd_adc_mode(cmd->argv[1], reply, size); // Cambia el modo del ADC
    } else { // Ninguna forma válida
        (void)snprintf(reply, size, // Explica el uso
                       "usage: adc fs <hz> | adc capture | adc read | adc status | adc mode <x>"); // Texto de ayuda
    }
    return show_prompt; // Devuelve si se imprime el prompt
}

static void cmd_adc_fs(const char *arg, char *reply, size_t size) // "adc fs": valida y aplica la frecuencia de muestreo
{
    char *end = NULL; // Primer carácter que strtol no convirtió
    long fs = strtol(arg, &end, 10); // Texto -> número en base 10

    if ((end == arg) || (*end != '\0') || (fs < (long)ADC_FS_MIN_HZ) || (fs > (long)ADC_FS_MAX_HZ)) { // ¿No es número o está fuera de 6000..100000?
        (void)snprintf(reply, size, "error: fs must be %u to %u Hz", ADC_FS_MIN_HZ, ADC_FS_MAX_HZ); // Mensaje de error con el rango
        return; // Termina
    }
    if (!adc_acq_set_fs((uint32_t)fs)) { // Dentro del rango solo falla si está capturando
        (void)snprintf(reply, size, "error: capture in progress"); // Mensaje de error
        return; // Termina
    }
    uint32_t chz = adc_acq_get_fs_chz(); // Frecuencia real lograda, en centésimas de Hz
    (void)snprintf(reply, size, "ok: fs = %lu.%02lu Hz per channel", // Se imprime como entero.decimales (sin usar float)
                   (unsigned long)(chz / 100U), (unsigned long)(chz % 100U)); // / 100 = parte entera, % 100 = dos decimales
}

static void cmd_adc_capture(char *reply, size_t size) // "adc capture": inicia la captura si es posible
{
    if (adc_dump_active()) { // Una captura nueva sobrescribiría los datos que se envían
        (void)snprintf(reply, size, "error: busy sending data");
    } else if (adc_acq_state() == ADC_ACQ_CAPTURING) { // ¿Ya hay una captura en curso?
        (void)snprintf(reply, size, "error: capture in progress"); // Mensaje de error
    } else if (!adc_acq_start()) { // Intenta arrancar; entra si falla
        (void)snprintf(reply, size, "error: ADC did not start"); // Mensaje de error
    } else { // Arrancó bien
        display_ui_show_page(PAGE_CAPTURE); // Con el joystick retirado no hay pulsador
        (void)snprintf(reply, size, "ok: capture started"); // Confirmación
    }
}

// Solo escribe el encabezado; las filas las envía adc_dump_step() desde la FSM
static bool cmd_adc_read(char *reply, size_t size) // "adc read": inicia el envío de los datos
{
    if (!adc_dump_start()) { // Falla si no hay datos o ya se está enviando
        (void)snprintf(reply, size, "%s", adc_dump_active() ? "error: busy sending data" // Elige el mensaje según la causa
                                                            : "error: no data (run adc capture)"); // Caso: no hay captura guardada
        return true; // Hay error: el prompt sale normal
    }
    display_ui_show_page(PAGE_CAPTURE); // La gráfica acompaña al CSV
    uint32_t chz = adc_acq_data_fs_chz(); // Frecuencia con que se tomaron los datos
    (void)snprintf(reply, size, "# Fs=%lu.%02lu Hz\r\n# Samples=%u\r\nIndex,PA4,PA1", // Encabezado del CSV: Fs, número de muestras y columnas
                   (unsigned long)(chz / 100U), (unsigned long)(chz % 100U), ADC_SAMPLES); // Valores que llenan el encabezado
    return false; // El prompt sale al terminar de enviar las filas
}

static void cmd_adc_status(char *reply, size_t size) // "adc status": resume el estado
{
    static const char *const names[] = { "IDLE", "CAPTURING", "READY", "ERROR" }; // Textos en el orden de adc_acq_state_t
    uint32_t chz = adc_acq_get_fs_chz(); // Frecuencia configurada, en centésimas de Hz

    (void)snprintf(reply, size, "adc: %s, mode %s, fs = %lu.%02lu Hz, %u samples per channel (PA4, PA1)", // Arma la respuesta
                   names[adc_acq_state()], // Estado actual
                   (adc_acq_mode() == ADC_MODE_JOYSTICK) ? "joystick" : "capture", // Modo actual
                   (unsigned long)(chz / 100U), (unsigned long)(chz % 100U), ADC_SAMPLES); // Frecuencia y número de muestras
}

static void cmd_adc_mode(const char *arg, char *reply, size_t size) // "adc mode": elige joystick o captura
{
    adc_mode_t mode; // Modo elegido

    if (strcmp(arg, "joystick") == 0) { // ¿Escribió "joystick"?
        mode = ADC_MODE_JOYSTICK; // Lectura continua del joystick
    } else if (strcmp(arg, "capture") == 0) { // ¿Escribió "capture"?
        mode = ADC_MODE_CAPTURE; // ADC en reposo entre capturas
    } else { // Texto no reconocido
        (void)snprintf(reply, size, "error: mode must be joystick or capture"); // Mensaje de error
        return; // Termina
    }
    if (!adc_acq_set_mode(mode)) { // Intenta cambiar de modo; entra si falla
        (void)snprintf(reply, size, "error: capture in progress or ADC did not start"); // Mensaje de error
        return; // Termina
    }
    display_ui_show_page((mode == ADC_MODE_CAPTURE) ? PAGE_CAPTURE : PAGE_JOYSTICK); // La OLED cambia a la pantalla del modo elegido
    (void)snprintf(reply, size, "ok: adc mode = %s", arg); // Confirmación
}
