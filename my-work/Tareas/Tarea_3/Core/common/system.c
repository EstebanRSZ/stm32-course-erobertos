// Core/common/system.c — configuración del reloj y manejo de errores
#include "stm32f4xx_hal.h" // Librería HAL
#include "system.h" // Prototipos de este archivo

// SystemClock_Config
// Usa el oscilador interno HSI a 16 MHz.
// Sin PLL: la configuración de reloj más simple posible.
void SystemClock_Config(void) {
  RCC_OscInitTypeDef RCC_OscInitStruct = {0}; // Configuración de los osciladores, inicia en ceros
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0}; // Configuración de los relojes de buses, inicia en ceros
  // El HSI ya está encendido desde el reset: se confirma y se usa
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI; // Se va a configurar el HSI
  RCC_OscInitStruct.HSIState = RCC_HSI_ON; // HSI encendido
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT; // Calibración de fábrica
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE; // No se modifica el PLL, no se usa
  HAL_RCC_OscConfig(&RCC_OscInitStruct); // Aplica la configuración del oscilador
  // Selecciona el HSI como SYSCLK, con todos los divisores de bus en 1
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                                RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2; // Relojes a configurar
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI; // SYSCLK = HSI
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1; // HCLK = 16 MHz
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1; // APB1 = 16 MHz
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1; // APB2 = 16 MHz
  // FLASH_LATENCY_0 = cero estados de espera, correcto para 16 MHz
  HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);
}

// Punto de parada ante un error grave
void Error_Handler(void)
{
    __disable_irq(); // Detiene toda interrupción: el heartbeat se congela, un "CPU bloqueada" visible
    while (1) { // Lazo infinito
        // Quedarse aquí; el depurador muestra dónde terminamos
    }
}
