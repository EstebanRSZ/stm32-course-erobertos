/* Core/app_2_interrupt/app.c - Stage 2: interrupt reception */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx_hal.h"
#include "app.h"
#include "system.h"
#include "cmd_parser.h"
#include "commands.h"

#define TX_TIMEOUT_MS  100U // timeout para HAL_UART_Transmit() en milisegundos
#define RX_RING_SIZE   64U    // tamaño del búfer circular de recepción, potencia de 2 para simplificar el cálculo del índice

static UART_HandleTypeDef huart2;
static uint8_t rx_byte;                // el hal almacena aca el byte recibido, luego lo pasamos al ring buffer en HAL_UART_RxCpltCallback()
static uint8_t rx_ring[RX_RING_SIZE];
static volatile uint16_t rx_head = 0U; /* written only by the interrupt */
static volatile uint16_t rx_tail = 0U; /* written only by app_loop() */
static volatile uint32_t rx_error_count = 0U;
static volatile uint32_t rx_last_error = 0U;

static void uart2_init(void);
static void uart2_start_rx(void);
static void uart2_send_text(const char *text);
static void rx_ring_put(uint8_t byte_to_put);
static bool rx_ring_get(uint8_t *byte_to_get);

#define LINE_MAX_LEN  63U       /* Longitud máxima de la línea de comandos, sin incluir '\0' */

static char line[LINE_MAX_LEN + 1U];
static uint16_t line_len = 0U;
static bool line_too_long = false;

static void line_add_byte(uint8_t new_byte);
static void line_execute(void);


/* Agrega un byte recibido a la línea que se está escribiendo y hace eco de él.
 * Enter (\r, \n o \r\n) finaliza la línea y ejecuta line_execute(). */
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U;

    if ((new_byte == '\n') && (previous_byte == '\r')) {
        previous_byte = new_byte;
        return;                         /* Segunda parte de "\r\n": ya fue procesada */
    }
    previous_byte = new_byte;

    if ((new_byte == '\r') || (new_byte == '\n')) {    /* Fin de línea */
        uart2_send_text("\r\n");
        line_execute();
        uart2_send_text("> ");
    } else if ((new_byte == '\b') || (new_byte == 0x7FU)) {
        if ((line_len > 0U) && !line_too_long) {
            line_len--;
            uart2_send_text("\b \b");
        }
    } else if (line_len < LINE_MAX_LEN) {
        line[line_len] = (char)new_byte;
        line_len++;
        (void)HAL_UART_Transmit(&huart2, &new_byte, 1U, TX_TIMEOUT_MS);   /* Echo del byte */
    } else {
        line_too_long = true;           /* Continuar leyendo, pero rechazar la línea */
    }
}

/* Turns the finished line into a C string, parses it and runs the command,
   then empties the line for the next one. Empty lines are ignored. */
static void line_execute(void)
{
    cmd_t cmd;
    char reply[96];

    if (line_too_long) {
        uart2_send_text("error: line too long\r\n");
    } else {
        line[line_len] = '\0';          /* the C string contract */
        if (cmd_parse(line, &cmd)) {    /* false for an empty line */
            commands_execute(&cmd, reply, sizeof reply);
            uart2_send_text(reply);
            uart2_send_text("\r\n");
        }
    }
    line_len = 0U;
    line_too_long = false;
}


/* Runs once at start-up, after the clock and the heartbeat.
 * Configures USART2, prints the banner and starts the first reception. */
void app_init(void)
{
    uart2_init();
    uart2_send_text("\r\nStage 2: interrupt reception.\r\n> ");
    uart2_start_rx();
}

/* Alimenta el búfer de línea con los bytes recibidos y reporta errores de UART. */
void app_loop(void)
{
    static uint32_t reported_errors = 0U;
    uint8_t byte_aux;
    char msg[64];
    

    while (rx_ring_get(&byte_aux)) {
        line_add_byte(byte_aux);
    }

    /* 2. Report reception errors seen by the interrupt */
    if (rx_error_count != reported_errors) {
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",
                       (unsigned long)rx_last_error);
        uart2_send_text(msg);
    }
}

/* ---- Interrupt side ---------------------------------------------------- */

/* Interrupt handler for USART2: its name must match the vector table.
 * It only passes the event to the HAL, which finds out what happened. */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

/* Called by the HAL, inside the interrupt, when the requested byte has arrived.
 * We write our own version because the HAL defines this function as __weak
 * (an empty placeholder), so the linker uses ours instead.
 * It stores the byte in the ring and asks for the next one. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_ring_put(rx_byte);
        uart2_start_rx();             /* ask the HAL for the next byte */
    }
}

/* Called by the HAL, inside the interrupt, when USART2 reports an error.
 * We write our own version because the HAL defines this function as __weak
 * (an empty placeholder), so the linker uses ours instead.
 * It records the error and restarts the reception. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_last_error = HAL_UART_GetError(huart);
        rx_error_count++;
        uart2_start_rx();             /* an overrun stops reception: start it again */
    }
}

/* ---- Private functions ------------------------------------------------- */

/* Configures USART2 for 115200 8N1 on PA2/PA3 and lets it interrupt the CPU.
 * Steps 1 to 3 are the same as in Stage 1; step 4 is new. */
static void uart2_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. Habilita los relojes de USART2 en APB1 y de GPIOA en AHB1. */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* 2. AF7 conecta PA2 (TX) y PA3 (RX) con USART2. */
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* 3. Configura USART2 a 115200 8N1, con TX y RX sin control de flujo. */
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200U;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }

    /* 4. Habilita la IRQ de USART2 con mayor prioridad que el heartbeat. */
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

/* Asks the HAL to receive one byte by interrupt into rx_byte.
 * Returns at once; the byte arrives later, through HAL_UART_RxCpltCallback(). */
static void uart2_start_rx(void)
{
    /* HAL_BUSY is normal after a framing or noise error: reception is still running */
    (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1U);
}

/* Sends a C string and waits until it has left (blocking, as in Stage 1). */
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text,
                           (uint16_t)strlen(text), TX_TIMEOUT_MS);
}

/* Ring buffer, producer side: called only from the interrupt.
 * Stores byte_to_put at rx_head. If the ring is full, the byte is dropped. */
static void rx_ring_put(uint8_t byte_to_put)
{
    uint16_t next = (uint16_t)((rx_head + 1U) & (RX_RING_SIZE - 1U));

    if (next != rx_tail) {
        rx_ring[rx_head] = byte_to_put;
        rx_head = next;
    }
}

/* Ring buffer, consumer side: called only from app_loop().
 * Copies the oldest byte into *byte_to_get. Returns false if the ring is empty. */
static bool rx_ring_get(uint8_t *byte_to_get)
{
    if (rx_tail == rx_head) {
        return false;
    }
    *byte_to_get = rx_ring[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1U) & (RX_RING_SIZE - 1U));
    return true;
}
