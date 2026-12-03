/**
 ******************************************************************************
 * @file           : app.c
 * @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
 * @brief          : Examen Taller V. Aplicación organizada como Máquina de
 *                   Estados Finitos (FSM). Etapa 1: reloj, UART, blinky y MCO1.
 ******************************************************************************
 *
 *** Mapeo de Pines:
 ** USART2 - AF7 (Virtual COM del ST-LINK, 115200 8N1):
 * - TX -> PA2      - RX -> PA3
 ** MCO1 - AF0:
 * - PA8 (HSI, LSE o PLL con prescaler 1..5)
 ** LSE:
 * - PC14 / PC15 (cristal X2 de la Nucleo)
 ** BLINKY TIM11 -> PH1 (cambia cada 250 ms)
 *
 * ===================== FUNCIONAMIENTO ===================== *
 *
 * - SYSCLK 100 MHz (HSI + PLL). APB1 50 MHz, APB2 100 MHz, timers a 100 MHz.
 * - TIM11: PSC 10000-1, ARR 2500-1 -> UpdateEvent cada 250 ms.
 * - USART2: RX por DMA1 Stream5 (ping-pong + IDLE), TX por DMA1 Stream6.
 *
 * ===================== FSM ===================== *
 *
 *   Estado actual     Evento              Estado siguiente   Acción [ENTER]
 *   ----------------  ------------------  -----------------  --------------------------
 *   STATE_IDLE        EV_UART_RX          STATE_UART_RX      -
 *   STATE_IDLE        EV_UART_ERROR       STATE_UART_ERROR   -
 *   STATE_IDLE        EV_BLINK_TICK       STATE_BLINK        -
 *   STATE_IDLE        EV_UART_TX          STATE_UART_TX      -
 *   STATE_UART_RX     (incondicional)     STATE_IDLE         uart_link_process_rx()
 *   STATE_UART_ERROR  (incondicional)     STATE_IDLE         uart_link_report_errors()
 *   STATE_BLINK       (incondicional)     STATE_IDLE         heartbeat_toggle()
 *   STATE_UART_TX     (incondicional)     STATE_IDLE         uart_link_flush()
 *   STATE_ERROR       (cualquiera)        STATE_IDLE         recuperación
 *
 *   Prioridad: EV_UART_RX > EV_UART_ERROR > EV_BLINK_TICK > EV_UART_TX
 *
 ******************************************************************************
 */
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "app.h"
#include "heartbeat.h"
#include "mco.h"
#include "uart_link.h"

// Estados de la FSM (el QUÉ)
typedef enum {
    STATE_IDLE, // Reposo: único estado que lee eventos
    STATE_UART_RX, // Procesa un bloque recibido
    STATE_UART_ERROR, // Informa errores de recepción
    STATE_BLINK, // Conmuta el LED de estado
    STATE_UART_TX, // Entrega al DMA el texto pendiente
    STATE_ERROR, // Estado inválido: vuelve a reposo
    NUM_STATES // Centinela para validar el rango
} State_t;

// Eventos de la FSM
typedef enum {
    EV_NONE, // No ha ocurrido nada
    EV_UART_RX, // Llegó un bloque por DMA
    EV_UART_ERROR, // Error o pausa de recepción
    EV_BLINK_TICK, // Pasaron 250 ms
    EV_UART_TX // Hay texto por enviar y el DMA está libre
} Event_t;

static State_t current_state = STATE_IDLE;
static uint8_t state_entry_flag = 1U; // 1 al llegar a un estado: [ENTER] corre una vez
static volatile uint8_t blink_flag = 0U; // La levanta el callback de TIM11

static Event_t get_next_event(void);
static void fsm_goto(State_t next);
static void fsm_dispatch(Event_t event);

void app_init(void)
{
    mco_init();
    uart_link_init();
    uart_link_send_text("\r\nExamen Taller V - 100 MHz. Type help.\r\n> ");
    heartbeat_init(); // Último: el blinky arranca con todo el hardware listo
}

// Una pasada de la FSM; main() la llama indefinidamente
void app_loop(void)
{
    if (current_state >= NUM_STATES) { // Safeguard
        fsm_goto(STATE_ERROR);
    }

    switch (current_state) {

    case STATE_IDLE:
        state_entry_flag = 0U;
        fsm_dispatch(get_next_event());
        break;

    case STATE_UART_RX:
        if (state_entry_flag) {
            uart_link_process_rx();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_UART_ERROR:
        if (state_entry_flag) {
            uart_link_report_errors();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_BLINK:
        if (state_entry_flag) {
            heartbeat_toggle();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_UART_TX:
        if (state_entry_flag) {
            uart_link_flush();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_ERROR: // Comparte la recuperación con default
    default:
        fsm_goto(STATE_IDLE);
        break;
    }
}

// Convierte banderas en UN evento, por orden de prioridad
static Event_t get_next_event(void)
{
    if (uart_link_rx_ready()) { // La bandera se baja al procesar el bloque
        return EV_UART_RX;
    }
    if (uart_link_error_pending()) {
        return EV_UART_ERROR;
    }
    if (blink_flag == 1U) {
        blink_flag = 0U;
        return EV_BLINK_TICK;
    }
    if (uart_link_tx_waiting()) {
        return EV_UART_TX;
    }
    return EV_NONE;
}

static void fsm_goto(State_t next)
{
    current_state = next;
    state_entry_flag = 1U;
}

// Transiciones que salen de STATE_IDLE
static void fsm_dispatch(Event_t event)
{
    switch (event) {
    case EV_UART_RX:
        fsm_goto(STATE_UART_RX);
        break;
    case EV_UART_ERROR:
        fsm_goto(STATE_UART_ERROR);
        break;
    case EV_BLINK_TICK:
        fsm_goto(STATE_BLINK);
        break;
    case EV_UART_TX:
        fsm_goto(STATE_UART_TX);
        break;
    case EV_NONE:
    default:
        break;
    }
}

// Compartido por todos los timers: se verifica la instancia
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM11) {
        blink_flag = 1U; // La FSM lo convierte en EV_BLINK_TICK
    }
}
