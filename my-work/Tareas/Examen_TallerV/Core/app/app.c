/**
 ******************************************************************************
 * @file           : app.c
 * @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
 * @brief          : Examen Taller V. Aplicación organizada como Máquina de
 *                   Estados Finitos (FSM). Etapas 1 a 6: reloj, UART,
 *                   blinky, MCO1, captura ADC, RTC, LED RGB, OLED y joystick.
 ******************************************************************************
 *
 *** Mapeo de Pines:
 ** USART2 - AF7 (Virtual COM del ST-LINK, 115200 8N1):
 * - TX -> PA2      - RX -> PA3
 ** MCO1 - AF0:
 * - PA8 (HSI, LSE o PLL con prescaler 1..5)
 ** LSE:
 * - PC14 / PC15 (cristal X2 de la Nucleo)
 ** ADC1 (joystick, o generador con el joystick retirado):
 * - PA4 -> IN4 (rank 1, eje X)      - PA1 -> IN1 (rank 2, eje Y)
 ** Pulsador del joystick:
 * - SW -> PA0 (EXTI0, pull-up interno, flanco de bajada)
 ** I2C1 - AF4, open-drain (RTC DS1307 en 0x68, OLED SSD1306 en 0x3C o 0x3D):
 * - SCL -> PB8     - SDA -> PB9
 ** LED RGB cátodo común, TIM3 - AF2, 330 ohm por color:
 * - R -> PC6 (CH1)   - G -> PC8 (CH3)   - B -> PC9 (CH4)
 ** BLINKY TIM11 -> PH1 (cambia cada 250 ms)
 *
 * ===================== FUNCIONAMIENTO ===================== *
 *
 * - SYSCLK 100 MHz (HSI + PLL). APB1 50 MHz, APB2 100 MHz, timers a 100 MHz.
 * - TIM11: PSC 10000-1, ARR 2500-1 -> UpdateEvent cada 250 ms.
 * - USART2: RX por DMA1 Stream5 (ping-pong + IDLE), TX por DMA1 Stream6.
 * - TIM2 TRGO (update) dispara ADC1 por hardware; DMA2 Stream0 guarda 1024 datos.
 * - TIM3: PSC 100-1, ARR 1000-1 -> PWM de 1 kHz. Cada update pide una ráfaga a
 *   DMA1 Stream2 (canal 5) que escribe CCR1..CCR4: la respiración no usa CPU.
 * - I2C1 a 100 kHz (máximo del DS1307) en polling con timeout (el examen no
 *   exige IT ni DMA). Los comandos se ejecutan dentro de STATE_UART_RX.
 * - Joystick: TIM2 a 100 Hz dispara ADC1 y el DMA circular guarda la pareja. Una
 *   captura detiene ese flujo, usa DMA normal y al terminar lo reanuda.
 * - OLED: cada 100 ms (SysTick) se lee el RTC y se redibuja el framebuffer; se
 *   envía UNA página cambiada por pasada de la FSM (unos 12 ms).
 * - TIM10: PSC 10000-1, ARR 300-1, one-pulse -> ventana de debounce de 30 ms.
 *
 * ===================== FSM ===================== *
 *
 *   Estado actual        Evento             Estado siguiente       Acción [ENTER]
 *   -------------------  -----------------  ---------------------  -------------------------
 *   STATE_IDLE           EV_CAPTURE_ERROR   STATE_CAPTURE_ERROR    -
 *   STATE_IDLE           EV_CAPTURE_DONE    STATE_CAPTURE_PROCESS  -
 *   STATE_IDLE           EV_UART_RX         STATE_UART_RX          -
 *   STATE_IDLE           EV_UART_ERROR      STATE_UART_ERROR       -
 *   STATE_IDLE           EV_BUTTON_EDGE     STATE_DEBOUNCE_START   -
 *   STATE_IDLE           EV_DEBOUNCE_DONE   STATE_DEBOUNCE_CHECK   -
 *   STATE_IDLE           EV_BLINK_TICK      STATE_BLINK            -
 *   STATE_IDLE           EV_UART_TX         STATE_UART_TX          -
 *   STATE_IDLE           EV_DUMP            STATE_DUMP_CHUNK       -
 *   STATE_IDLE           EV_UI_TICK         STATE_RTC_READ         -
 *   STATE_IDLE           EV_OLED_PAGE       STATE_OLED_PAGE        -
 *   STATE_CAPTURE_ERROR  (incondicional)    STATE_IDLE             adc_acq_abort() y aviso
 *   STATE_CAPTURE_PROCESS(incondicional)    STATE_CAPTURE_ANALYZE  adc_acq_process()
 *   STATE_CAPTURE_ANALYZE(incondicional)    STATE_IDLE             adc_analysis_run() y aviso
 *   STATE_UART_RX        (incondicional)    STATE_IDLE             uart_link_process_rx()
 *   STATE_UART_ERROR     (incondicional)    STATE_IDLE             uart_link_report_errors()
 *   STATE_DEBOUNCE_START (incondicional)    STATE_IDLE             button_start_debounce()
 *   STATE_DEBOUNCE_CHECK pulsación válida   STATE_NEXT_PAGE        button_end_window()
 *   STATE_DEBOUNCE_CHECK en otro caso       STATE_IDLE             button_end_window()
 *   STATE_NEXT_PAGE      (incondicional)    STATE_IDLE             display_ui_next_page()
 *   STATE_BLINK          (incondicional)    STATE_IDLE             heartbeat_toggle()
 *   STATE_UART_TX        (incondicional)    STATE_IDLE             uart_link_flush()
 *   STATE_DUMP_CHUNK     (incondicional)    STATE_IDLE             adc_dump_step()
 *   STATE_RTC_READ       (incondicional)    STATE_DRAW             display_ui_read_rtc()
 *   STATE_DRAW           (incondicional)    STATE_IDLE             display_ui_draw()
 *   STATE_OLED_PAGE      (incondicional)    STATE_IDLE             ssd1306_flush_step()
 *   STATE_ERROR          (cualquiera)       STATE_IDLE             recuperación
 *
 *   La prioridad de los eventos es el orden de las filas de STATE_IDLE.
 *
 ******************************************************************************
 */
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "app.h"
#include "adc_acq.h"
#include "adc_analysis.h"
#include "adc_dump.h"
#include "button.h"
#include "display_ui.h"
#include "heartbeat.h"
#include "i2c_bus.h"
#include "mco.h"
#include "rgb_led.h"
#include "ssd1306.h"
#include "uart_link.h"

// Estados de la FSM (el QUÉ)
typedef enum {
    STATE_IDLE, // Reposo: único estado que lee eventos
    STATE_UART_RX, // Procesa un bloque recibido
    STATE_UART_ERROR, // Informa errores de recepción
    STATE_BLINK, // Conmuta el LED de estado
    STATE_UART_TX, // Entrega al DMA el texto pendiente
    STATE_CAPTURE_PROCESS, // Separa las dos señales capturadas
    STATE_CAPTURE_ANALYZE, // Mide frecuencia y amplitud para la OLED
    STATE_CAPTURE_ERROR, // Detiene una captura fallida
    STATE_DUMP_CHUNK, // Encola un bloque de filas CSV
    STATE_DEBOUNCE_START, // Abre la ventana de debounce del pulsador
    STATE_DEBOUNCE_CHECK, // Decide al terminar la ventana
    STATE_NEXT_PAGE, // Avanza a la siguiente pantalla
    STATE_RTC_READ, // Lee fecha y hora para la OLED
    STATE_DRAW, // Redibuja el framebuffer
    STATE_OLED_PAGE, // Envía una página al display
    STATE_ERROR, // Estado inválido: vuelve a reposo
    NUM_STATES // Centinela para validar el rango
} State_t;

// Eventos de la FSM
typedef enum {
    EV_NONE, // No ha ocurrido nada
    EV_UART_RX, // Llegó un bloque por DMA
    EV_UART_ERROR, // Error o pausa de recepción
    EV_BLINK_TICK, // Pasaron 250 ms
    EV_UART_TX, // Hay texto por enviar y el DMA está libre
    EV_CAPTURE_DONE, // El DMA del ADC terminó
    EV_CAPTURE_ERROR, // Overrun, error de DMA o tiempo agotado
    EV_DUMP, // Quedan filas CSV y hay espacio para ellas
    EV_BUTTON_EDGE, // Flanco de bajada en PA0 (aún puede ser un rebote)
    EV_DEBOUNCE_DONE, // Venció la ventana de TIM10
    EV_UI_TICK, // Toca actualizar la pantalla
    EV_OLED_PAGE // Hay páginas por enviar
} Event_t;

static State_t current_state = STATE_IDLE;
static uint8_t state_entry_flag = 1U; // 1 al llegar a un estado: [ENTER] corre una vez
static volatile uint8_t blink_flag = 0U; // La levanta el callback de TIM11
static volatile uint8_t button_flag = 0U; // La levanta EXTI0
static volatile uint8_t debounce_flag = 0U; // La levanta el callback de TIM10

static Event_t get_next_event(void);
static void fsm_goto(State_t next);
static void fsm_dispatch(Event_t event);

void app_init(void)
{
    mco_init();
    uart_link_init();
    adc_acq_init();
    i2c_bus_init(); // El RTC no se escribe al arrancar: conserva su hora
    rgb_led_init();
    display_ui_init(); // Si la OLED no está, el resto sigue funcionando
    button_init();
    uart_link_send_text("\r\nExamen Taller V. Type help.\r\n> ");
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

    case STATE_CAPTURE_PROCESS:
        if (state_entry_flag) {
            adc_acq_process();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_CAPTURE_ANALYZE);
        break;

    case STATE_CAPTURE_ANALYZE: // Antes de volver a IDLE: la OLED nunca ve resultados viejos
        if (state_entry_flag) {
            adc_analysis_run();
            uart_link_send_text("\r\n[adc] capture ready (type adc read)\r\n> ");
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_CAPTURE_ERROR:
        if (state_entry_flag) {
            adc_acq_abort();
            uart_link_send_text("\r\n[adc] capture failed\r\n> ");
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_DUMP_CHUNK:
        if (state_entry_flag) {
            adc_dump_step();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_DEBOUNCE_START:
        if (state_entry_flag) {
            button_start_debounce();
            button_flag = 0U; // Rebotes que entraron antes de enmascarar EXTI0
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_DEBOUNCE_CHECK: // Transición condicional: depende del pin en este instante
        if (state_entry_flag) {
            state_entry_flag = 0U;
            fsm_goto(button_end_window() ? STATE_NEXT_PAGE : STATE_IDLE);
        }
        break;

    case STATE_NEXT_PAGE:
        if (state_entry_flag) {
            display_ui_next_page();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_RTC_READ:
        if (state_entry_flag) {
            display_ui_read_rtc();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_DRAW);
        break;

    case STATE_DRAW:
        if (state_entry_flag) {
            display_ui_draw();
            state_entry_flag = 0U;
        }
        fsm_goto(STATE_IDLE);
        break;

    case STATE_OLED_PAGE:
        if (state_entry_flag) {
            ssd1306_flush_step();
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
    if (adc_acq_error_pending()) {
        return EV_CAPTURE_ERROR;
    }
    if (adc_acq_done_pending()) {
        return EV_CAPTURE_DONE;
    }
    if (uart_link_rx_ready()) { // La bandera se baja al procesar el bloque
        return EV_UART_RX;
    }
    if (uart_link_error_pending()) {
        return EV_UART_ERROR;
    }
    if (button_flag == 1U) {
        button_flag = 0U;
        return EV_BUTTON_EDGE;
    }
    if (debounce_flag == 1U) {
        debounce_flag = 0U;
        return EV_DEBOUNCE_DONE;
    }
    if (blink_flag == 1U) {
        blink_flag = 0U;
        return EV_BLINK_TICK;
    }
    if (uart_link_tx_waiting()) {
        return EV_UART_TX;
    }
    if (adc_dump_ready()) {
        return EV_DUMP;
    }
    if (display_ui_due()) {
        return EV_UI_TICK;
    }
    if (ssd1306_flush_pending()) { // De último: es la tarea más lenta
        return EV_OLED_PAGE;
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
    case EV_CAPTURE_DONE:
        fsm_goto(STATE_CAPTURE_PROCESS);
        break;
    case EV_CAPTURE_ERROR:
        fsm_goto(STATE_CAPTURE_ERROR);
        break;
    case EV_DUMP:
        fsm_goto(STATE_DUMP_CHUNK);
        break;
    case EV_BUTTON_EDGE:
        fsm_goto(STATE_DEBOUNCE_START);
        break;
    case EV_DEBOUNCE_DONE:
        fsm_goto(STATE_DEBOUNCE_CHECK);
        break;
    case EV_UI_TICK:
        fsm_goto(STATE_RTC_READ);
        break;
    case EV_OLED_PAGE:
        fsm_goto(STATE_OLED_PAGE);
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
    } else if (htim->Instance == TIM10) {
        debounce_flag = 1U;
    }
}

// Flanco de bajada del pulsador: solo deja la bandera
void HAL_GPIO_EXTI_Callback(uint16_t gpio_pin)
{
    if (gpio_pin == BUTTON_PIN) {
        button_flag = 1U;
    }
}
