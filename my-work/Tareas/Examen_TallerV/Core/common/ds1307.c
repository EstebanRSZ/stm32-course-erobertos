// Core/common/ds1307.c — registros del DS1307 en BCD, leídos y escritos por I2C
#include "ds1307.h"
#include "i2c_bus.h"

// Mapa de registros: 0x00 seg, 0x01 min, 0x02 horas, 0x03 día de la semana,
// 0x04 día, 0x05 mes, 0x06 año, 0x07 control
#define REG_SECONDS      0x00U
#define REG_WEEKDAY      0x03U
#define TIME_REGS        3U // seg, min, horas
#define DATE_REGS        4U // día de la semana, día, mes, año
#define CLOCK_REGS       7U // 0x00..0x06
#define ALL_REGS         8U // 0x00..0x07

#define SECONDS_CH       0x80U // Clock Halt
#define SECONDS_MASK     0x7FU
#define MINUTES_MASK     0x7FU
#define HOURS_12H        0x40U // 1 = formato de 12 horas
#define HOURS_PM         0x20U // Solo en formato de 12 horas
#define HOURS_MASK_24    0x3FU
#define HOURS_MASK_12    0x1FU
#define DAY_MASK         0x3FU
#define MONTH_MASK       0x1FU
#define BCD_INVALID      0xFFU // Nibble mayor que 9: ningún campo acepta este valor

static uint8_t bcd_to_bin(uint8_t bcd);
static uint8_t bin_to_bcd(uint8_t value);
static uint8_t decode_hours(uint8_t reg);
static uint8_t days_in_month(uint16_t year, uint8_t month);

ds1307_status_t ds1307_read(rtc_time_t *time, rtc_date_t *date)
{
    uint8_t regs[CLOCK_REGS];
    uint8_t year;

    if (!i2c_bus_read(DS1307_ADDRESS, REG_SECONDS, regs, CLOCK_REGS)) {
        return DS1307_BUS_ERROR;
    }
    if ((regs[0] & SECONDS_CH) != 0U) {
        return DS1307_HALTED;
    }
    time->seconds = bcd_to_bin(regs[0] & SECONDS_MASK);
    time->minutes = bcd_to_bin(regs[1] & MINUTES_MASK);
    time->hours = decode_hours(regs[2]);
    date->day = bcd_to_bin(regs[4] & DAY_MASK);
    date->month = bcd_to_bin(regs[5] & MONTH_MASK);
    year = bcd_to_bin(regs[6]);
    date->year = (uint16_t)(DS1307_YEAR_MIN + year);

    if ((year == BCD_INVALID) || !ds1307_time_is_valid(time) || !ds1307_date_is_valid(date)) {
        return DS1307_BAD_DATA;
    }
    return DS1307_OK;
}

ds1307_status_t ds1307_set_time(const rtc_time_t *time)
{
    uint8_t regs[TIME_REGS];

    if (!ds1307_time_is_valid(time)) {
        return DS1307_BAD_ARG;
    }
    regs[0] = bin_to_bcd(time->seconds); // Bit 7 en 0: CH = 0
    regs[1] = bin_to_bcd(time->minutes);
    regs[2] = bin_to_bcd(time->hours); // Bit 6 en 0: formato de 24 horas
    if (!i2c_bus_write(DS1307_ADDRESS, REG_SECONDS, regs, TIME_REGS)) {
        return DS1307_BUS_ERROR;
    }
    return DS1307_OK;
}

ds1307_status_t ds1307_set_date(const rtc_date_t *date)
{
    uint8_t regs[DATE_REGS];

    if (!ds1307_date_is_valid(date)) {
        return DS1307_BAD_ARG;
    }
    regs[0] = ds1307_weekday(date);
    regs[1] = bin_to_bcd(date->day);
    regs[2] = bin_to_bcd(date->month);
    regs[3] = bin_to_bcd((uint8_t)(date->year - DS1307_YEAR_MIN));
    if (!i2c_bus_write(DS1307_ADDRESS, REG_WEEKDAY, regs, DATE_REGS)) {
        return DS1307_BUS_ERROR;
    }
    return DS1307_OK;
}

ds1307_status_t ds1307_read_info(ds1307_info_t *info)
{
    uint8_t regs[ALL_REGS];

    if (!i2c_bus_read(DS1307_ADDRESS, REG_SECONDS, regs, ALL_REGS)) {
        return DS1307_BUS_ERROR;
    }
    info->halted = (regs[0] & SECONDS_CH) != 0U;
    info->mode_12h = (regs[2] & HOURS_12H) != 0U;
    info->control = regs[7];
    return DS1307_OK;
}

bool ds1307_time_is_valid(const rtc_time_t *time)
{
    return (time->hours <= 23U) && (time->minutes <= 59U) && (time->seconds <= 59U);
}

bool ds1307_date_is_valid(const rtc_date_t *date)
{
    if ((date->year < DS1307_YEAR_MIN) || (date->year > DS1307_YEAR_MAX) ||
        (date->month < 1U) || (date->month > 12U)) {
        return false;
    }
    return (date->day >= 1U) && (date->day <= days_in_month(date->year, date->month));
}

// Método de Sakamoto: desplazamiento de cada mes respecto a enero
uint8_t ds1307_weekday(const rtc_date_t *date)
{
    static const uint8_t offset[12] = { 0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U };
    uint32_t year = date->year;

    if (date->month < 3U) { // Enero y febrero cuentan como parte del año anterior
        year--;
    }
    return (uint8_t)(((year + (year / 4U) - (year / 100U) + (year / 400U) +
                       offset[date->month - 1U] + date->day) % 7U) + 1U);
}

// ---- Funciones privadas ------------------------------------------------

// BCD: nibble alto = decenas, nibble bajo = unidades (0x59 -> 59)
static uint8_t bcd_to_bin(uint8_t bcd)
{
    uint8_t tens = (uint8_t)(bcd >> 4);
    uint8_t units = (uint8_t)(bcd & 0x0FU);

    if ((tens > 9U) || (units > 9U)) {
        return BCD_INVALID;
    }
    return (uint8_t)((tens * 10U) + units);
}

static uint8_t bin_to_bcd(uint8_t value)
{
    return (uint8_t)(((value / 10U) << 4) | (value % 10U));
}

// Escribimos siempre en 24 h, pero el chip pudo quedar en 12 h por otro programa
static uint8_t decode_hours(uint8_t reg)
{
    uint8_t hours;

    if ((reg & HOURS_12H) == 0U) {
        return bcd_to_bin(reg & HOURS_MASK_24);
    }
    hours = bcd_to_bin(reg & HOURS_MASK_12);
    if ((hours < 1U) || (hours > 12U)) {
        return BCD_INVALID;
    }
    hours %= 12U; // 12 AM -> 0
    return ((reg & HOURS_PM) != 0U) ? (uint8_t)(hours + 12U) : hours;
}

// Entre 2000 y 2099 es bisiesto todo año múltiplo de 4
static uint8_t days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t days[12] = { 31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U };

    if ((month == 2U) && ((year % 4U) == 0U)) {
        return 29U;
    }
    return days[month - 1U];
}
