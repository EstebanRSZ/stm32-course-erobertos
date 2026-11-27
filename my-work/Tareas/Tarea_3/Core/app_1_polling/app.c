// Core/app_1_polling/app.c — Etapa 1: UART bloqueante (polling)
#include <stdio.h>  // snprintf()
#include <string.h> // strlen()
#include "stm32f4xx_hal.h" // Librería HAL 
#include "app.h"
#include "system.h"

#define TX_TIMEOUT_MS   100U //Tiempo máximo que aceptamos esperar una transmisión
#define RX_TIMEOUT_MS   10U //Cuánto espera app_loop() por un byte
#define TICK_PERIOD_MS  1000U // Una línea "tick" por segundo

static UART_HandleTypeDef huart2; //para transmitir y recibir por USART2

static void uart2_init(void); //Configura USART2 a 115200 8N1 en PA2/PA3, sin interrupciones
static void uart2_send_text(const char *text); //Cadena de texto por USART2 y es bloqueante e ignora errores

// Se ejecuta una sola vez al iniciar, después del reloj y el heartbeat.
void app_init(void)// Configura USART2 e imprime el mensaje inicial.
{
    uart2_init(); //Inicializacion del USART2 a 115200 8N1 en PA2/PA3, sin interrupciones
    uart2_send_text("\r\nStage 1: polling. Type something.\r\n"); //Mensaje inicial
}



// Se ejecuta continuamente, llamado desde main(). Una vez por segundo imprime una línea tick, el resto del tiempo espera hasta RX_TIMEOUT_MS por un byte y lo
//describe. Mientras espera dentro de HAL_UART_Receive(), nada más se ejecuta
void app_loop(void)
{
    static uint32_t last_tick_ms = 0U; // Momento del último tick (static, conserva su valor)
    static uint32_t tick_count = 0U; // Número de ticks impresos
    uint8_t byte_aux; // Byte recibido
    char msg[40];  // Texto a transmitir

    // 1. Una vez por segundo, mostrar que el lazo sigue vivo, y en qué momento
    if ((HAL_GetTick() - last_tick_ms) >= TICK_PERIOD_MS) { //La resta sin signo soporta el desborde del contador
        last_tick_ms = HAL_GetTick(); //Momento del tick
        tick_count++; //Incrementa el número de ticks impresos
        (void)snprintf(msg, sizeof msg, "tick %lu at %lu ms\r\n", (unsigned long)tick_count, (unsigned long)last_tick_ms); // Aca se prepara el mensaje a transmitir
        uart2_send_text(msg); //Se transmite el mensaje por USART2 y espera hasta que haya salido (es bloqueante)
    }

    // 2. Esperar hasta RX_TIMEOUT_MS por un byte y describirlo
    if (HAL_UART_Receive(&huart2, &byte_aux, 1U, RX_TIMEOUT_MS) == HAL_OK) { //Se recibió un byte
        char shown = ((byte_aux >= 0x20U) && (byte_aux < 0x7FU)) ? (char)byte_aux : '.'; // No imprimible -> '.' 
        (void)snprintf(msg, sizeof msg, "rx: '%c' 0x%02X\r\n", shown, byte_aux); // Aca se prepara el mensaje a transmitir
        uart2_send_text(msg); //Se transmite el mensaje por USART2 y espera hasta que haya salido (es bloqueante)
    }
}


// Configura USART2 a 115200 8N1 en PA2/PA3, en el mismo orden que
// heartbeat_init(): relojes, pines, periférico. Sin interrupciones en esta etapa.
static void uart2_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    // 1. Relojes: USART2 (en APB1) y GPIOA (sus pines)
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    // 2. Pines: PA2 = TX, PA3 = RX, ambos entregados a USART2 mediante AF7
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;  // Función alternativa push-pull
    gpio.Pull      = GPIO_PULLUP; // Una línea UART en reposo está en alto
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;  // Alta velocidad de conmutación
    gpio.Alternate = GPIO_AF7_USART2; // AF7 = USART2
    HAL_GPIO_Init(GPIOA, &gpio); // Inicializacion los pines PA2 y PA3

    // 3. Periférico: 115200 baudios, 8N1, transmisión y recepción, sin control de flujo
    huart2.Instance          = USART2; //USART2 en APB1
    huart2.Init.BaudRate     = 115200U;   // Baudios
    huart2.Init.WordLength   = UART_WORDLENGTH_8B; // 8 bits de datos
    huart2.Init.StopBits     = UART_STOPBITS_1; // 1 bit de parada
    huart2.Init.Parity       = UART_PARITY_NONE; // Sin bit de paridad
    huart2.Init.Mode         = UART_MODE_TX_RX; // Habilita TX y RX
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;  // Sin control de flujo por hardware
    huart2.Init.OverSampling = UART_OVERSAMPLING_16; // 16 muestras por bit

    if (HAL_UART_Init(&huart2) != HAL_OK) { // Inicialización del periférico USART2
        Error_Handler(); // Si falla, se queda en un bucle infinito
    }

    // 4. NVIC: nada que hacer, polling no usa interrupciones
}

// Envía una cadena de C y espera hasta que haya salido (bloqueante). Ya que perder un mensaje de texto no es grave, así que el estado se ignora a propósito.
static void uart2_send_text(const char *text) 
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text, (uint16_t)strlen(text), TX_TIMEOUT_MS); //Transmite el texto por USART2 y espera hasta que haya salido (bloqueante)
}