// Core/common/cmd_parser.c — sin hardware: este archivo también compila en un PC

/* -
 * Divide una línea de la terminal en palabras y traduce la primera a un identificador de
 * comando. Guarda punteros a los argumentos dentro de la misma línea y avisa si hay más
 * de cuatro.
 */

#include <string.h> // strcmp()
#include "cmd_parser.h" // cmd_t, cmd_id_t y cmd_parse()

typedef struct { // Tipo de cada fila de la tabla de comandos
    const char *name; // Es la Palabra que escribe el usuario
    cmd_id_t    id; // Identificador asociado
} cmd_entry_t; // Nombre del tipo

// Tabla de comandos reconocidos (const: queda en la memoria Flash)
static const cmd_entry_t cmd_table[] = {
    { "help",  CMD_HELP  }, // "help" -> CMD_HELP
    { "clock", CMD_CLOCK }, // "clock" -> CMD_CLOCK
    { "mco",   CMD_MCO   }, // "mco" -> CMD_MCO
    { "adc",   CMD_ADC   }, // "adc" -> CMD_ADC
    { "rtc",   CMD_RTC   }, // "rtc" -> CMD_RTC
    { "i2c",   CMD_I2C   }, // "i2c" -> CMD_I2C
    { "rgb",   CMD_RGB   }, // "rgb" -> CMD_RGB
    { "joy",   CMD_JOY   }, // "joy" -> CMD_JOY
}; // Fin de la tabla

#define CMD_TABLE_LEN  (sizeof cmd_table / sizeof cmd_table[0]) // Número de filas de la tabla

static bool is_separator(char c); // Indica si un carácter separa palabras

// Separa una línea en palabras sobre sí misma: cada separador pasa a ser '\0'.
// La primera palabra se busca en cmd_table; las demás son los argumentos.
// Devuelve false si la línea está vacía.
bool cmd_parse(char *line, cmd_t *cmd)
{
    const char *words[CMD_MAX_ARGS + 1U]; // Inicio de cada palabra: el nombre más los argumentos
    uint8_t word_count = 0U; // Palabras encontradas
    char *cursor = line; // Posición que se está revisando

    cmd->too_many_args = false; // Se asume que no sobran argumentos

    // 1. Separar la línea en palabras; cada separador pasa a ser '\0'
    while (*cursor != '\0') { // Recorre la línea hasta el final
        if (is_separator(*cursor)) { // Es un separador
            *cursor = '\0'; // Termina la palabra anterior
            cursor++; // Pasa al siguiente carácter
        } else if (word_count == (CMD_MAX_ARGS + 1U)) { // Empieza otra palabra y no queda espacio
            cmd->too_many_args = true; // Marca que sobran argumentos
            break; // Deja de separar
        } else { // Es el comienzo de una palabra
            words[word_count] = cursor; // Guardamos dónde empieza la palabra
            word_count++; // Cuenta la palabra
            while ((*cursor != '\0') && !is_separator(*cursor)) { // Avanzamos hasta el final de la palabra
                cursor++; // Sigue dentro de la palabra
            }
        }
    }
    if (word_count == 0U) { // No se encontró ninguna palabra
        return false; // Línea vacía
    }

    // 2. Buscar la primera palabra en la tabla
    cmd->name = words[0]; // La primera palabra es el nombre
    cmd->id   = CMD_UNKNOWN; // Valor por defecto si no se encuentra
    for (size_t i = 0U; i < CMD_TABLE_LEN; i++) { // Recorre la tabla
        if (strcmp(words[0], cmd_table[i].name) == 0) { // strcmp devuelve 0 si son iguales
            cmd->id = cmd_table[i].id; // Guarda el identificador encontrado
            break; // Ya lo encontró: sale del for
        }
    }

    // 3. Las palabras restantes son los argumentos
    cmd->argc = (uint8_t)(word_count - 1U); // Se descuenta el nombre
    for (uint8_t i = 0U; i < cmd->argc; i++) { // Recorre los argumentos
        cmd->argv[i] = words[i + 1U]; // El índice 0 es el nombre, por eso i + 1
    }
    return true; // La línea tenía al menos una palabra
}

// Verdadero para los caracteres que separan palabras: espacio, tabulación y finales de línea
static bool is_separator(char c)
{
    return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n'); // true si c es cualquiera de esos cuatro caracteres
}
