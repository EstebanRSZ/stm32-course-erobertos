// Core/common/heartbeat.c — LED de estado de la Breadboard v2

/* -
 * Configura TIM11 para avisar cada 250 ms y prepara PH1 como salida. Cuando la FSM
 * atiende el aviso, llama a heartbeat_toggle() para cambiar el estado del LED. Un ciclo
 * completo de encendido y apagado dura 500 ms.
 */

#include "heartbeat.h" // Prototipos, HEARTBEAT_MS y htim11
#include "system.h" // Error_Handler() y reloj de los timers

#define HB_TICK_HZ    10000U // El contador corre a 10 kHz: 1 tick = 0,1 ms
#define HB_LED_PORT   GPIOH // Puerto del LED de estado
#define HB_LED_PIN    GPIO_PIN_1 // Pin del LED de estado (PH1)

TIM_HandleTypeDef htim11; // Handle de TIM11: guarda su configuración para la HAL

void heartbeat_init(void) // Prepara el pin del LED y el timer que marca los 250 ms
{
    GPIO_InitTypeDef gpio = {0}; // Configuración del pin, inicializada en cero

    __HAL_RCC_GPIOH_CLK_ENABLE(); // Da reloj al puerto H (RCC->AHB1ENR, bit GPIOHEN)
    __HAL_RCC_TIM11_CLK_ENABLE(); // Da reloj a TIM11 (RCC->APB2ENR, bit TIM11EN)

    gpio.Pin = HB_LED_PIN; // Se configura solo PH1
    gpio.Mode = GPIO_MODE_OUTPUT_PP; // Salida digital push-pull (puede poner alto y bajo)
    gpio.Pull = GPIO_NOPULL; // Sin resistencia pull-up ni pull-down
    gpio.Speed = GPIO_SPEED_FREQ_LOW; // Flancos lentos: sobra para un LED
    HAL_GPIO_Init(HB_LED_PORT, &gpio); // Escribe la configuración en los registros del puerto H

    htim11.Instance = TIM11; // El handle corresponde a TIM11
    htim11.Init.Prescaler = (system_apb2_timer_hz() / HB_TICK_HZ) - 1U; // PSC: 100 MHz / 10 kHz - 1 = 9999, el contador avanza cada 0,1 ms
    htim11.Init.CounterMode = TIM_COUNTERMODE_UP; // Cuenta hacia arriba
    htim11.Init.Period = (HEARTBEAT_MS * (HB_TICK_HZ / 1000U)) - 1U; // ARR: 2500 - 1, desborda cada 2500 ticks = 250 ms
    htim11.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1; // No divide el reloj de los filtros de entrada (no se usan)
    htim11.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // Un cambio de ARR se aplica en el siguiente desborde (bit ARPE)
    if (HAL_TIM_Base_Init(&htim11) != HAL_OK) { // Escribe PSC y ARR en TIM11
        Error_Handler(); // Si falló, el programa se detiene
    }
    __HAL_TIM_CLEAR_FLAG(&htim11, TIM_FLAG_UPDATE); // Inicializar deja la bandera de desborde (UIF) en 1: se borra para no interrumpir de inmediato

    HAL_NVIC_SetPriority(TIM1_TRG_COM_TIM11_IRQn, 5, 0); // Prioridad 5 en el NVIC (número mayor = menos urgente)
    HAL_NVIC_EnableIRQ(TIM1_TRG_COM_TIM11_IRQn); // Habilita la interrupción de TIM11 en el NVIC
    if (HAL_TIM_Base_Start_IT(&htim11) != HAL_OK) { // Arranca el timer (bit CEN) y habilita su interrupción de desborde (bit UIE)
        Error_Handler(); // Si no arrancó, el programa se detiene
    }
}

void heartbeat_toggle(void) // La llama la FSM cada 250 ms
{
    HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN); // Invierte el estado de PH1 (encendido <-> apagado)
}
