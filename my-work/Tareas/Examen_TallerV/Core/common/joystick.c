// Core/common/joystick.c — convierte las cuentas del ADC en posición; no configura hardware

/* -
 * Recibe dos cuentas del ADC y las convierte en posición horizontal y vertical entre
 * -1000 y +1000. Aplica la orientación del montaje, la calibración del centro y una zona
 * muerta para evitar que el punto se mueva cuando la palanca está en reposo.
 */

#include "joystick.h" // Tipos y prototipos
#include "adc_acq.h" // Lectura del ADC

#define JOY_CENTER_TOLERANCE 400U // "joy cal" rechaza posiciones muy lejos de la mitad
#define ADC_HALF_SCALE      2048U // Mitad de la escala de 12 bits

static joystick_t joy = {0}; // Última lectura procesada
static uint16_t center_x = JOY_X_CENTER; // Centro horizontal (ajustable con "joy cal")
static uint16_t center_y = JOY_Y_CENTER; // Centro vertical

static bool read_axes(uint16_t *horizontal, uint16_t *vertical); // Lee y ordena los dos ejes
static bool near_middle(uint16_t raw); // ¿Está cerca de la mitad?

void joystick_update(void) // Actualiza el estado del joystick
{
    uint16_t horizontal; // Cuenta horizontal
    uint16_t vertical; // Cuenta vertical

    joy.live = read_axes(&horizontal, &vertical); // live = true si hubo lectura
    if (!joy.live) { // ¿No hubo?
        return; // Se conserva la última posición
    }
    joy.raw_x = horizontal; // Guarda el valor crudo X
    joy.raw_y = vertical; // Guarda el valor crudo Y
    joy.x = joystick_normalize(horizontal, JOY_X_MIN, center_x, JOY_X_MAX); // Convierte X a -1000..1000
    joy.y = joystick_normalize(vertical, JOY_Y_MIN, center_y, JOY_Y_MAX); // Convierte Y a -1000..1000
    joy.valid = true; // Ya hay al menos una lectura
}

const joystick_t *joystick_state(void) // Consulta del estado
{
    return &joy; // Puntero al estado
}

bool joystick_calibrate_center(void) // Fija el centro actual
{
    uint16_t horizontal; // Cuenta horizontal
    uint16_t vertical; // Cuenta vertical

    if (!read_axes(&horizontal, &vertical) || !near_middle(horizontal) || !near_middle(vertical)) { // Sin lectura o palanca desplazada: no calibrar
        return false; // Rechazado
    }
    center_x = horizontal; // Nuevo centro X
    center_y = vertical; // Nuevo centro Y
    return true; // Calibrado
}

uint16_t joystick_center_x(void) // Consulta
{
    return center_x; // Centro horizontal
}

uint16_t joystick_center_y(void) // Consulta
{
    return center_y; // Centro vertical
}

// Cada lado del centro se escala por separado porque el centro no queda en la mitad
int16_t joystick_normalize(uint16_t raw, uint16_t min, uint16_t center, uint16_t max) // Convierte una cuenta en posición
{
    int32_t delta = (int32_t)raw - (int32_t)center; // Distancia al centro (puede ser negativa)
    int32_t span = (delta >= 0) ? ((int32_t)max - (int32_t)center) // Recorrido disponible hacia ese lado...
                                : ((int32_t)center - (int32_t)min); // ...según el signo
    if (span <= 0) { // Evita dividir entre cero
        return 0; // Posición neutra
    }
    int32_t magnitude = (((delta >= 0) ? delta : -delta) * JOY_FULL_SCALE) / span; // Valor absoluto escalado a 0..1000
    if (magnitude > JOY_FULL_SCALE) { // ¿Se pasó?
        magnitude = JOY_FULL_SCALE; // Se limita a 1000
    }
    if (magnitude <= JOY_DEADZONE) { // ¿Dentro de la zona muerta?
        return 0; // Se considera centrado
    }
    // Se reescala para que la salida salga de la zona muerta sin saltos
    magnitude = ((magnitude - JOY_DEADZONE) * JOY_FULL_SCALE) / (JOY_FULL_SCALE - JOY_DEADZONE);
    return (int16_t)((delta >= 0) ? magnitude : -magnitude); // Recupera el signo
}

// Único lugar donde los pines se asignan a los ejes; el ADC y la captura no cambian
static bool read_axes(uint16_t *horizontal, uint16_t *vertical) // Obtiene los ejes ya orientados
{
    uint16_t pa4; // Lectura de PA4
    uint16_t pa1; // Lectura de PA1

    if (!adc_acq_joystick_read(&pa4, &pa1)) { // ¿El ADC no entregó dato?
        return false; // Sin lectura
    }
#if JOY_SWAP_AXES // Se decide al compilar según el montaje
    *horizontal = pa1; // Horizontal = PA1
    *vertical = pa4; // Vertical = PA4
#else // Montaje sin intercambio
    *horizontal = pa4; // Horizontal = PA4
    *vertical = pa1; // Vertical = PA1
#endif // Fin de la selección
    return true; // Lectura válida
}

static bool near_middle(uint16_t raw) // Comprueba cercanía a 2048
{
    return (raw >= (ADC_HALF_SCALE - JOY_CENTER_TOLERANCE)) && // ¿Mayor que 2048 - 400...
           (raw <= (ADC_HALF_SCALE + JOY_CENTER_TOLERANCE)); // ...y menor que 2048 + 400?
}
