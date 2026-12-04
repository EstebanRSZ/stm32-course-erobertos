// Core/common/uart_link.h — USART2 con DMA: recepción ping-pong y transmisión con doble buffer
#ifndef UART_LINK_H
#define UART_LINK_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"

// Handles usados por stm32f4xx_it.c
extern UART_HandleTypeDef huart2;
extern DMA_HandleTypeDef hdma_usart2_rx;
extern DMA_HandleTypeDef hdma_usart2_tx;

void uart_link_init(void); // Configura USART2 y arranca la recepción

// Consultas para get_next_event() (no modifican nada)
bool uart_link_rx_ready(void); // Hay un bloque recibido sin procesar
bool uart_link_error_pending(void); // Hay un error o una pausa sin reportar
bool uart_link_tx_waiting(void); // Hay texto en espera y el DMA está libre

// Acciones de los estados de la FSM
void uart_link_process_rx(void); // Procesa un bloque: arma líneas y ejecuta comandos
void uart_link_report_errors(void); // Avisa por la terminal
void uart_link_flush(void); // Entrega al DMA el texto en espera

void uart_link_send_text(const char *text); // Encola texto; no bloquea
uint16_t uart_link_tx_free(void); // Bytes que todavía caben en espera de envío

#endif // UART_LINK_H
