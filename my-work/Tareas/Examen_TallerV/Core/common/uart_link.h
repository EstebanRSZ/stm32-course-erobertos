// Core/common/uart_link.h — USART2 con DMA: recepción ping-pong y transmisión con doble buffer

/* -
 * Declara cómo iniciar el enlace UART, consultar eventos, procesar la recepción y
 * encolar o arrancar un envío. También expone los handles que usan los vectores de
 * USART2 y sus dos DMA.
 */

#ifndef UART_LINK_H // Guarda de inclusión: evita incluir el archivo dos veces
#define UART_LINK_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include <stdint.h> // Tipos enteros de tamaño fijo
#include "stm32f4xx_hal.h" // Tipos de handle de UART y DMA

// Handles usados por stm32f4xx_it.c
extern UART_HandleTypeDef huart2; // Handle de USART2 (configuración y estado del periférico)
extern DMA_HandleTypeDef hdma_usart2_rx; // Handle del DMA de recepción
extern DMA_HandleTypeDef hdma_usart2_tx; // Handle del DMA de transmisión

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
