// Core/common/joystick.c — convierte las cuentas del ADC en posición; no configura hardware
#include "joystick.h"
#include "adc_acq.h"

#define JOY_CENTER_TOLERANCE 400U // "joy cal" rechaza posiciones muy lejos de la mitad
#define ADC_HALF_SCALE      2048U

static joystick_t joy = {0};
static uint16_t center_x = JOY_X_CENTER;
static uint16_t center_y = JOY_Y_CENTER;

static bool near_middle(uint16_t raw);

void joystick_update(void)
{
    uint16_t pa4;
    uint16_t pa1;

    joy.live = adc_acq_joystick_read(&pa4, &pa1);
    if (!joy.live) {
        return; // Se conserva la última posición
    }
    joy.raw_x = pa4;
    joy.raw_y = pa1;
    joy.x = joystick_normalize(pa4, JOY_X_MIN, center_x, JOY_X_MAX);
    joy.y = joystick_normalize(pa1, JOY_Y_MIN, center_y, JOY_Y_MAX);
    joy.valid = true;
}

const joystick_t *joystick_state(void)
{
    return &joy;
}

bool joystick_calibrate_center(void)
{
    uint16_t pa4;
    uint16_t pa1;

    if (!adc_acq_joystick_read(&pa4, &pa1) || !near_middle(pa4) || !near_middle(pa1)) {
        return false;
    }
    center_x = pa4;
    center_y = pa1;
    return true;
}

uint16_t joystick_center_x(void)
{
    return center_x;
}

uint16_t joystick_center_y(void)
{
    return center_y;
}

// Cada lado del centro se escala por separado porque el centro no queda en la mitad
int16_t joystick_normalize(uint16_t raw, uint16_t min, uint16_t center, uint16_t max)
{
    int32_t delta = (int32_t)raw - (int32_t)center;
    int32_t span = (delta >= 0) ? ((int32_t)max - (int32_t)center)
                                : ((int32_t)center - (int32_t)min);
    if (span <= 0) {
        return 0;
    }
    int32_t magnitude = (((delta >= 0) ? delta : -delta) * JOY_FULL_SCALE) / span;
    if (magnitude > JOY_FULL_SCALE) {
        magnitude = JOY_FULL_SCALE;
    }
    if (magnitude <= JOY_DEADZONE) {
        return 0;
    }
    // Se reescala para que la salida salga de la zona muerta sin saltos
    magnitude = ((magnitude - JOY_DEADZONE) * JOY_FULL_SCALE) / (JOY_FULL_SCALE - JOY_DEADZONE);
    return (int16_t)((delta >= 0) ? magnitude : -magnitude);
}

static bool near_middle(uint16_t raw)
{
    return (raw >= (ADC_HALF_SCALE - JOY_CENTER_TOLERANCE)) &&
           (raw <= (ADC_HALF_SCALE + JOY_CENTER_TOLERANCE));
}
