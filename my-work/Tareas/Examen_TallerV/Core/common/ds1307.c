// Core/common/ds1307.c — registros del DS1307 en BCD, leídos y escritos por I2C

/* -
 * Lee y escribe los registros del reloj externo DS1307 por I2C. Convierte entre BCD y
 * números, valida la fecha y la hora y comprueba si el oscilador está detenido.
 */

#include "ds1307.h" // Prototipos y tipos del RTC
#include "i2c_bus.h" // Lectura y escritura I2C

// Mapa de registros: 0x00 seg, 0x01 min, 0x02 horas, 0x03 día de la semana,
// 0x04 día, 0x05 mes, 0x06 año, 0x07 control
#define REG_SECONDS      0x00U // Dirección del registro de segundos (el primero)
#define REG_WEEKDAY      0x03U // Dirección del registro del día de la semana
#define TIME_REGS        3U // seg, min, horas
#define DATE_REGS        4U // día de la semana, día, mes, año
#define CLOCK_REGS       7U // 0x00..0x06
#define ALL_REGS         8U // Mapa completo

#define SECONDS_CH       0x80U // Clock Halt
#define SECONDS_MASK     0x7FU // Bits 6..0: segundos en BCD
#define MINUTES_MASK     0x7FU // Bits 6..0: minutos en BCD
#define HOURS_12H        0x40U // 1 = formato de 12 horas
#define HOURS_PM         0x20U // Solo en formato de 12 horas
#define HOURS_MASK_24    0x3FU // Bits 5..0: hora en formato 24 h
#define HOURS_MASK_12    0x1FU // Bits 4..0: hora en formato 12 h
#define DAY_MASK         0x3FU // Bits 5..0: día del mes
#define MONTH_MASK       0x1FU // Bits 4..0: mes
#define BCD_INVALID      0xFFU // Nibble mayor que 9: ningún campo acepta este valor

static uint8_t bcd_to_bin(uint8_t bcd); // BCD -> binario
static uint8_t bin_to_bcd(uint8_t value); // Binario -> BCD
static uint8_t decode_hours(uint8_t reg); // Interpreta el registro de horas
static uint8_t days_in_month(uint16_t year, uint8_t month); // Días que tiene un mes

ds1307_status_t ds1307_read(rtc_time_t *time, rtc_date_t *date) // Lee fecha y hora
{
    uint8_t regs[CLOCK_REGS]; // Copia de los 7 registros
    uint8_t year; // Año de dos dígitos

    if (!i2c_bus_read(DS1307_ADDRESS, REG_SECONDS, regs, CLOCK_REGS)) { // Lee 0x00..0x06 de una vez
        return DS1307_BUS_ERROR; // No respondió
    }
    if ((regs[0] & SECONDS_CH) != 0U) { // ¿Bit Clock Halt en 1?
        return DS1307_HALTED; // Reloj detenido
    }
    time->seconds = bcd_to_bin(regs[0] & SECONDS_MASK); // & quita los bits que no son del número
    time->minutes = bcd_to_bin(regs[1] & MINUTES_MASK); // Minutos
    time->hours = decode_hours(regs[2]); // Horas (12 o 24 h)
    date->day = bcd_to_bin(regs[4] & DAY_MASK); // Día
    date->month = bcd_to_bin(regs[5] & MONTH_MASK); // Mes
    year = bcd_to_bin(regs[6]); // Año (00..99)
    date->year = (uint16_t)(DS1307_YEAR_MIN + year); // Año completo = 2000 + valor

    if ((year == BCD_INVALID) || !ds1307_time_is_valid(time) || !ds1307_date_is_valid(date)) { // ¿Algún campo es inválido?
        return DS1307_BAD_DATA; // Datos corruptos
    }
    return DS1307_OK; // Todo bien
}

ds1307_status_t ds1307_set_time(const rtc_time_t *time) // Escribe la hora
{
    uint8_t regs[TIME_REGS]; // Segundos, minutos y horas

    if (!ds1307_time_is_valid(time)) { // ¿Hora fuera de rango?
        return DS1307_BAD_ARG; // No se escribe
    }
    regs[0] = bin_to_bcd(time->seconds); // El bit 7 (CH, detener reloj) queda en 0: el oscilador arranca
    regs[1] = bin_to_bcd(time->minutes); // Minutos en BCD
    regs[2] = bin_to_bcd(time->hours); // Bit 6 en 0: formato de 24 horas
    if (!i2c_bus_write(DS1307_ADDRESS, REG_SECONDS, regs, TIME_REGS)) { // Escribe desde el registro 0x00
        return DS1307_BUS_ERROR; // No respondió
    }
    return DS1307_OK; // Hora escrita
}

ds1307_status_t ds1307_set_date(const rtc_date_t *date) // Escribe la fecha
{
    uint8_t regs[DATE_REGS]; // Día de semana, día, mes, año

    if (!ds1307_date_is_valid(date)) { // ¿Fecha inexistente?
        return DS1307_BAD_ARG; // No se escribe
    }
    regs[0] = ds1307_weekday(date); // Día de la semana calculado
    regs[1] = bin_to_bcd(date->day); // Día en BCD
    regs[2] = bin_to_bcd(date->month); // Mes en BCD
    regs[3] = bin_to_bcd((uint8_t)(date->year - DS1307_YEAR_MIN)); // Solo los dos últimos dígitos del año
    if (!i2c_bus_write(DS1307_ADDRESS, REG_WEEKDAY, regs, DATE_REGS)) { // Escribe desde el registro 0x03
        return DS1307_BUS_ERROR; // No respondió
    }
    return DS1307_OK; // Fecha escrita
}

ds1307_status_t ds1307_read_info(ds1307_info_t *info) // Lee los bits de estado
{
    uint8_t regs[ALL_REGS]; // Copia de los 8 registros

    if (!i2c_bus_read(DS1307_ADDRESS, REG_SECONDS, regs, ALL_REGS)) { // Lee 0x00..0x07
        return DS1307_BUS_ERROR; // No respondió
    }
    info->halted = (regs[0] & SECONDS_CH) != 0U; // Bit 7 de segundos
    info->mode_12h = (regs[2] & HOURS_12H) != 0U; // Bit 6 de horas
    info->control = regs[7]; // Registro de control
    return DS1307_OK; // Lectura correcta
}

bool ds1307_time_is_valid(const rtc_time_t *time) // Valida la hora
{
    return (time->hours <= 23U) && (time->minutes <= 59U) && (time->seconds <= 59U); // true si los tres campos están en rango
}

bool ds1307_date_is_valid(const rtc_date_t *date) // Valida la fecha
{
    if ((date->year < DS1307_YEAR_MIN) || (date->year > DS1307_YEAR_MAX) || // ¿Año fuera de 2000..2099...
        (date->month < 1U) || (date->month > 12U)) { // ...o mes fuera de 1..12?
        return false; // No es válida
    }
    return (date->day >= 1U) && (date->day <= days_in_month(date->year, date->month)); // El día debe existir en ese mes
}

// Método de Sakamoto: desplazamiento de cada mes respecto a enero
uint8_t ds1307_weekday(const rtc_date_t *date) // Calcula el día de la semana
{
    static const uint8_t offset[12] = { 0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U }; // Corrección de cada mes (enero..diciembre)
    uint32_t year = date->year; // Año de trabajo

    if (date->month < 3U) { // Enero y febrero cuentan como parte del año anterior
        year--; // Se resta un año
    }
    return (uint8_t)(((year + (year / 4U) - (year / 100U) + (year / 400U) + // Años + bisiestos (regla 4, 100 y 400)...
                       offset[date->month - 1U] + date->day) % 7U) + 1U); // ...+ mes + día, módulo 7, y se suma 1 (rango 1..7)
}

// ---- Funciones privadas ------------------------------------------------

// BCD: nibble alto = decenas, nibble bajo = unidades (0x59 -> 59)
static uint8_t bcd_to_bin(uint8_t bcd) // Convierte BCD a número normal
{
    uint8_t tens = (uint8_t)(bcd >> 4); // Nibble alto (bits 7..4)
    uint8_t units = (uint8_t)(bcd & 0x0FU); // Nibble bajo (bits 3..0)

    if ((tens > 9U) || (units > 9U)) { // Un nibble mayor que 9 no es BCD
        return BCD_INVALID; // Marca de error
    }
    return (uint8_t)((tens * 10U) + units); // decenas * 10 + unidades
}

static uint8_t bin_to_bcd(uint8_t value) // Convierte número normal a BCD
{
    return (uint8_t)(((value / 10U) << 4) | (value % 10U)); // Decenas al nibble alto, unidades al bajo
}

// Escribimos siempre en 24 h, pero el chip pudo quedar en 12 h por otro programa
static uint8_t decode_hours(uint8_t reg) // Obtiene la hora (0..23) del registro
{
    uint8_t hours; // Hora calculada

    if ((reg & HOURS_12H) == 0U) { // ¿Está en formato 24 h?
        return bcd_to_bin(reg & HOURS_MASK_24); // Conversión directa
    }
    hours = bcd_to_bin(reg & HOURS_MASK_12); // Formato 12 h: toma la hora 1..12
    if ((hours < 1U) || (hours > 12U)) { // ¿Fuera de rango?
        return BCD_INVALID; // Inválida
    }
    hours %= 12U; // 12 AM -> 0
    return ((reg & HOURS_PM) != 0U) ? (uint8_t)(hours + 12U) : hours; // Si es PM suma 12
}

// Entre 2000 y 2099 es bisiesto todo año múltiplo de 4
static uint8_t days_in_month(uint16_t year, uint8_t month) // Días de un mes
{
    static const uint8_t days[12] = { 31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U }; // Tabla enero..diciembre de un año no bisiesto

    if ((month == 2U) && ((year % 4U) == 0U)) { // ¿Febrero de año bisiesto?
        return 29U; // 29 días
    }
    return days[month - 1U]; // Índice = mes - 1
}
