// Core/common/mco.c — MCO1 (PA8, AF0)
// Cambiar MCO1 solo escribe los campos MCO1 y MCO1PRE de RCC->CFGR:
// no toca el selector SW, así que el reloj del procesador no cambia.

/* -
 * Saca HSI, LSE o PLL por MCO1 en PA8 para medir ese reloj con un osciloscopio.
 * Configura la fuente y un divisor de 1 a 5 mientras el procesador conserva su reloj. Al
 * arrancar deja PLL dividido por 5, que da 20 MHz en PA8.
 */

#include "stm32f4xx_hal.h" // Librería HAL: funciones de RCC y PWR
#include "mco.h" // Tipos y prototipos de este módulo

#define MCO_DEFAULT_DIV  5U // Divisor al arrancar: PLL 100 MHz / 5 = 20 MHz

static mco_source_t mco_source = MCO_SRC_PLL; // Fuente seleccionada actualmente (arranca en PLL)
static uint32_t mco_div = MCO_DEFAULT_DIV; // Divisor seleccionado actualmente

static void mco_apply(void); // Escribe en el hardware la fuente y el divisor seleccionados

void mco_init(void) // Enciende el LSE (sin esperar) y deja PLL/5 en PA8
{
    // El LSE tarda en arrancar y no se espera: si no está listo, MCO1 no podrá usarlo todavía
    __HAL_RCC_PWR_CLK_ENABLE(); // Da reloj al periférico PWR (necesario para el paso siguiente)
    HAL_PWR_EnableBkUpAccess(); // Quita la protección de escritura del dominio de respaldo (PWR->CR, bit DBP = 1), donde vive el LSE
    __HAL_RCC_LSE_CONFIG(RCC_LSE_ON); // Enciende el cristal de 32,768 kHz (RCC->BDCR, bit LSEON = 1) sin esperar a LSERDY
    mco_apply(); // Configura MCO1 en PA8 con la fuente y el divisor por defecto (PLL/5)
}

bool mco_set_source(mco_source_t source) // Cambia la señal que sale por MCO1
{
    if (source >= NUM_MCO_SRC) { // ¿Fuente que no existe?
        return false; // Se rechaza sin cambiar nada
    }
    if ((source == MCO_SRC_LSE) && !mco_lse_ready()) { // Pidieron LSE pero el cristal aún no oscila
        return false; // Sin LSERDY no habría señal; no se reemplaza por el LSI
    }
    mco_source = source; // Guarda la nueva fuente
    mco_apply(); // La escribe en el hardware
    return true; // Cambio aceptado
}

bool mco_set_div(uint32_t div) // Cambia el divisor de MCO1
{
    if ((div < MCO_DIV_MIN) || (div > MCO_DIV_MAX)) { // ¿Divisor fuera de 1..5?
        return false; // Se rechaza sin cambiar nada
    }
    mco_div = div; // Guarda el nuevo divisor
    mco_apply(); // Lo escribe en el hardware
    return true; // Cambio aceptado
}

mco_source_t mco_get_source(void)
{
    return mco_source; // Devuelve la fuente actual
}

uint32_t mco_get_div(void)
{
    return mco_div; // Devuelve el divisor actual
}

uint32_t mco_get_output_hz(void) // Calcula la frecuencia que debe medirse en PA8
{
    uint32_t source_hz; // Frecuencia de la fuente antes de dividir

    switch (mco_source) { // Según la fuente seleccionada
    case MCO_SRC_HSI: // Si es el oscilador interno
        source_hz = HSI_VALUE; // 16 MHz
        break; // Sale del switch
    case MCO_SRC_LSE: // Si es el cristal externo
        source_hz = LSE_VALUE; // 32768 Hz
        break; // Sale del switch
    default: // Caso restante: PLL
        source_hz = HAL_RCC_GetSysClockFreq(); // SYSCLK es la salida P del PLL
        break; // Sale del switch
    }
    return source_hz / mco_div; // Frecuencia en el pin = fuente / divisor
}

bool mco_lse_ready(void) // Comprueba si el cristal de 32.768 kHz está oscilando
{
    return __HAL_RCC_GET_FLAG(RCC_FLAG_LSERDY) != RESET; // Lee la bandera LSERDY de RCC->BDCR: 1 = cristal oscilando
}

// Traduce la fuente a texto para las respuestas por UART
const char *mco_source_name(mco_source_t source)
{
    static const char *const names[NUM_MCO_SRC] = { "HSI", "LSE", "PLL" }; // Nombres en el mismo orden que mco_source_t (static const: tabla en Flash)

    return (source < NUM_MCO_SRC) ? names[source] : "?"; // Devuelve el nombre, o "?" si la fuente es inválida
}

static void mco_apply(void) // Escribe en el hardware la fuente y el divisor seleccionados
{
    static const uint32_t source_bits[NUM_MCO_SRC] = { // Tabla: fuente del programa -> valor de los bits MCO1 de RCC->CFGR
        RCC_MCO1SOURCE_HSI, RCC_MCO1SOURCE_LSE, RCC_MCO1SOURCE_PLLCLK // Valores para HSI, LSE y PLL
    };
    static const uint32_t div_bits[MCO_DIV_MAX] = { // Tabla: divisor 1..5 -> valor de los bits MCO1PRE de RCC->CFGR
        RCC_MCODIV_1, RCC_MCODIV_2, RCC_MCODIV_3, RCC_MCODIV_4, RCC_MCODIV_5 // ST solo permite dividir entre 1, 2, 3, 4 o 5
    };

    // Además de escribir RCC->CFGR, la HAL configura PA8 como función alternativa AF0
    HAL_RCC_MCOConfig(RCC_MCO1, source_bits[mco_source], div_bits[mco_div - 1U]); // Índice del divisor = div - 1 porque la tabla empieza en 0
}
