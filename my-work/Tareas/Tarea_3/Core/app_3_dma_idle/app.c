/* Core/app_3_dma_idle/app.c - Stage 3: recepción por DMA, finalizada por la línea IDLE */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx_hal.h"
#include "app.h"
#include "system.h"

#define TX_TIMEOUT_MS  100U
#define RX_DMA_SIZE    32U       /* Pequeño intencionalmente: fácil de llenar en los experimentos */

static UART_HandleTypeDef huart2;
static DMA_HandleTypeDef hdma_usart2_rx;   /* Estático: la HAL conserva un puntero a él */
static uint8_t rx_dma_buf[RX_DMA_SIZE];    /* El DMA escribe aquí los bytes recibidos */
static volatile bool rx_event_ready = false; /* Activado por el callback, desactivado por app_loop() */
static volatile uint16_t rx_event_size = 0U;
static volatile uint32_t rx_event_type = 0U;
static volatile uint32_t rx_error_count = 0U;
static volatile uint32_t rx_last_error = 0U;

static void uart2_init(void);
static void uart2_start_rx(void);
static void uart2_send_text(const char *text);
static void print_block(uint32_t event_type, uint16_t size);
static void event_name(uint32_t event_type, char *name, size_t name_size);

/* Se ejecuta una sola vez al iniciar, después del clock y el heartbeat.
 * Configura USART2 y su DMA, imprime el mensaje inicial e inicia la primera recepción. */
void app_init(void)
{
    uart2_init();
    uart2_send_text("\r\nStage 3: DMA reception, ended by IDLE.\r\n");
    uart2_start_rx();
}

/* Se ejecuta continuamente, llamado desde main().
 * Cuando el callback anuncia un bloque, toma el evento e imprime el bloque.
 * Después, reporta cualquier error. */
void app_loop(void)
{
    static uint32_t reported_errors = 0U;
    char msg[64];

    if (rx_event_ready) {
        uint16_t size_aux;
        uint32_t type_aux;

        __disable_irq();             /* Tomar el evento: ningún callback puede intervenir */
        size_aux = rx_event_size;
        type_aux = rx_event_type;
        rx_event_ready = false;
        __enable_irq();
        print_block(type_aux, size_aux);
    }

    if (rx_error_count != reported_errors) {
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",
                       (unsigned long)rx_last_error);
        uart2_send_text(msg);
    }
}

/* ---- Interrupciones ---------------------------------------------------- */

/* Interrupt handler de USART2: aquí se reciben los eventos de línea IDLE
 * y los errores de recepción. */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

/* Interrupt handler del stream 5 de DMA1: aquí se reciben los eventos
 * de buffer lleno (TC) y los errores del DMA.
 * Sin él, la HAL nunca sabe que el DMA ha finalizado. */
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

/* Llamado por HAL_UART_Init(), justo antes de escribir los registros de USART.
 * Escribimos nuestra propia versión porque la HAL define esta función como __weak.
 * Prepara todo lo relacionado con USART2: clocks, pines, stream del DMA y NVIC. */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio = {0};

    if (huart->Instance != USART2) {
        return;
    }

    /* 1. Clocks: USART2, sus pines (GPIOA) y su controlador DMA (DMA1) */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    /* 2. Pines: PA2 = TX, PA3 = RX, ambos conectados a USART2 mediante AF7 */
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* 3. DMA: stream 5, canal 4, es la línea de solicitud de USART2_RX */
    hdma_usart2_rx.Instance                 = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;       /* Mismo registro de datos */
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;        /* Siguiente posición del buffer */
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL;             /* Se detiene cuando está lleno */
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;

    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) {
        Error_Handler();
    }

    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx);  /* El handle de UART ahora conoce su DMA de RX */

    /* 4. NVIC: el stream del DMA (TC) y USART2 (IDLE, errores) */
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 1);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

/* Llamado por la HAL, dentro de una interrupción, cuando llega un bloque (IDLE o TC).
 * Escribimos nuestra propia versión porque la HAL define esta función como __weak.
 * Size = número de bytes en rx_dma_buf. Anuncia el bloque y reinicia la recepción. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2) {
        rx_event_size = Size;
        rx_event_type = HAL_UARTEx_GetRxEventType(huart);
        rx_event_ready = true;
        uart2_start_rx();            /* El DMA vuelve a llenar el mismo buffer; ver el texto */
    }
}

/* Llamado por la HAL, dentro de una interrupción, cuando USART2 o su DMA reportan un error.
 * Escribimos nuestra propia versión porque la HAL define esta función como __weak.
 * En modo DMA, cada error detiene la recepción, por lo que se registra y se reinicia. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_last_error = HAL_UART_GetError(huart);
        rx_error_count++;
        uart2_start_rx();
    }
}

/* ---- Funciones privadas ------------------------------------------------ */

/* Configura el handle de USART2 y llama a HAL_UART_Init().
 * Los clocks, pines, DMA y NVIC ahora son configurados por HAL_UART_MspInit(),
 * función que HAL_UART_Init() llama internamente. */
static void uart2_init(void)
{
    huart2.Instance          = USART2;
    huart2.Init.BaudRate      = 115200U;
    huart2.Init.WordLength    = UART_WORDLENGTH_8B;
    huart2.Init.StopBits      = UART_STOPBITS_1;
    huart2.Init.Parity        = UART_PARITY_NONE;
    huart2.Init.Mode          = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl     = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }
}

/* Inicia la recepción por DMA en rx_dma_buf hasta que se detecte una línea IDLE
 * o hasta que el buffer esté lleno.
 * La HAL también activa el evento Half Transfer (HT), pero lo desactivamos. */
static void uart2_start_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma_buf, RX_DMA_SIZE) == HAL_OK) {
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT);
    }
}

/* Envía una cadena de caracteres de C y espera hasta que termine la transmisión
 * (bloqueante, como en Stage 1). */
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text,
                           (uint16_t)strlen(text), TX_TIMEOUT_MS);
}

/* Imprime un bloque recibido como "[EVENT size bytes] 'text'", leyendo rx_dma_buf
 * directamente. Los bytes que no se pueden mostrar, como '\r', aparecen como '.'. */
static void print_block(uint32_t event_type, uint16_t size)
{
    char name[5];                    /* Espacio para "IDLE" + '\0' */
    char text[RX_DMA_SIZE + 1U];
    char msg[RX_DMA_SIZE + 32U];

    if (size > RX_DMA_SIZE) {
        size = RX_DMA_SIZE;          /* Nunca leer más allá del buffer */
    }

    for (uint16_t i = 0U; i < size; i++) {
        uint8_t byte_aux = rx_dma_buf[i];
        text[i] = ((byte_aux >= 0x20U) && (byte_aux < 0x7FU)) ? (char)byte_aux : '.';
    }

    text[size] = '\0';
    event_name(event_type, name, sizeof name);

    (void)snprintf(msg, sizeof msg, "[%s %u bytes] '%s'\r\n",
                   name, (unsigned int)size, text);

    uart2_send_text(msg);
}

/* Escribe el nombre de un evento obtenido de HAL_UARTEx_GetRxEventType()
 * en name[], un arreglo que pertenece a la función que lo llama
 * (el mismo patrón utilizado en rx_ring_get()). */
static void event_name(uint32_t event_type, char *name, size_t name_size)
{
    switch (event_type) {
    case HAL_UART_RXEVENT_IDLE:
        (void)snprintf(name, name_size, "IDLE");
        break;

    case HAL_UART_RXEVENT_TC:
        (void)snprintf(name, name_size, "TC");
        break;

    case HAL_UART_RXEVENT_HT:
        (void)snprintf(name, name_size, "HT");
        break;

    default:
        (void)snprintf(name, name_size, "?");
        break;
    }
}