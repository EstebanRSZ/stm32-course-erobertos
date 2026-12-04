// Core/common/ds1307.h — driver del RTC DS1307 (formato de 24 horas)
#ifndef DS1307_H
#define DS1307_H

#include <stdbool.h>
#include <stdint.h>

#define DS1307_ADDRESS   0x68U // Dirección de 7 bits
#define DS1307_YEAR_MIN  2000U
#define DS1307_YEAR_MAX  2099U // El chip guarda solo dos dígitos del año

typedef struct {
    uint8_t hours; // 0..23
    uint8_t minutes; // 0..59
    uint8_t seconds; // 0..59
} rtc_time_t;

typedef struct {
    uint16_t year; // 2000..2099
    uint8_t month; // 1..12
    uint8_t day; // 1..31 según el mes
} rtc_date_t;

typedef enum {
    DS1307_OK,
    DS1307_BUS_ERROR, // El chip no respondió
    DS1307_HALTED, // CH = 1: oscilador detenido, la hora no es válida
    DS1307_BAD_DATA, // Los registros no forman una fecha y hora válidas
    DS1307_BAD_ARG // Valor fuera de rango; no se escribió nada
} ds1307_status_t;

typedef struct {
    bool halted; // Bit CH del registro de segundos
    bool mode_12h; // Bit 6 del registro de horas
    uint8_t control; // Registro 0x07 (salida SQW)
} ds1307_info_t;

// Lee hora y fecha en una sola transferencia, así ambas pertenecen al mismo instante
ds1307_status_t ds1307_read(rtc_time_t *time, rtc_date_t *date);
ds1307_status_t ds1307_set_time(const rtc_time_t *time); // Pone CH = 0: arranca el oscilador
ds1307_status_t ds1307_set_date(const rtc_date_t *date); // No toca la hora
ds1307_status_t ds1307_read_info(ds1307_info_t *info);

bool ds1307_time_is_valid(const rtc_time_t *time);
bool ds1307_date_is_valid(const rtc_date_t *date);
uint8_t ds1307_weekday(const rtc_date_t *date); // 1 = domingo ... 7 = sábado

#endif // DS1307_H
