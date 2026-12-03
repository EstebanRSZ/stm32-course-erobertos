// Core/common/system.c — configuración del reloj y manejo de errores
#include "stm32f4xx_hal.h"
#include "system.h"

/*
 * Árbol de reloj:
 *   HSI 16 MHz / PLLM 8   = 2 MHz   (entrada del VCO; RM0383 recomienda 2 MHz)
 *   2 MHz      * PLLN 100 = 200 MHz (salida del VCO, rango 100..432 MHz)
 *   200 MHz    / PLLP 2   = 100 MHz (SYSCLK)
 *   200 MHz    / PLLQ 4   = 50 MHz  (dominio USB/SDIO, no se usa)
 *   AHB /1 = 100 MHz, APB1 /2 = 50 MHz (máximo permitido), APB2 /1 = 100 MHz
 */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    // Regulador interno en escala 1: necesaria para superar 84 MHz
    __HAL_RCC_PWR_CLK_ENABLE(); // RCC->APB1ENR |= RCC_APB1ENR_PWREN
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1); // PWR->CR VOS = 11

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI; // El HSE queda apagado: PH1 es un GPIO
    osc.PLL.PLLM = 8;
    osc.PLL.PLLN = 100;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 4;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) { // Enciende el PLL y espera PLLRDY
        Error_Handler();
    }

    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    // 3 estados de espera: la Flash no alcanza a responder a 100 MHz (3,3 V)
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) {
        Error_Handler();
    }
}

// Si el prescaler del bus no es 1, sus timers reciben el doble de PCLK
uint32_t system_apb1_timer_hz(void)
{
    uint32_t pclk = HAL_RCC_GetPCLK1Freq();

    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {
        return pclk;
    }
    return 2U * pclk; // 2 * 50 MHz = 100 MHz
}

uint32_t system_apb2_timer_hz(void)
{
    uint32_t pclk = HAL_RCC_GetPCLK2Freq();

    if ((RCC->CFGR & RCC_CFGR_PPRE2) == RCC_CFGR_PPRE2_DIV1) {
        return pclk; // 100 MHz
    }
    return 2U * pclk;
}

void Error_Handler(void)
{
    __disable_irq(); // El blinky se congela: falla visible
    while (1) {
        // Quedarse aquí; el depurador muestra dónde terminamos
    }
}
