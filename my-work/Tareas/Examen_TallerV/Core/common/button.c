// Core/common/button.c — misma lógica de la Tarea_2 (EXTI + one-pulse), con HAL y
// validando además la liberación antes de aceptar otra pulsación

/* -
 * Filtra el rebote del pulsador del joystick en PA0. EXTI0 avisa del primer flanco y
 * TIM10 da una ventana de 30 ms para confirmar la pulsación. Exige dos lecturas
 * consecutivas en alto para confirmar que se soltó y permitir otro cambio de pantalla.
 */

#include "button.h" // Prototipos y constantes
#include "system.h" // Error_Handler() y reloj de los timers

#define BUTTON_PORT     GPIOA // Puerto del pulsador
#define DEBOUNCE_TICK_HZ 10000U // 1 tick = 0,1 ms

TIM_HandleTypeDef htim10; // Handle de TIM10

static bool held = false; // true: pulsación aceptada y todavía sin liberar
static uint8_t release_count = 0U; // Ventanas seguidas con el pin en alto

static void window_start(void); // Arranca la ventana de 30 ms
static void edge_unmask(void); // Vuelve a habilitar la interrupción del pin

void button_init(void) // Configura el pulsador y su timer
{
    GPIO_InitTypeDef gpio = {0}; // Configuración del pin

    __HAL_RCC_GPIOA_CLK_ENABLE(); // Da reloj al puerto A
    __HAL_RCC_TIM10_CLK_ENABLE(); // Da reloj a TIM10 (RCC->APB2ENR, bit TIM10EN)

    htim10.Instance = TIM10; // El handle corresponde a TIM10
    htim10.Init.Prescaler = (system_apb2_timer_hz() / DEBOUNCE_TICK_HZ) - 1U; // Prescaler: 100 MHz / 10 kHz - 1 = 9999, el contador avanza cada 0,1 ms
    htim10.Init.CounterMode = TIM_COUNTERMODE_UP; // Cuenta hacia arriba
    htim10.Init.Period = (BUTTON_DEBOUNCE_MS * (DEBOUNCE_TICK_HZ / 1000U)) - 1U; // Periodo: 300 - 1, o sea 300 pasos de 0,1 ms = 30 ms
    htim10.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1; // Sin división adicional
    htim10.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE; // Sin precarga de ARR
    if (HAL_TIM_Base_Init(&htim10) != HAL_OK) { // Escribe en TIM10 el prescaler y el periodo
        Error_Handler(); // Si falla, se detiene
    }
    SET_BIT(htim10.Instance->CR1, TIM_CR1_OPM); // Modo one-pulse: el timer cuenta una sola vez y se detiene solo (bit OPM)
    __HAL_TIM_CLEAR_FLAG(&htim10, TIM_FLAG_UPDATE); // Inicializar deja la bandera de desborde en 1: se borra para no interrumpir de inmediato
    __HAL_TIM_ENABLE_IT(&htim10, TIM_IT_UPDATE); // Interrupción al terminar la ventana (bit UIE)
    HAL_NVIC_SetPriority(TIM1_UP_TIM10_IRQn, 4, 0); // Prioridad 4 para TIM10
    HAL_NVIC_EnableIRQ(TIM1_UP_TIM10_IRQn); // Habilita su interrupción

    gpio.Pin = BUTTON_PIN; // PA0
    gpio.Mode = GPIO_MODE_IT_FALLING; // PA0 como entrada que interrumpe en el flanco de bajada (al presionar)
    gpio.Pull = GPIO_PULLUP; // Suelto = alto; presionado = GND
    HAL_GPIO_Init(BUTTON_PORT, &gpio); // Aplica la configuración
    __HAL_GPIO_EXTI_CLEAR_IT(BUTTON_PIN); // Borra una interrupción que pudo quedar pendiente al activar el pull-up
    HAL_NVIC_SetPriority(EXTI0_IRQn, 4, 0); // Prioridad 4 para EXTI0
    HAL_NVIC_EnableIRQ(EXTI0_IRQn); // Habilita su interrupción
}

void button_start_debounce(void) // Se llama al detectar el primer flanco
{
    CLEAR_BIT(EXTI->IMR, BUTTON_PIN); // Los rebotes dejan de interrumpir
    window_start(); // Empieza la ventana de 30 ms
}

// Se llama al vencer la ventana.
//  - Sin pulsación aceptada: si el pin sigue en bajo es válida; si no, era ruido.
//  - Con pulsación aceptada: se abren ventanas hasta ver el pin en alto dos veces seguidas.
bool button_end_window(void) // Decide si la pulsación es válida
{
    bool pressed = (HAL_GPIO_ReadPin(BUTTON_PORT, BUTTON_PIN) == GPIO_PIN_RESET); // Pin en bajo = botón presionado

    if (!held) { // ¿Es una pulsación nueva?
        if (!pressed) { // ¿Ya no está presionado? Era ruido
            edge_unmask(); // Vuelve a escuchar flancos
            return false; // No contar
        }
        held = true; // Pulsación aceptada
        release_count = 0U; // Reinicia el conteo de liberación
        window_start(); // Otra ventana para vigilar que lo suelten
        return true; // Única vez que devuelve true
    }
    release_count = pressed ? 0U : (uint8_t)(release_count + 1U); // Cuenta ventanas seguidas suelto; si vuelve a bajo, reinicia
    if (release_count >= BUTTON_RELEASE_WINDOWS) { // ¿Dos ventanas seguidas suelto?
        held = false; // Liberación confirmada
        edge_unmask(); // Listo para la siguiente pulsación
    } else { // Aún no se confirma
        window_start(); // Otra ventana
    }
    return false; // No es una pulsación nueva
}

// ---- Funciones privadas ------------------------------------------------

static void window_start(void) // Abre una ventana de TIM10
{
    __HAL_TIM_SET_COUNTER(&htim10, 0U); // Contador desde cero
    __HAL_TIM_ENABLE(&htim10); // Enciende TIM10: empieza a contar (bit CEN)
}

static void edge_unmask(void) // Rehabilita el flanco de PA0
{
    __HAL_GPIO_EXTI_CLEAR_IT(BUTTON_PIN); // Borra el aviso pendiente que dejaron los rebotes (registro EXTI->PR)
    SET_BIT(EXTI->IMR, BUTTON_PIN); // Quita la máscara: EXTI0 vuelve a interrumpir
}
