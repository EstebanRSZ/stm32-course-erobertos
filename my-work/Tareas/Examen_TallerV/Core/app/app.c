// ******************************************************************************
// @file           : app.c
// @author         : Esteban Roberto Saiz, erobertos@unal.edu.co
// @brief          : Examen Taller V. Aplicación organizada como Máquina de
//                   Estados Finitos (FSM). Etapas 1 a 6: reloj, UART,
//                   blinky, MCO1, captura ADC, RTC, LED RGB, OLED y joystick.
// ******************************************************************************
//
//* Mapeo de Pines:
// USART2 - AF7 (Virtual COM del ST-LINK, 115200 8N1):
// - TX -> PA2      - RX -> PA3
// MCO1 - AF0:
// - PA8 (HSI, LSE o PLL con prescaler 1..5)
// LSE:
// - PC14 / PC15 (cristal X2 de la Nucleo)
// ADC1 (joystick, o generador con el joystick retirado):
// - PA4 -> IN4 (rank 1, eje X)      - PA1 -> IN1 (rank 2, eje Y)
// Pulsador del joystick:
// - SW -> PA0 (EXTI0, pull-up interno, flanco de bajada)
// I2C1 - AF4, open-drain (RTC DS1307 en 0x68, OLED SSD1306 en 0x3C o 0x3D):
// - SCL -> PB8     - SDA -> PB9
// LED RGB cátodo común, TIM3 - AF2, 330 ohm por color:
// - R -> PC6 (CH1)   - G -> PC8 (CH3)   - B -> PC9 (CH4)
// BLINKY TIM11 -> PH1 (cambia cada 250 ms)
//
// ===================== FUNCIONAMIENTO ===================== *
//
// - SYSCLK 100 MHz (HSI + PLL). APB1 50 MHz, APB2 100 MHz, timers a 100 MHz.
// - TIM11: PSC 10000-1, ARR 2500-1 -> UpdateEvent cada 250 ms.
// - USART2: RX por DMA1 Stream5 (ping-pong + IDLE), TX por DMA1 Stream6.
// - TIM2 TRGO (update) dispara ADC1 por hardware; DMA2 Stream0 guarda 1024 datos.
// - TIM3: PSC 100-1, ARR 1000-1 -> PWM de 1 kHz. Cada update pide una ráfaga a
//   DMA1 Stream2 (canal 5) que escribe CCR1..CCR4: la respiración no usa CPU.
// - I2C1 a 100 kHz (máximo del DS1307) en polling con timeout (el examen no
//   exige IT ni DMA). Los comandos se ejecutan dentro de STATE_UART_RX.
// - Joystick: TIM2 a 100 Hz dispara ADC1 y el DMA circular guarda la pareja. Una
//   captura detiene ese flujo, usa DMA normal y al terminar lo reanuda.
// - OLED: cada 100 ms (SysTick) se lee el RTC y se redibuja el framebuffer; se
//   envía UNA página cambiada por pasada de la FSM (unos 12 ms).
// - TIM10: PSC 10000-1, ARR 300-1, one-pulse -> ventana de debounce de 30 ms.
//
// ===================== FSM ===================== *
//
//   Estado actual        Evento             Estado siguiente       Acción [ENTER]
//   -------------------  -----------------  ---------------------  -------------------------
//   STATE_IDLE           EV_CAPTURE_ERROR   STATE_CAPTURE_ERROR    -
//   STATE_IDLE           EV_CAPTURE_DONE    STATE_CAPTURE_PROCESS  -
//   STATE_IDLE           EV_UART_RX         STATE_UART_RX          -
//   STATE_IDLE           EV_UART_ERROR      STATE_UART_ERROR       -
//   STATE_IDLE           EV_BUTTON_EDGE     STATE_DEBOUNCE_START   -
//   STATE_IDLE           EV_DEBOUNCE_DONE   STATE_DEBOUNCE_CHECK   -
//   STATE_IDLE           EV_BLINK_TICK      STATE_BLINK            -
//   STATE_IDLE           EV_UART_TX         STATE_UART_TX          -
//   STATE_IDLE           EV_DUMP            STATE_DUMP_CHUNK       -
//   STATE_IDLE           EV_UI_TICK         STATE_RTC_READ         -
//   STATE_IDLE           EV_OLED_PAGE       STATE_OLED_PAGE        -
//   STATE_CAPTURE_ERROR  (incondicional)    STATE_IDLE             adc_acq_abort() y aviso
//   STATE_CAPTURE_PROCESS(incondicional)    STATE_CAPTURE_ANALYZE  adc_acq_process()
//   STATE_CAPTURE_ANALYZE(incondicional)    STATE_IDLE             adc_analysis_run() y aviso
//   STATE_UART_RX        (incondicional)    STATE_IDLE             uart_link_process_rx()
//   STATE_UART_ERROR     (incondicional)    STATE_IDLE             uart_link_report_errors()
//   STATE_DEBOUNCE_START (incondicional)    STATE_IDLE             button_start_debounce()
//   STATE_DEBOUNCE_CHECK pulsación válida   STATE_NEXT_PAGE        button_end_window()
//   STATE_DEBOUNCE_CHECK en otro caso       STATE_IDLE             button_end_window()
//   STATE_NEXT_PAGE      (incondicional)    STATE_IDLE             display_ui_next_page()
//   STATE_BLINK          (incondicional)    STATE_IDLE             heartbeat_toggle()
//   STATE_UART_TX        (incondicional)    STATE_IDLE             uart_link_flush()
//   STATE_DUMP_CHUNK     (incondicional)    STATE_IDLE             adc_dump_step()
//   STATE_RTC_READ       (incondicional)    STATE_DRAW             display_ui_read_rtc()
//   STATE_DRAW           (incondicional)    STATE_IDLE             display_ui_draw()
//   STATE_OLED_PAGE      (incondicional)    STATE_IDLE             ssd1306_flush_step()
//   STATE_ERROR          (cualquiera)       STATE_IDLE             recuperación
//
//   La prioridad de los eventos es el orden de las filas de STATE_IDLE.
//
// ******************************************************************************
#include <stdint.h> // Tipos enteros de tamaño fijo
#include "stm32f4xx_hal.h" // Librería HAL
#include "app.h" // app_init() y app_loop()
#include "adc_acq.h" // Captura con el ADC
#include "adc_analysis.h" // Medición de frecuencia y amplitud
#include "adc_dump.h" // Envío del CSV
#include "button.h" // Pulsador y debounce
#include "display_ui.h" // Pantallas de la OLED
#include "heartbeat.h" // LED de estado
#include "i2c_bus.h" // Bus I2C
#include "mco.h" // Salida de reloj MCO1
#include "rgb_led.h" // LED RGB
#include "ssd1306.h" // Envío de páginas a la OLED
#include "uart_link.h" // UART con DMA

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
} State_t; // Nombre del tipo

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
} Event_t; // Nombre del tipo

static State_t current_state = STATE_IDLE; // Estado actual de la máquina
static uint8_t state_entry_flag = 1U; // 1 al llegar a un estado: [ENTER] corre una vez
static volatile uint8_t blink_flag = 0U; // La levanta el callback de TIM11
static volatile uint8_t button_flag = 0U; // La levanta EXTI0
static volatile uint8_t debounce_flag = 0U; // La levanta el callback de TIM10

static Event_t get_next_event(void); // Convierte banderas en un evento
static void fsm_goto(State_t next); // Cambia de estado
static void fsm_dispatch(Event_t event); // Decide la transición desde IDLE

void app_init(void) // Inicializa todos los periféricos, una sola vez
{
    mco_init(); // Salida de reloj en PA8
    uart_link_init(); // USART2 con sus DMA
    adc_acq_init(); // ADC1, DMA2 y TIM2
    i2c_bus_init(); // El RTC no se escribe al arrancar: conserva su hora
    rgb_led_init(); // LED RGB con PWM
    display_ui_init(); // Si la OLED no está, el resto sigue funcionando
    button_init(); // Pulsador PA0 y TIM10
    uart_link_send_text("\r\nExamen Taller V. Escriba help.\r\n> "); // Mensaje de bienvenida (queda en cola)
    heartbeat_init(); // Último: el blinky arranca con todo el hardware listo
}

// Una pasada de la FSM; main() la llama indefinidamente
void app_loop(void)
{
    if (current_state >= NUM_STATES) { // Safeguard
        fsm_goto(STATE_ERROR); // Estado fuera de rango: se recupera
    }

    switch (current_state) { // Ejecuta la acción del estado actual

    case STATE_IDLE: // Reposo
        state_entry_flag = 0U; // IDLE no tiene acción de entrada
        fsm_dispatch(get_next_event()); // Lee un evento y cambia de estado según él
        break; // Sale del switch

    case STATE_UART_RX: // Llegaron datos por la UART
        if (state_entry_flag) { // Solo la primera vez en el estado
            uart_link_process_rx(); // Arma líneas y ejecuta comandos
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_UART_ERROR: // Error de recepción
        if (state_entry_flag) { // Solo al entrar
            uart_link_report_errors(); // Avisa por la terminal
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_BLINK: // Pasaron 250 ms
        if (state_entry_flag) { // Solo al entrar
            heartbeat_toggle(); // Conmuta el LED PH1
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_UART_TX: // Hay texto por transmitir
        if (state_entry_flag) { // Solo al entrar
            uart_link_flush(); // Arranca el envío por DMA
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_CAPTURE_PROCESS: // El DMA terminó la captura
        if (state_entry_flag) { // Solo al entrar
            adc_acq_process(); // Separa PA4 y PA1 en sus arreglos
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_CAPTURE_ANALYZE); // Sigue con el análisis
        break; // Sale del switch

    case STATE_CAPTURE_ANALYZE: // Antes de volver a IDLE: la OLED nunca ve resultados viejos
        if (state_entry_flag) { // Solo al entrar
            adc_analysis_run(); // Calcula frecuencia y amplitud
            uart_link_send_text("\r\n[adc] capture ready (type adc read)\r\n> "); // Avisa que los datos están listos
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_CAPTURE_ERROR: // La captura falló
        if (state_entry_flag) { // Solo al entrar
            adc_acq_abort(); // Detiene el hardware y marca el error
            uart_link_send_text("\r\n[adc] capture failed\r\n> "); // Avisa por la terminal
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_DUMP_CHUNK: // Toca enviar otro bloque del CSV
        if (state_entry_flag) { // Solo al entrar
            adc_dump_step(); // Encola hasta 16 filas
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_DEBOUNCE_START: // Primer flanco del pulsador
        if (state_entry_flag) { // Solo al entrar
            button_start_debounce(); // Enmascara EXTI0 y arranca TIM10
            button_flag = 0U; // Rebotes que entraron antes de enmascarar EXTI0
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_DEBOUNCE_CHECK: // Transición condicional: depende del pin en este instante
        if (state_entry_flag) { // Solo al entrar
            state_entry_flag = 0U; // Acción ya hecha
            fsm_goto(button_end_window() ? STATE_NEXT_PAGE : STATE_IDLE); // Pulsación válida -> cambiar pantalla; si no -> reposo
        }
        break; // Sale del switch

    case STATE_NEXT_PAGE: // Pulsación confirmada
        if (state_entry_flag) { // Solo al entrar
            display_ui_next_page(); // Pasa a la siguiente pantalla de la OLED
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_RTC_READ: // Toca refrescar la pantalla
        if (state_entry_flag) { // Solo al entrar
            display_ui_read_rtc(); // Lee el DS1307 por I2C
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_DRAW); // Sigue con el dibujo
        break; // Sale del switch

    case STATE_DRAW: // Redibujar
        if (state_entry_flag) { // Solo al entrar
            display_ui_draw(); // Dibuja en la memoria del STM32
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_OLED_PAGE: // Hay una página pendiente
        if (state_entry_flag) { // Solo al entrar
            ssd1306_flush_step(); // Envía una página por I2C
            state_entry_flag = 0U; // Acción ya hecha
        }
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch

    case STATE_ERROR: // Comparte la recuperación con default
    default: // Cualquier valor no previsto
        fsm_goto(STATE_IDLE); // Regresa a reposo
        break; // Sale del switch
    }
}

// Convierte banderas en UN evento, por orden de prioridad
static Event_t get_next_event(void)
{
    if (adc_acq_error_pending()) { // ¿Falló la captura? (mayor prioridad)
        return EV_CAPTURE_ERROR; // Entrega ese evento
    }
    if (adc_acq_done_pending()) { // ¿Terminó la captura?
        return EV_CAPTURE_DONE; // Entrega ese evento
    }
    if (uart_link_rx_ready()) { // La bandera se baja al procesar el bloque
        return EV_UART_RX; // Entrega ese evento
    }
    if (uart_link_error_pending()) { // ¿Hay errores de UART por avisar?
        return EV_UART_ERROR; // Entrega ese evento
    }
    if (button_flag == 1U) { // ¿Hubo flanco en el pulsador?
        button_flag = 0U; // Consume la bandera
        return EV_BUTTON_EDGE; // Entrega ese evento
    }
    if (debounce_flag == 1U) { // ¿Terminó la ventana de debounce?
        debounce_flag = 0U; // Consume la bandera
        return EV_DEBOUNCE_DONE; // Entrega ese evento
    }
    if (blink_flag == 1U) { // ¿Pasaron 250 ms?
        blink_flag = 0U; // Consume la bandera
        return EV_BLINK_TICK; // Entrega ese evento
    }
    if (uart_link_tx_waiting()) { // ¿Hay texto y el DMA está libre?
        return EV_UART_TX; // Entrega ese evento
    }
    if (adc_dump_ready()) { // ¿Quedan filas CSV y hay espacio?
        return EV_DUMP; // Entrega ese evento
    }
    if (display_ui_due()) { // ¿Toca refrescar la pantalla?
        return EV_UI_TICK; // Entrega ese evento
    }
    if (ssd1306_flush_pending()) { // De último: es la tarea más lenta
        return EV_OLED_PAGE; // Entrega ese evento
    }
    return EV_NONE; // No hay nada pendiente
}

static void fsm_goto(State_t next) // Cambia de estado y habilita su acción de entrada
{
    current_state = next; // Nuevo estado
    state_entry_flag = 1U; // Permite que la acción corra una vez
}

// Transiciones que salen de STATE_IDLE
static void fsm_dispatch(Event_t event)
{
    switch (event) { // Según el evento recibido
    case EV_UART_RX: // Datos recibidos
        fsm_goto(STATE_UART_RX); // Va a procesarlos
        break; // Sale del switch
    case EV_UART_ERROR: // Error de UART
        fsm_goto(STATE_UART_ERROR); // Va a reportarlo
        break; // Sale del switch
    case EV_BLINK_TICK: // Tick del blinky
        fsm_goto(STATE_BLINK); // Va a conmutar el LED
        break; // Sale del switch
    case EV_UART_TX: // Texto pendiente
        fsm_goto(STATE_UART_TX); // Va a transmitirlo
        break; // Sale del switch
    case EV_CAPTURE_DONE: // Captura completa
        fsm_goto(STATE_CAPTURE_PROCESS); // Va a procesarla
        break; // Sale del switch
    case EV_CAPTURE_ERROR: // Captura fallida
        fsm_goto(STATE_CAPTURE_ERROR); // Va a cancelarla
        break; // Sale del switch
    case EV_DUMP: // CSV pendiente
        fsm_goto(STATE_DUMP_CHUNK); // Va a encolar un bloque
        break; // Sale del switch
    case EV_BUTTON_EDGE: // Flanco del pulsador
        fsm_goto(STATE_DEBOUNCE_START); // Va a iniciar el debounce
        break; // Sale del switch
    case EV_DEBOUNCE_DONE: // Ventana vencida
        fsm_goto(STATE_DEBOUNCE_CHECK); // Va a verificar el pin
        break; // Sale del switch
    case EV_UI_TICK: // Tick de pantalla
        fsm_goto(STATE_RTC_READ); // Va a leer el RTC
        break; // Sale del switch
    case EV_OLED_PAGE: // Páginas pendientes
        fsm_goto(STATE_OLED_PAGE); // Va a enviar una
        break; // Sale del switch
    case EV_NONE: // Sin evento
    default: // O evento desconocido
        break; // Se queda en IDLE
    }
}

// Compartido por todos los timers: se verifica la instancia
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM11) { // ¿Fue TIM11 (blinky)?
        blink_flag = 1U; // La FSM lo convierte en EV_BLINK_TICK
    } else if (htim->Instance == TIM10) { // ¿Fue TIM10 (debounce)?
        debounce_flag = 1U; // Avisa que terminó la ventana de 30 ms
    }
}

// Flanco de bajada del pulsador: solo deja la bandera
void HAL_GPIO_EXTI_Callback(uint16_t gpio_pin)
{
    if (gpio_pin == BUTTON_PIN) { // ¿Fue PA0?
        button_flag = 1U; // Avisa a la FSM
    }
}
