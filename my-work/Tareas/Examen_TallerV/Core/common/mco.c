// Core/common/mco.c — MCO1 (PA8, AF0)
// Cambiar MCO1 solo escribe los campos MCO1 y MCO1PRE de RCC->CFGR:
// no toca el selector SW, así que el reloj del procesador no cambia.
#include "stm32f4xx_hal.h"
#include "mco.h"

#define MCO_DEFAULT_DIV  5U // PLL/5 = 20 MHz: cómodo de medir en el osciloscopio

static mco_source_t mco_source = MCO_SRC_PLL;
static uint32_t mco_div = MCO_DEFAULT_DIV;

static void mco_apply(void); // Escribe la selección actual en el hardware

void mco_init(void)
{
    // El LSE vive en el dominio de respaldo, protegido contra escritura tras el reset
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess(); // PWR->CR DBP = 1
    __HAL_RCC_LSE_CONFIG(RCC_LSE_ON); // RCC->BDCR LSEON = 1. No se espera: el cristal tarda
    mco_apply();
}

bool mco_set_source(mco_source_t source)
{
    if (source >= NUM_MCO_SRC) {
        return false;
    }
    if ((source == MCO_SRC_LSE) && !mco_lse_ready()) {
        return false; // Sin LSERDY no habría señal; no se reemplaza por el LSI
    }
    mco_source = source;
    mco_apply();
    return true;
}

bool mco_set_div(uint32_t div)
{
    if ((div < MCO_DIV_MIN) || (div > MCO_DIV_MAX)) {
        return false;
    }
    mco_div = div;
    mco_apply();
    return true;
}

mco_source_t mco_get_source(void)
{
    return mco_source;
}

uint32_t mco_get_div(void)
{
    return mco_div;
}

uint32_t mco_get_output_hz(void)
{
    uint32_t source_hz;

    switch (mco_source) {
    case MCO_SRC_HSI:
        source_hz = HSI_VALUE;
        break;
    case MCO_SRC_LSE:
        source_hz = LSE_VALUE;
        break;
    default:
        source_hz = HAL_RCC_GetSysClockFreq(); // SYSCLK es la salida P del PLL
        break;
    }
    return source_hz / mco_div;
}

bool mco_lse_ready(void)
{
    return __HAL_RCC_GET_FLAG(RCC_FLAG_LSERDY) != RESET; // RCC->BDCR LSERDY
}

const char *mco_source_name(mco_source_t source)
{
    static const char *const names[NUM_MCO_SRC] = { "HSI", "LSE", "PLL" };

    return (source < NUM_MCO_SRC) ? names[source] : "?";
}

static void mco_apply(void)
{
    static const uint32_t source_bits[NUM_MCO_SRC] = {
        RCC_MCO1SOURCE_HSI, RCC_MCO1SOURCE_LSE, RCC_MCO1SOURCE_PLLCLK
    };
    static const uint32_t div_bits[MCO_DIV_MAX] = {
        RCC_MCODIV_1, RCC_MCODIV_2, RCC_MCODIV_3, RCC_MCODIV_4, RCC_MCODIV_5
    };

    // Configura además PA8 como AF0 de muy alta velocidad
    HAL_RCC_MCOConfig(RCC_MCO1, source_bits[mco_source], div_bits[mco_div - 1U]);
}
