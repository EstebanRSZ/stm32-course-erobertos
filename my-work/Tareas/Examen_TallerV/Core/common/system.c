// Core/common/system.c — configuración del reloj y manejo de errores

/* -
 * Configura el reloj del STM32 a 100 MHz con el HSI y el PLL, y fija los divisores de
 * los buses. Calcula el reloj que reciben los timers y centraliza el manejo de fallas de
 * inicialización.
 */

#include "stm32f4xx_hal.h" // Librería HAL: configuración de relojes (RCC) y energía (PWR)
#include "system.h" // Prototipos de este módulo

// Árbol de reloj:
//   HSI 16 MHz / PLLM 8   = 2 MHz   (entrada del VCO, por diseño fisico por parte de ST se recomienda 2 MHz)
//   2 MHz      * PLLN 100 = 200 MHz (salida del VCO, rango 100..432 MHz)
//   200 MHz    / PLLP 2   = 100 MHz (SYSCLK, para obtener su valor maximo)
//   200 MHz    / PLLQ 4   = 50 MHz  (dominio USB/SDIO, no se usa)
//   AHB /1 = 100 MHz, APB1 /2 = 50 MHz (máximo permitido), APB2 /1 = 100 MHz
void SystemClock_Config(void) // Configurams el árbol de reloj del microcontrolador
{
    RCC_OscInitTypeDef osc = {0}; // Estructura para los osciladores y el PLL, inicializada en cero
    RCC_ClkInitTypeDef clk = {0}; // Estructura para los divisores de los buses, inicializada en cero

    __HAL_RCC_PWR_CLK_ENABLE(); // Da reloj al periférico PWR para poder configurar el regulador de voltaje
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1); // Regulador de voltaje en su nivel de mayor rendimiento (PWR->CR, bits VOS)

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI; // El oscilador que se va a configurar es el interno HSI (16 MHz)
    osc.HSIState = RCC_HSI_ON; // Enciende el HSI
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT; // Usa el ajuste de fábrica de la frecuencia del HSI
    osc.PLL.PLLState = RCC_PLL_ON; // Enciende el PLL (multiplicador de frecuencia)
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI; // El HSE queda apagado: PH1 es un GPIO
    osc.PLL.PLLM = 8; // Divide los 16 MHz entre 8: el PLL recibe 2 MHz
    osc.PLL.PLLN = 100; // Multiplica por 100: el oscilador interno del PLL (VCO) queda en 200 MHz
    osc.PLL.PLLP = RCC_PLLP_DIV2; // Divide el VCO entre 2 y ahi salen 100 MHz para el procesador
    osc.PLL.PLLQ = 4; // Divide el VCO entre 4 para USB/SDIO (obligatorio llenarlo, no se usa).
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) { // Aplica la configuración y espera a que el PLL se estabilice (PLLRDY)
        Error_Handler(); // Si falló, el programa se detiene
    }

    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | // Se van a configurar el reloj del sistema, el bus AHB (HCLK)...
                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2; // ...y los dos buses de periféricos APB1 y APB2
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; // El reloj del sistema (SYSCLK) sale del PLL=100 MHz
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1; // Bus AHB (núcleo, memoria, DMA) sin dividir = 100 MHz
    clk.APB1CLKDivider = RCC_HCLK_DIV2; // Bus APB1 dividido entre 2 para tener 50 MHz, que es su máximo
    clk.APB2CLKDivider = RCC_HCLK_DIV1; // Bus APB2 sin dividir = 100 MHz
    // 3 estados de espera: la Flash no alcanza a responder a 100 MHz (3,3 V)
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) { // Aplica los divisores; si falla...
        Error_Handler(); // ...el programa se detiene
    }
}

uint32_t system_apb1_timer_hz(void) // Devuelve la frecuencia con la que cuentan los timers del bus APB1
{
    uint32_t pclk = HAL_RCC_GetPCLK1Freq(); // Frecuencia actual del bus APB1 (50 MHz)

    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) { // ¿El divisor de APB1 es 1? (campo PPRE1 de RCC->CFGR)
        return pclk; // Con divisor 1, el timer recibe la misma frecuencia del bus
    }
    return 2U * pclk; // Divisor distinto de 1: el hardware duplica el reloj (2 * 50 = 100 MHz)
}

uint32_t system_apb2_timer_hz(void) // Devuelve la frecuencia con la que cuentan los timers del bus APB2
{
    uint32_t pclk = HAL_RCC_GetPCLK2Freq(); // Frecuencia actual del bus APB2 (100 MHz)

    if ((RCC->CFGR & RCC_CFGR_PPRE2) == RCC_CFGR_PPRE2_DIV1) { // ¿El divisor de APB2 es 1? (campo PPRE2 de RCC->CFGR)
        return pclk; // 100 MHz
    }
    return 2U * pclk; // Si no fuera 1, el timer recibiría el doble
}

void Error_Handler(void) // Trampa para fallas de inicialización
{
    __disable_irq(); // Apaga las interrupciones: el blinky se congela y la falla se nota
    while (1) { // Lazo infinito, el programa no continúa con hardware mal configurado
    }
}
