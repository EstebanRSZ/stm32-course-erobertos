// Core/common/pwm.c — TIM3 canal 1 en PA6 (Arduino D12), 1 kHz, duty de 0 a 100 %
#include "stm32f4xx_hal.h" // Librería HAL
#include "pwm.h" // Prototipos del PWM
#include "system.h" // Error_Handler()

#define PWM_TICK_HZ         1000000U // El contador corre a 1 MHz: 1 tick = 1 us
#define PWM_PERIOD_TICKS    1000U // 1000 ticks = 1 ms = 1 kHz

static TIM_HandleTypeDef htim_pwm; // static: solo este archivo puede usarlo
static bool pwm_started = false; // true cuando la salida PWM ya fue arrancada
static uint32_t pwm_duty = 0U; // Último duty configurado, en porcentaje

static uint32_t pwm_timer_clock_hz(void); // Reloj que recibe TIM3

// Configura TIM3 canal 1 como salida PWM de 1 kHz en PA6 y la arranca en 0 %.
// Mismo orden de todo periférico: relojes, pin, timer, canal, arranque.
void pwm_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración del pin
    TIM_OC_InitTypeDef channel = {0}; // Configuración del canal de salida (output compare)

    // 1. Relojes: GPIOA para el pin, TIM3 para el timer
    __HAL_RCC_GPIOA_CLK_ENABLE(); // Reloj de GPIOA
    __HAL_RCC_TIM3_CLK_ENABLE(); // Reloj de TIM3

    // 2. Pin: PA6 entregado a TIM3 canal 1 mediante AF2
    gpio.Pin       = GPIO_PIN_6; // Pin PA6
    gpio.Mode      = GPIO_MODE_AF_PP; // Función alternativa push-pull
    gpio.Pull      = GPIO_NOPULL; // Sin pull-up ni pull-down
    gpio.Speed     = GPIO_SPEED_FREQ_LOW; // Baja velocidad, suficiente para 1 kHz
    gpio.Alternate = GPIO_AF2_TIM3; // AF2 = TIM3
    HAL_GPIO_Init(GPIOA, &gpio); // Aplica la configuración del pin

    // 3. Base de tiempo: contar a 1 MHz hasta 999, así un periodo dura 1 ms
    htim_pwm.Instance               = TIM3; // Selecciona TIM3
    htim_pwm.Init.Prescaler         = (pwm_timer_clock_hz() / PWM_TICK_HZ) - 1U; // 16 MHz / 1 MHz - 1 = 15
    htim_pwm.Init.CounterMode       = TIM_COUNTERMODE_UP; // Cuenta ascendente
    htim_pwm.Init.Period            = PWM_PERIOD_TICKS - 1U; // ARR = 999
    htim_pwm.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // Sin división adicional
    htim_pwm.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // ARR con preload
    if (HAL_TIM_PWM_Init(&htim_pwm) != HAL_OK) { // Configura el timer en modo PWM
        Error_Handler(); // Si falla, se queda aquí
    }

    // 4. Canal 1: salida en alto mientras el contador es menor que el valor de comparación (CCR)
    channel.OCMode     = TIM_OCMODE_PWM1; // PWM modo 1
    channel.Pulse      = 0U; // CCR inicial: arranca en 0 %
    channel.OCPolarity = TIM_OCPOLARITY_HIGH; // El nivel activo es alto
    channel.OCFastMode = TIM_OCFAST_DISABLE; // Sin modo rápido
    if (HAL_TIM_PWM_ConfigChannel(&htim_pwm, &channel, TIM_CHANNEL_1) != HAL_OK) { // Configura el canal 1
        Error_Handler(); // Si falla, se queda aquí
    }

    // 5. Arranque: no se necesita interrupción, el timer maneja el pin por sí solo
    if (HAL_TIM_PWM_Start(&htim_pwm, TIM_CHANNEL_1) != HAL_OK) { // Habilita la salida y arranca el contador
        Error_Handler(); // Si falla, se queda aquí
    }
    pwm_started = true; // Desde ahora se permite cambiar el duty
}

// Cambia el duty cycle. Devuelve false si el valor está fuera de rango o si la
// salida nunca se arrancó (la aplicación no llamó a pwm_init()).
bool pwm_set_duty(uint32_t percent)
{
    if ((!pwm_started) || (percent > 100U)) { // Sin arrancar o fuera de rango
        return false; // Se rechaza el cambio
    }
    pwm_duty = percent; // Guardamos el porcentaje para poder consultarlo
    __HAL_TIM_SET_COMPARE(&htim_pwm, TIM_CHANNEL_1, percent * (PWM_PERIOD_TICKS / 100U)); // CCR = percent * 10
    return true; // Cambio aceptado
}

// Devuelve el último duty cycle configurado, en porcentaje
uint32_t pwm_get_duty(void)
{
    return pwm_duty; // Duty guardado
}

// TIM3 está en APB1: su reloj es PCLK1, o 2 x PCLK1 cuando el prescaler de APB1 no es 1
static uint32_t pwm_timer_clock_hz(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq(); // Frecuencia actual de APB1

    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) { // ¿Prescaler de APB1 igual a 1?
        return pclk1; // El timer recibe PCLK1
    }
    return 2U * pclk1; // Con otro prescaler, el timer recibe el doble de PCLK1
}
