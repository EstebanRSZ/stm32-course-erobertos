// Core/common/uart_link.c — recepción ping-pong y transmisión por DMA (base: Etapa 4 de la Tarea_3)

/* -
 * Mueve los bytes entre la terminal y USART2 con DMA. Alterna dos bloques de recepción,
 * reúne los bytes en líneas completas y las entrega al parser. En transmisión, encola
 * las respuestas y las copia a un buffer que el DMA puede leer mientras se prepara más
 * texto.
 */

#include <stdio.h> // snprintf()
#include <string.h> // strlen() y memcpy()
#include "uart_link.h" // Handles, tipos y prototipos de este módulo
#include "system.h" // Error_Handler()
#include "cmd_parser.h" // cmd_parse() y el tipo cmd_t
#include "commands.h" // commands_execute()

#define RX_BLOCK_SIZE 128U // Tamaño de cada bloque. Hay dos: cubren los ~138 bytes que pueden llegar en los 12 ms de una página OLED
#define TX_BUF_SIZE   2048U // Cabe la respuesta más larga (help) más el eco
#define REPLY_SIZE    1536U // Respuesta máxima de un comando
#define DROP_MSG_ROOM   64U // Espacio necesario para avisar de un descarte
#define LINE_MAX_LEN 63U // Línea de comando más larga, sin el '\0'

// Un bloque de recepción
typedef struct {
    uint8_t data[RX_BLOCK_SIZE]; // El DMA escribe aquí los bytes recibidos
    volatile uint16_t size; // Bytes recibidos; válido cuando ready es true
    volatile bool ready; // true: el bloque le pertenece a la aplicación
} rx_block_t;

UART_HandleTypeDef huart2; // Handle global de USART2
DMA_HandleTypeDef hdma_usart2_rx; // Global: la HAL conserva un puntero a él
static volatile uint32_t rx_error_count = 0U; // Cantidad de errores de la UART
static volatile uint32_t rx_last_error = 0U; // Código del último error
static rx_block_t rx_block[2]; // Los dos bloques: A (0) y B (1)
static volatile uint8_t rx_dma_index = 0U; // El bloque que el DMA está llenando ahora
static volatile bool rx_paused = false; // Ambos bloques ocupados: no hay recepción
static volatile uint32_t rx_pause_count = 0U; // Veces que se pausó la recepción

DMA_HandleTypeDef hdma_usart2_tx; // Handle del DMA de transmisión
static uint8_t tx_fill[TX_BUF_SIZE]; // la aplicación agrega texto aquí
static uint16_t tx_fill_len = 0U; // Bytes que esperan en tx_fill
static uint32_t tx_drop_count = 0U; // Fragmentos descartados por falta de espacio
static uint8_t tx_dma_buf[TX_BUF_SIZE]; // El DMA lee de aquí mientras envía
static volatile bool tx_busy = false; // true mientras se está enviando

static char line[LINE_MAX_LEN + 1U]; // Línea que se está escribiendo (+1 para el '\0')
static uint16_t line_len = 0U; // Caracteres guardados en la línea
static bool line_too_long = false; // true si la línea superó el máximo

static uint8_t rx_read_index = 0U; // Siguiente bloque a leer
static uint32_t reported_errors = 0U; // Errores que ya se reportaron
static uint32_t reported_pauses = 0U; // Pausas que ya se reportaron
static uint32_t reported_drops = 0U; // Descartes que ya se reportaron

static void line_add_byte(uint8_t new_byte); // Agrega un byte a la línea
static bool line_execute(void); // Ejecuta la línea terminada; true si va el prompt

static void uart2_send_bytes(const uint8_t *data, uint16_t length); // Pone bytes en espera de envío

static void uart2_init(void); // Configura USART2
static void uart2_start_rx(void); // Inicia la recepción por DMA

// Configura USART2 y sus DMA, e inicia la primera recepción
void uart_link_init(void)
{
    uart2_init(); // Configura el periférico (y por dentro pines, DMA y NVIC)
    uart2_start_rx(); // Deja el DMA esperando datos
}

bool uart_link_rx_ready(void) // Consulta de la FSM: ¿hay datos por procesar?
{
    return rx_block[rx_read_index].ready; // true si el bloque que toca leer ya está lleno
}

bool uart_link_error_pending(void) // Consulta de la FSM: ¿hay algo que avisar?
{
    if ((rx_error_count != reported_errors) || (rx_pause_count != reported_pauses)) { // ¿Hubo errores o pausas que aún no se reportaron?
        return true; // Sí hay algo por reportar
    }
    return (tx_drop_count != reported_drops) && (uart_link_tx_free() >= DROP_MSG_ROOM); // Un descarte se avisa solo cuando ya hay espacio para el mensaje
}

bool uart_link_tx_waiting(void) // Consulta de la FSM: ¿se puede enviar?
{
    return (!tx_busy) && (tx_fill_len > 0U); // true si el DMA está libre y hay bytes esperando
}

// Usa el bloque que el DMA ya terminó, lo devuelve y reinicia la recepción si estaba en pausa
void uart_link_process_rx(void)
{
    bool restart_rx; // Indica si hay que reanudar la recepción

    if (!rx_block[rx_read_index].ready) { // Seguridad: si no hay bloque listo...
        return; // ...no se hace nada
    }
    for (uint16_t i = 0U; i < rx_block[rx_read_index].size; i++) { // Recorre los bytes recibidos
        line_add_byte(rx_block[rx_read_index].data[i]); // Cada byte se agrega a la línea de comando
    }

    __disable_irq(); // Sección crítica (se apagan interrupciones): devolver el bloque sin que un callback intervenga
    rx_block[rx_read_index].ready = false; // El bloque queda libre para el DMA
    restart_rx = rx_paused; // Recuerda si la recepción estaba detenida
    rx_paused = false; // Quita la marca de pausa
    __enable_irq(); // Vuelve a habilitar las interrupciones

    if (restart_rx) { // Si estaba detenida...
        rx_dma_index = rx_read_index; // La recepción estaba esperando este bloque
        uart2_start_rx(); // ...se arranca de nuevo el DMA
    }
    rx_read_index = (uint8_t)(1U - rx_read_index); // Alterna 0 <-> 1: los bloques se usan por turnos
}

// Reporta lo que detectaron las interrupciones
void uart_link_report_errors(void)
{
    char msg[64]; // Texto del aviso

    if (rx_error_count != reported_errors) { // ¿Hay errores nuevos de UART?
        reported_errors = rx_error_count; // Los marca como ya reportados
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n", // Arma el mensaje con el código de error en hexadecimal
                       (unsigned long)rx_last_error); // Código del último error
        uart_link_send_text(msg); // Pone el mensaje en la cola de envío
    }
    if (rx_pause_count != reported_pauses) { // ¿Hubo pausas nuevas de recepción?
        reported_pauses = rx_pause_count; // Las marca como reportadas
        uart_link_send_text("\r\n[reception paused: both blocks busy, data lost]\r\n"); // Avisa que se perdieron datos
    }
    if ((tx_drop_count != reported_drops) && (uart_link_tx_free() >= DROP_MSG_ROOM)) { // ¿Hubo texto descartado y ya cabe el aviso?
        reported_drops = tx_drop_count; // Lo marca como reportado
        uart_link_send_text("\r\n[tx buffer full: some text was discarded]\r\n"); // Avisa que se descartó texto
    }
}

// ---- Callbacks de la HAL ------------------------------------------------

// Llamado por la HAL, dentro de una interrupción, cuando el último byte ha salido de USART2.
// Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// Libera la transmisión para que uart_link_flush() pueda enviar el siguiente texto.
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) { // El callback es compartido: verificamos la UART
        tx_busy = false; // La transmisión terminó
    }
}

// Llamado por HAL_UART_Init(), justo antes de escribir los registros de USART.
// Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// Prepara todo lo relacionado con USART2: relojes, pines, streams del DMA y NVIC.
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    if (huart->Instance != USART2) { // Solo configuramos USART2
        return; // Si es otra UART, sale
    }

    // 1. Relojes: USART2, sus pines (GPIOA) y su controlador DMA (DMA1)
    __HAL_RCC_USART2_CLK_ENABLE(); // Reloj de USART2
    __HAL_RCC_GPIOA_CLK_ENABLE(); // Reloj de GPIOA
    __HAL_RCC_DMA1_CLK_ENABLE(); // Reloj de DMA1

    // 2. Pines: PA2 = TX, PA3 = RX, ambos conectados a USART2 mediante AF7
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3; // PA2 y PA3
    gpio.Mode      = GPIO_MODE_AF_PP; // Función alternativa push-pull
    gpio.Pull      = GPIO_PULLUP; // Una línea UART en reposo está en alto
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH; // Alta velocidad de conmutación
    gpio.Alternate = GPIO_AF7_USART2; // AF7 = USART2
    HAL_GPIO_Init(GPIOA, &gpio); // Aplica la configuración de los pines

    // 3. DMA de RX: stream 5, canal 4, es la línea de solicitud de USART2_RX
    hdma_usart2_rx.Instance                 = DMA1_Stream5; // Stream 5 de DMA1
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4; // Canal 4: solicitud de USART2_RX
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY; // De la UART a la memoria
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE; // Siempre el mismo registro de datos
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE; // Avanza a la siguiente posición del buffer
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE; // Lee 1 byte del periférico
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // Escribe 1 byte en memoria
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL; // Se detiene cuando se llena
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH; // Prioridad alta: no perder bytes
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // Modo directo, sin FIFO

    // 3b. DMA de TX: stream 6, canal 4, es la línea de solicitud de USART2_TX
    hdma_usart2_tx.Instance                 = DMA1_Stream6; // Stream 6 de DMA1
    hdma_usart2_tx.Init.Channel             = DMA_CHANNEL_4; // Canal 4: solicitud de USART2_TX
    hdma_usart2_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH; // De la memoria a la UART
    hdma_usart2_tx.Init.PeriphInc           = DMA_PINC_DISABLE; // Siempre el mismo registro de datos
    hdma_usart2_tx.Init.MemInc              = DMA_MINC_ENABLE; // Avanza a la siguiente posición del buffer
    hdma_usart2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE; // Escribe 1 byte en el periférico
    hdma_usart2_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // Lee 1 byte de memoria
    hdma_usart2_tx.Init.Mode                = DMA_NORMAL; // Se detiene al enviar todo
    hdma_usart2_tx.Init.Priority            = DMA_PRIORITY_LOW; // TX puede esperar, RX no
    hdma_usart2_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // Modo directo, sin FIFO

    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) { // Inicializa el DMA de RX
        Error_Handler(); // Si falla, se queda aquí
    }
    if (HAL_DMA_Init(&hdma_usart2_tx) != HAL_OK) { // Inicializa el DMA de TX
        Error_Handler(); // Si falla, se queda aquí
    }
    __HAL_LINKDMA(huart, hdmatx, hdma_usart2_tx); // El handle de UART ahora conoce su DMA de TX
    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx); // El handle de UART ahora conoce su DMA de RX

    // 4. NVIC: los dos streams del DMA y USART2 (IDLE, errores, fin de TX)
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0); // Prioridad del DMA de RX
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn); // Habilita su interrupción
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 1); // Prioridad de USART2
    HAL_NVIC_EnableIRQ(USART2_IRQn); // Habilita su interrupción
    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 2, 0); // Prioridad del DMA de TX
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn); // Habilita su interrupción
}

// Llamado por la HAL, dentro de una interrupción, cuando llega un bloque (IDLE o TC).
// Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// Entrega el bloque lleno a la aplicación y recibe en el otro, si está libre.
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if ((huart->Instance == USART2) && // Solo USART2...
        (HAL_UARTEx_GetRxEventType(huart) != HAL_UART_RXEVENT_HT)) { // ...y se ignora el evento HT
        uint8_t filled_index = rx_dma_index; // Bloque que se acaba de llenar
        uint8_t other_index = (uint8_t)(1U - filled_index); // El otro bloque

        rx_block[filled_index].size = Size; // Guarda cuántos bytes llegaron
        rx_block[filled_index].ready = true; // Desde ahora le pertenece a la aplicación
        if (!rx_block[other_index].ready) { // ¿El otro bloque está libre?
            rx_dma_index = other_index; // El otro bloque está libre: usarlo
            uart2_start_rx(); // Recibe en el nuevo bloque
        } else { // El otro bloque aún no se ha procesado
            rx_paused = true; // Ambos ocupados: la aplicación reinicia después
            rx_pause_count++; // Cuenta la pausa
        }
    }
}

// Llamado por la HAL, dentro de una interrupción, cuando USART2 o su DMA reportan un error.
// Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// En modo DMA, los errores de recepción la detienen, por lo que se registran y se reinicia.
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) { // Verificamos que sea USART2
        rx_last_error = HAL_UART_GetError(huart); // Código del error
        rx_error_count++; // Cuenta el error
        if (huart->gState == HAL_UART_STATE_READY) { // El transmisor quedó libre
            tx_busy = false; // Un error de transmisión también termina aquí
        }

        if (!rx_paused) { // Hay un bloque disponible
            uart2_start_rx(); // Reinicia la recepción
        }
    }
}

// ---- Funciones privadas ------------------------------------------------

// Configura el handle de USART2 y llama a HAL_UART_Init().
// Los relojes, pines, DMA y NVIC los configura HAL_UART_MspInit(),
// función que HAL_UART_Init() llama internamente.
static void uart2_init(void)
{
    huart2.Instance          = USART2; // Selecciona USART2
    huart2.Init.BaudRate      = 115200U; // Velocidad: 115200 bits por segundo
    huart2.Init.WordLength    = UART_WORDLENGTH_8B; // 8 bits de datos
    huart2.Init.StopBits      = UART_STOPBITS_1; // 1 bit de parada
    huart2.Init.Parity        = UART_PARITY_NONE; // Sin paridad
    huart2.Init.Mode          = UART_MODE_TX_RX; // Habilita TX y RX
    huart2.Init.HwFlowCtl     = UART_HWCONTROL_NONE; // Sin control de flujo por hardware
    huart2.Init.OverSampling = UART_OVERSAMPLING_16; // 16 muestras por bit

    if (HAL_UART_Init(&huart2) != HAL_OK) { // Aplica la configuración (llama a MspInit)
        Error_Handler(); // Si falla, se queda aquí
    }
}

// Inicia una recepción por DMA en el bloque rx_dma_index, que termina con una línea
// IDLE o cuando el bloque se llena. La HAL también activa HT; lo desactivamos.
static void uart2_start_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_block[rx_dma_index].data, // Recibe hasta IDLE o bloque lleno
                                     RX_BLOCK_SIZE) == HAL_OK) { // Si el DMA arrancó bien...
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT); // Sin interrupción a mitad del bloque
    }
}

// Agrega bytes al texto que espera ser enviado y retorna de inmediato.
// Si no caben, se descarta el fragmento completo y se cuenta para avisar después.
static void uart2_send_bytes(const uint8_t *data, uint16_t length)
{
    if (length > (TX_BUF_SIZE - tx_fill_len)) { // No hay espacio suficiente
        tx_drop_count++; // Queda registrado
        return; // Descarta el fragmento
    }
    memcpy(&tx_fill[tx_fill_len], data, length); // Copia al final de lo que ya espera
    tx_fill_len = (uint16_t)(tx_fill_len + length); // Actualiza la cantidad en espera
}

// Agrega una cadena de C al texto que espera ser enviado (ver uart2_send_bytes())
void uart_link_send_text(const char *text)
{
    uart2_send_bytes((const uint8_t *)text, (uint16_t)strlen(text)); // Calcula la longitud del texto y lo pone en la cola
}

// Solo el lazo principal modifica tx_fill_len: no necesita sección crítica
uint16_t uart_link_tx_free(void)
{
    return (uint16_t)(TX_BUF_SIZE - tx_fill_len); // Espacio libre = tamaño total - bytes ocupados
}

// Si la transmisión está libre y hay texto esperando,
// lo copia a tx_dma_buf y arranca el DMA, así la aplicación puede seguir agregando texto.
void uart_link_flush(void)
{
    if ((!tx_busy) && (tx_fill_len > 0U)) { // DMA libre y hay texto en espera
        memcpy(tx_dma_buf, tx_fill, tx_fill_len); // Copia el texto al buffer del DMA
        tx_busy = true; // Se activa primero: el callback puede llegar muy rápido
        if (HAL_UART_Transmit_DMA(&huart2, tx_dma_buf, tx_fill_len) == HAL_OK) { // Arranca el envío sin bloquear
            tx_fill_len = 0U; // El texto ya está en camino: vaciar tx_fill
        } else { // El DMA no pudo arrancar
            tx_busy = false; // No arrancó: se reintenta la próxima vez
        }
    }
}

// Agrega un byte recibido a la línea que se está escribiendo y hace eco de él.
// Enter (\r, \n o \r\n) finaliza la línea y ejecuta line_execute().
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U; // Byte anterior, para detectar "\r\n"

    if ((new_byte == '\n') && (previous_byte == '\r')) { // Es el '\n' de un "\r\n"
        previous_byte = new_byte; // Guarda el byte para la próxima llamada
        return; // Segunda parte de "\r\n": ya fue procesada
    }
    previous_byte = new_byte; // Guarda el byte para la próxima llamada

    if ((new_byte == '\r') || (new_byte == '\n')) { // Fin de línea
        uart_link_send_text("\r\n"); // Salto de línea en la terminal
        if (line_execute()) { // false si queda una salida larga en curso
            uart_link_send_text("> "); // Prompt para el siguiente comando
        }
    } else if (line_len < LINE_MAX_LEN) { // Carácter normal, si hay espacio
        line[line_len] = (char)new_byte; // Guarda el carácter
        line_len++; // Avanza a la siguiente posición
        uart2_send_bytes(&new_byte, 1U); // Eco: se agrega al texto por enviar
    } else { // La línea ya está llena
        line_too_long = true; // Continuar leyendo, pero rechazar la línea
    }
}

// Convierte la línea terminada en una cadena de C, la interpreta, ejecuta el comando y la vacía para la siguiente
static bool line_execute(void)
{
    cmd_t cmd; // Comando interpretado
    bool show_prompt = true; // false cuando queda un envío largo (el prompt sale después)
    static char reply[REPLY_SIZE]; // static: demasiado grande para la pila

    if (line_too_long) { // La línea superó el máximo
        uart_link_send_text("error: line too long\r\n"); // Se rechaza con un mensaje de error
    } else { // La línea sí cupo en el buffer
        line[line_len] = '\0'; // Toda cadena de C debe terminar en '\0'
        if (cmd_parse(line, &cmd)) { // false si la línea está vacía
            show_prompt = commands_execute(&cmd, reply, sizeof reply); // Respuesta en reply
            uart_link_send_text(reply); // Envía la respuesta
            uart_link_send_text("\r\n"); // Salto de línea
        }
    }
    line_len = 0U; // Línea lista para empezar de nuevo
    line_too_long = false; // Reinicia el indicador
    return show_prompt; // Indica a quien llamó si debe imprimir "> "
}
