// Core/app_2_interrupt/app.c — Etapa 2: recepción por interrupción
#include <stdbool.h>
#include <stdio.h>  // snprintf()
#include <string.h> // strlen()
#include "stm32f4xx_hal.h" // Librería HAL
#include "app.h" // app_init() y app_loop() de la etapa seleccionada
#include "system.h" // SystemClock_Config() y Error_Handler()
#include "cmd_parser.h" // Interpreta la línea de comandos y llena un cmd_t
#include "commands.h" //funciones que ejecutan los comandos y devuelven la respuesta

#define TX_TIMEOUT_MS  100U // Timeout de HAL_UART_Transmit() en milisegundos
#define RX_RING_SIZE   64U// Tamaño del buffer circular de recepción, potencia de 2 para calcular el índice con una máscara

static UART_HandleTypeDef huart2; // Handle de USART2
static uint8_t rx_byte; //La HAL guarda aquí el byte recibido; luego pasa al ring buffer en HAL_UART_RxCpltCallback()
static uint8_t rx_ring[RX_RING_SIZE]; // Buffer circular (ring buffer)
static volatile uint16_t rx_head = 0U; //Solo lo escribe la interrupción
static volatile uint16_t rx_tail = 0U;// Solo lo escribe app_loop()
static volatile uint32_t rx_error_count = 0U; //Cantidad de errores de recepción
static volatile uint32_t rx_last_error = 0U;  //Código del último error

static void uart2_init(void); //Configuracion del USART2 a 115200 8N1 en PA2/PA3, con interrupciones
static void uart2_start_rx(void); //Pide a la HAL recibir un byte por interrupción en rx_byte
static void uart2_send_text(const char *text); //Cadena de texto por USART2 y es bloqueante e ignora errores
static void rx_ring_put(uint8_t byte_to_put);// Guarda un byte en el ring buffer, llamado desde la interrupción
static bool rx_ring_get(uint8_t *byte_to_get);// Saca un byte del ring buffer, llamado desde app_loop()

#define LINE_MAX_LEN  63U // Longitud máxima de la línea de comandos, sin incluir '\0'

static char line[LINE_MAX_LEN + 1U]; // Línea que se está escribiendo (+1 para el '\0')
static uint16_t line_len = 0U;// Caracteres guardados en la línea
static bool line_too_long = false;  // true si la línea superó el máximo

static void line_add_byte(uint8_t new_byte); //Agrega Byte recibido a la línea que se está escribiendo y hace eco de él. Enter finaliza la línea y ejecuta line_execute()
static void line_execute(void); //Se ejecuta cuando se termina de escribir una línea: la interpreta, ejecuta el comando y la vacía para la siguiente


// Agrega un byte recibido a la línea que se está escribiendo y hace eco de él.
// Enter (\r, \n o \r\n) finaliza la línea y ejecuta line_execute().
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U; // Byte anterior, para detectar "\r\n"

    if ((new_byte == '\n') && (previous_byte == '\r')) { // Detecta la segunda parte de "\r\n" y la ignora
        previous_byte = new_byte; //Agrega el byte actual para la próxima 
        return;// Segunda parte de "\r\n": ya fue procesada
    }
    previous_byte = new_byte; //Guarda el byte actual para la próxima llamada

    if ((new_byte == '\r') || (new_byte == '\n')) {    // Fin de línea
        uart2_send_text("\r\n"); // Salto de línea en la terminal
        line_execute();// Interpreta y ejecuta la línea
        uart2_send_text("> ");// Prompt para el siguiente comando
    } else if ((new_byte == '\b') || (new_byte == 0x7FU)) { // Retroceso (Backspace o DEL)
        if ((line_len > 0U) && !line_too_long) { // Si hay algo que borrar y la línea no está demasiado larga
            line_len--;   // Quita el último carácter de la línea
            uart2_send_text("\b \b");// Lo borra en la terminal: atrás, espacio, atrás
        }
    } else if (line_len < LINE_MAX_LEN) {// Carácter normal, si hay espacio
        line[line_len] = (char)new_byte; // Agrega el byte a la línea
        line_len++; // Incrementa la longitud de la línea
        (void)HAL_UART_Transmit(&huart2, &new_byte, 1U, TX_TIMEOUT_MS);   // Eco del byte
    } else {
        line_too_long = true; // Continuar leyendo, pero rechazar la línea
    }
}

// Convierte la línea terminada en una cadena de C, la interpreta, ejecuta el comando y la vacía para la siguiente. Donde las líneas vacías se ignoram
static void line_execute(void)
{
    cmd_t cmd;// Comando interpretado
    char reply[96]; //Respuesta del comando

    if (line_too_long) { //si la linea superó el máximo, se descarta y se avisa al usuario
        uart2_send_text("error: line too long\r\n"); // Mensaje de error
    } else {
        line[line_len] = '\0';  // Toda cadena de C debe terminar en '\0'
        if (cmd_parse(line, &cmd)) {    // false si la línea está vacía
            commands_execute(&cmd, reply, sizeof reply); // Ejecuta el comando de la línea y devuelve la respuesta en reply
            uart2_send_text(reply); // Envía la respuesta al usuario
            uart2_send_text("\r\n"); // Salto de línea después de la respuesta
        }
    }
    line_len = 0U;   // se vacía la línea para la siguiente
    line_too_long = false; // se reinicia el flag de línea demasiado larga
}


// Se ejecuta una sola vez al iniciar, después del reloj y el heartbeat. Configura USART2, imprime el mensaje inicial e inicia la primera recepción.
void app_init(void)
{
    uart2_init(); //Inicializa USART2 a 115200 8N1 en PA2/PA3, con interrupciones
    uart2_send_text("\r\nStage 2: interrupt reception.\r\n> "); // Mensaje inicial y prompt
    uart2_start_rx(); //Inicializa la recepción por interrupción, se pide a la HAL recibir un byte en rx_byte
}

// Alimenta el buffer de línea con los bytes recibidos y reporta errores de UART.
void app_loop(void)
{
    static uint32_t reported_errors = 0U; // Errores que ya se reportaron
    uint8_t byte_aux;// Byte sacado del ring buffer
    char msg[64]; // Mensaje de error
    

    // 1. Procesar todos los bytes pendientes en el ring buffer
    while (rx_ring_get(&byte_aux)) { // Saca un byte del ring buffer, si hay alguno
        line_add_byte(byte_aux); // Agrega el byte a la línea que se está escribiendo y hace eco de él
    }

    // 2. Reportar los errores de recepción detectados por la interrupción
    if (rx_error_count != reported_errors) { // Si hay errores nuevos
        reported_errors = rx_error_count; // Actualiza el contador de errores reportados
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n", (unsigned long)rx_last_error); // Mensaje de error con el código del último error
        uart2_send_text(msg); // Envía el mensaje de error al usuario
    }
}

// ---- Interrupciones ----------------------------------------------------

// Manejador de interrupción de USART2: su nombre debe coincidir con la tabla de vectores. Solo pasa el evento a la HAL, que averigua qué ocurrió.
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2); //IRQ de USART2
}

// Llamado por la HAL, dentro de la interrupción, cuando llega el byte solicitado.Escribimos nuestra propia versión porque la HAL define esta función como __weak (un reemplazo vacío), así que el linker usa la nuestra.
// Guarda el byte en el ring buffer y pide el siguiente.
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) { // El callback es compartido: verificamos la UART
        rx_ring_put(rx_byte); // Guardamos el byte recibido en el ring buffer
        uart2_start_rx(); // Pedir a la HAL el siguiente byte
    }
}

// Llamado por la HAL, dentro de la interrupción, cuando USART2 reporta un error. También es una función __weak de la HAL que reemplazamos.
// Registra el error y reinicia la recepción.
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) { // El callback es compartido, verificamos la UART
        rx_last_error = HAL_UART_GetError(huart); // Código del error
        rx_error_count++; // Incrementa el contador de errores
        uart2_start_rx(); // Un overrun detiene la recepción: arrancarla de nuevo
    }
}

// ---- Funciones privadas ------------------------------------------------

// Configura USART2 a 115200 8N1 en PA2/PA3 y le permite interrumpir a la CPU.
static void uart2_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    // 1. Habilita los relojes de USART2 en APB1 y de GPIOA en AHB1
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    // 2. AF7 conecta PA2 (TX) y PA3 (RX) con USART2
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;// Función alternativa push-pull
    gpio.Pull      = GPIO_PULLUP;   // Una línea UART en reposo está en alto
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;  // Alta velocidad de conmutación
    gpio.Alternate = GPIO_AF7_USART2; // AF7 = USART2
    HAL_GPIO_Init(GPIOA, &gpio);

    // 3. Configura USART2 a 115200 8N1, con TX y RX sin control de flujo
    huart2.Instance          = USART2; // Seleccion USART2
    huart2.Init.BaudRate     = 115200U; // Baudios
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;   // 8 bits de datos
    huart2.Init.StopBits     = UART_STOPBITS_1;   // 1 bit de parada
    huart2.Init.Parity       = UART_PARITY_NONE;  // Sin paridad
    huart2.Init.Mode         = UART_MODE_TX_RX;   // Habilita TX y RX
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;  // Sin control de flujo por hardware
    huart2.Init.OverSampling = UART_OVERSAMPLING_16; // 16 muestras por bit

    if (HAL_UART_Init(&huart2) != HAL_OK) { // Inicializa la UART con la configuración anterior
        Error_Handler(); // Si falla la inicialización, entra en el manejador de errores
    }

    // 4. Habilita la IRQ de USART2 con mayor prioridad que el heartbeat
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0); // 2 es más urgente que el 3 de TIM2
    HAL_NVIC_EnableIRQ(USART2_IRQn); // Habilita la interrupción de USART2
}

// Pide a la HAL recibir un byte por interrupción en rx_byte.Retorna de inmediato; el byte llega después, mediante HAL_UART_RxCpltCallback().
static void uart2_start_rx(void)
{
    (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1U); // Pide a la HAL recibir un byte por interrupción en rx_byte
}

// Envía una cadena de C y espera hasta que haya salido (bloqueante, como en la Etapa 1)
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text, (uint16_t)strlen(text), TX_TIMEOUT_MS); 
}

// Ring buffer, lado productor: solo se llama desde la interrupción. Guarda byte_to_put en rx_head. Si el buffer está lleno, el byte se descarta.
static void rx_ring_put(uint8_t byte_to_put)
{
    uint16_t next = (uint16_t)((rx_head + 1U) & (RX_RING_SIZE - 1U)); // Siguiente índice; la máscara lo regresa a 0

    if (next != rx_tail) {      // Se deja un espacio libre para distinguir lleno de vacío
        rx_ring[rx_head] = byte_to_put;
        rx_head = next;   // Se avanza después de guardar el dato
    }
}

// Ring buffer, lado consumidor, solo se llama desde app_loop(). Copia el byte más antiguo en *byte_to_get. Devuelve false si el buffer está vacío.
static bool rx_ring_get(uint8_t *byte_to_get)
{
    if (rx_tail == rx_head) {  //Con indices iguales no hay datos
        return false;
    }
    *byte_to_get = rx_ring[rx_tail]; // Copia el byte más antiguo
    rx_tail = (uint16_t)((rx_tail + 1U) & (RX_RING_SIZE - 1U)); // Libera la posición leída 
    return true; // Si se lee un byte, se devuelve true
}
