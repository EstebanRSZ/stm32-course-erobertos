// Core/app_3_dma_idle/app.c — Etapa 3: recepción por DMA, finalizada por la línea IDLE
#include <stdbool.h>
#include <stdio.h>  // snprintf()
#include <string.h> // strlen()
#include "stm32f4xx_hal.h" // Librería HAL
#include "app.h" // app_init() y app_loop() de la etapa seleccionada
#include "system.h" // SystemClock_Config() y Error_Handler()

#define TX_TIMEOUT_MS  100U // Timeout de HAL_UART_Transmit() en milisegundos
#define RX_DMA_SIZE    32U  // Pequeño intencionalmente: fácil de llenar en los experimentos

static UART_HandleTypeDef huart2;  // Handle de USART2
static DMA_HandleTypeDef hdma_usart2_rx; // static: la HAL conserva un puntero a él
static uint8_t rx_dma_buf[RX_DMA_SIZE];  // El DMA escribe aquí los bytes recibidos
static volatile bool rx_event_ready = false; // Lo activa el callback y lo desactiva app_loop()
static volatile uint16_t rx_event_size = 0U;// Bytes del último bloque recibido
static volatile uint32_t rx_event_type = 0U; // Evento que cerró el bloque (IDLE, TC o HT)
static volatile uint32_t rx_error_count = 0U; // Cantidad de errores de recepción
static volatile uint32_t rx_last_error = 0U; // Código del último error

static void uart2_init(void); //Inicializa USART2 a 115200 8N1 en PA2/PA3, con DMA y eventos de línea IDLE
static void uart2_start_rx(void); //Inicia la recepción por DMA en rx_dma_buf 
static void uart2_send_text(const char *text); //Envía una cadena de C por USART2 y espera que termine (bloqueante)
static void print_block(uint32_t event_type, uint16_t size); //Imprime un bloque recibido 
static void event_name(uint32_t event_type, char *name, size_t name_size);//Escribe en name[] el nombre de un evento obtenido de HAL_UARTEx_GetRxEventType()

// Se ejecuta una sola vez al iniciar, después del reloj y el heartbeat. Configura USART2 y su DMA, imprime el mensaje inicial e inicia la primera recepción.
void app_init(void)
{
    uart2_init(); //Inicializa USART2 a 115200 8N1 en PA2/PA3, con DMA y eventos de línea IDLE
    uart2_send_text("\r\nStage 3: DMA reception, ended by IDLE.\r\n"); // Mensaje inicial
    uart2_start_rx();//Inicia la recepción por DMA en rx_dma_buf
}

// Se ejecuta continuamente, llamado desde main(). Cuando el callback anuncia un bloque, toma el evento e imprime el bloque.Después, reporta cualquier error.
void app_loop(void)
{
    static uint32_t reported_errors = 0U; // Errores que ya se reportaron
    char msg[64]; // Mensaje de error

    if (rx_event_ready) {
        uint16_t size_aux; // Copia local del tamaño
        uint32_t type_aux;// Copia local del tipo de evento

        __disable_irq(); // Tomar el evento: ningún callback puede intervenir
        size_aux = rx_event_size; // Copia local del tamaño
        type_aux = rx_event_type;// Copia local del tipo de evento
        rx_event_ready = false;// Se desactiva el aviso para app_loop()
        __enable_irq();              // Volvemos a permitir interrupciones
        print_block(type_aux, size_aux); // Imprime el bloque recibido, leyendo rx_dma_buf directamente
    }

    if (rx_error_count != reported_errors) { // Hay errores nuevos sin reportar
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n", // Mensaje de error con el código del último error
                       (unsigned long)rx_last_error);
        uart2_send_text(msg); // Envía el mensaje de error al usuario
    }
}

// ---- Interrupciones ----------------------------------------------------

// Manejador de interrupción de USART2, se reciben los eventos de línea IDLE y los errores de recepción.
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2); //IRQ de USART2
}

// Manejador de interrupción del stream 5 de DMA1, aquí se reciben los eventos de buffer lleno (TC) y los errores del DMA.
// Sin él, la HAL nunca sabe que el DMA ha finalizado.
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx); //IRQ del stream 5 de DMA1
}

// Llamado por HAL_UART_Init(), justo antes de escribir los registros de USART. Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// Prepara todo lo relacionado con USART2: relojes, pines, stream del DMA y NVIC.
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines 

    if (huart->Instance != USART2) { //Solo configuramos USART2
        return; 
    }

    // 1. Relojes: USART2, sus pines (GPIOA) y su controlador DMA (DMA1)
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    // 2. Pines: PA2 = TX, PA3 = RX, ambos conectados a USART2 mediante AF7
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;  // Función alternativa push-pull
    gpio.Pull      = GPIO_PULLUP;    // Una línea UART en reposo está en alto
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;  // Alta velocidad de conmutación
    gpio.Alternate = GPIO_AF7_USART2; // AF7 = USART2
    HAL_GPIO_Init(GPIOA, &gpio); // Inicializacion de los pines

    // 3. DMA: stream 5, canal 4, es la línea de solicitud de USART2_RX
    hdma_usart2_rx.Instance                 = DMA1_Stream5; // Stream 5 de DMA1
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;// Canal 4, línea de solicitud USART2_RX
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY; // De la UART a la memoria
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;   // Siempre el mismo registro de datos
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE; // Avanza a la siguiente posición del buffer
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;// Lee 1 byte del periférico
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // Escribe 1 byte en memoria
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL; // Se detiene cuando se llena
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;// Prioridad alta entre streams
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;  // Modo directo, sin FIFO

    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) { // Inicialización del DMA
        Error_Handler();    // Si falla, se queda aquí
    }

    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx);  // El handle de UART ahora conoce su DMA de RX

    // 4. NVIC: el stream del DMA (TC) y USART2 (IDLE, errores)
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0); // Con el agrupamiento de HAL_Init() solo cuenta el 2
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);// Habilita la interrupción del stream 5 de DMA1
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 1);       // Mismo nivel: ninguna de las dos interrumpe a la otra
    HAL_NVIC_EnableIRQ(USART2_IRQn); // Habilita la interrupción de USART2
}

// Llamado por la HAL, dentro de una interrupción, cuando llega un bloque (IDLE o TC).// Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// Size = número de bytes en rx_dma_buf. Anuncia el bloque y reinicia la recepción.
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2) { // El callback es compartido, luego verificamos la UART
        rx_event_size = Size; // Tamaño del bloque recibido
        rx_event_type = HAL_UARTEx_GetRxEventType(huart); // IDLE, TC o HT
        rx_event_ready = true; // Aviso para app_loop()
        uart2_start_rx();// El DMA vuelve a llenar el mismo buffer
    }
}

// Llamado por la HAL, dentro de una interrupción, cuando USART2 o su DMA reportan un error. Escribimos nuestra propia versión porque la HAL define esta función como __weak.
// En modo DMA, cada error detiene la recepción, por lo que se registra y se reinicia.
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) { // Verificamos que el callback sea para USART2
        rx_last_error = HAL_UART_GetError(huart); // Código del error
        rx_error_count++;     // Incrementa el contador de errores
        uart2_start_rx();// se detiene la recepción, para arrancarla de nuevo
    }
}

// ---- Funciones privadas ------------------------------------------------

// Configura el handle de USART2 y llama a HAL_UART_Init(). Los relojes, pines, DMA y NVIC ahora los configura HAL_UART_MspInit(),
// función que HAL_UART_Init() llama internamente.
static void uart2_init(void)
{
    huart2.Instance          = USART2; // Selecciona USART2
    huart2.Init.BaudRate      = 115200U; // Baudios
    huart2.Init.WordLength    = UART_WORDLENGTH_8B;  // 8 bits de datos
    huart2.Init.StopBits      = UART_STOPBITS_1; // 1 bit de parada
    huart2.Init.Parity        = UART_PARITY_NONE;  // Sin paridad
    huart2.Init.Mode          = UART_MODE_TX_RX;// Habilita TX y RX
    huart2.Init.HwFlowCtl     = UART_HWCONTROL_NONE; // Sin control de flujo por hardware
    huart2.Init.OverSampling = UART_OVERSAMPLING_16; // 16 muestras por bit

    if (HAL_UART_Init(&huart2) != HAL_OK) {// Si falla la inicialización, entra en el manejador de errores
        Error_Handler(); // entra en el manejador de errores
    }
}

// Inicia la recepción por DMA en rx_dma_buf hasta que se detecte una línea IDLE o hasta que el buffer esté lleno
// La HAL también activa el evento Half Transfer (HT), pero lo desactivamos
static void uart2_start_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma_buf, RX_DMA_SIZE) == HAL_OK) { // Recepción por DMA hasta IDLE o buffer lleno
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT); // Sin interrupción a mitad del buffer 
    }
}

// Envía un texto por USART2 y espera a que termine (bloqueante)
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text,(uint16_t)strlen(text), TX_TIMEOUT_MS); // Transmite todo el texto; (void) ignora el estado retornado
}

// Imprime un bloque recibido como "[EVENT size bytes] 'text'", leyendo rx_dma_buf directamente. Los bytes que no se pueden mostrar, como '\r', aparecen como '.'.
static void print_block(uint32_t event_type, uint16_t size)
{
    char name[5];// Nombre del evento: "IDLE" + '\0'
    char text[RX_DMA_SIZE + 1U];  // Copia imprimible del bloque (+1 para el '\0')
    char msg[RX_DMA_SIZE + 32U];// Mensaje final, el bloque más el texto que lo rodea

    if (size > RX_DMA_SIZE) {// Protección cuando tamaño mayor que el buffer
        size = RX_DMA_SIZE;// Se seteea al macimo para nunca leer más allá del buffer
    }

    for (uint16_t i = 0U; i < size; i++) {// Recorre los bytes recibidos
        uint8_t byte_aux = rx_dma_buf[i];// Toma un byte del buffer del DMA
        text[i] = ((byte_aux >= 0x20U) && (byte_aux < 0x7FU)) ? (char)byte_aux : '.'; // Si no es imprimible, pone '.'
    }

    text[size] = '\0'; // Cierra la cadena
    event_name(event_type, name, sizeof name); // Obtiene el nombre del evento

    (void)snprintf(msg, sizeof msg, "[%s %u bytes] '%s'\r\n", // Arma el mensaje: evento, tamaño y texto
                   name, (unsigned int)size, text);

    uart2_send_text(msg);   // Envía el mensaje a la terminal
}

// Escribe en name[] el nombre del evento de recepción.
// El arreglo name[] pertenece a la función que la llama.
static void event_name(uint32_t event_type, char *name, size_t name_size)
{
    switch (event_type) {   // Elige según el tipo de evento
    case HAL_UART_RXEVENT_IDLE:  // La línea quedó inactiva
        (void)snprintf(name, name_size, "IDLE");  // Escribe "IDLE" sin pasarse del tamaño de name[]
        break;// Sale del switch

    case HAL_UART_RXEVENT_TC: // El buffer se llenó (Transfer Complete)
        (void)snprintf(name, name_size, "TC");     // Escribe "TC"
        break;  // Sale del switch

    case HAL_UART_RXEVENT_HT:// Mitad del buffer (Half Transfer)
        (void)snprintf(name, name_size, "HT");  // Escribe "HT"
        break;     // Sale del switch

    default:// Evento desconocido
        (void)snprintf(name, name_size, "?");  // Escribe "?"
        break;// Sale del switch
    }
}
