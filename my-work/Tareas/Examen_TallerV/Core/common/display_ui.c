// Core/common/display_ui.c — decide qué se dibuja; el envío al display lo hace ssd1306.c

/* -
 * Decide qué se ve en la OLED. Lee el RTC y combina, según la pantalla, la fecha, el
 * joystick, las gráficas de la captura o el RGB. Dibuja en RAM y marca la imagen para
 * que el driver la envíe.
 */

#include <stdio.h> // snprintf()
#include "stm32f4xx_hal.h" // HAL_GetTick()
#include "display_ui.h" // Prototipos de este módulo
#include "adc_acq.h" // Estado de la captura
#include "adc_analysis.h" // Frecuencia y amplitud
#include "ds1307.h" // Reloj RTC
#include "joystick.h" // Posición del joystick
#include "rgb_led.h" // Configuración del LED
#include "ssd1306.h" // Funciones de dibujo

// Encabezado en la zona amarilla (filas 0..15); contenido en la azul (16..63)
#define HEADER_TEXT_Y     2 // Fila (y) del texto del encabezado
#define HEADER_LINE_Y    15 // Fila de la línea separadora
#define TEXT_BUF_SIZE    24 // Tamaño de los textos temporales
// Recuadro del joystick: lado impar para tener un píxel central exacto
#define BOX_X            81 // Columna del recuadro
#define BOX_Y            17 // Fila del recuadro
#define BOX_SIZE         47 // Lado del recuadro en píxeles
#define DOT_SIZE          3 // Lado del punto móvil
#define DOT_TRAVEL       21 // (47 - 2 de borde - 3 del punto) / 2
#define LVL_BAR_X        45 // Columna de las barras del joystick
#define LVL_BAR_WIDTH    32 // Ancho de esas barras
#define RGB_BAR_X        50 // Columna de las barras RGB
#define RGB_BAR_WIDTH    76 // Ancho de esas barras
// Pantalla CAPTURE con datos: dos franjas de 24 filas, texto a la izquierda y gráfica a la derecha
#define SIGNAL_ROW_Y     16 // Fila donde empieza la primera señal
#define SIGNAL_ROW_H     24 // Alto de cada franja
#define TEXT_LINE_H       8 // Altura de Font8
#define PLOT_X           46 // Columna donde empieza la gráfica
#define PLOT_WIDTH       (SSD1306_WIDTH - PLOT_X) // Ancho: lo que queda de la pantalla
#define PLOT_HEIGHT      22 // Alto de la gráfica
#define PLOT_DASH         4 // Separación de los puntos de la línea de 1,65 V
#define ADC_MAX_COUNT  4095U // Máximo de 12 bits
#define VREF_MV        3300U // Referencia del ADC en mV

static display_page_t page = PAGE_JOYSTICK; // Pantalla actual
static rtc_time_t rtc_time; // Última hora leída
static rtc_date_t rtc_date; // Última fecha leída
static bool rtc_ok = false; // true si la lectura es válida
static bool rtc_absent = false; // El último intento no obtuvo respuesta del bus
static uint32_t last_rtc_ms = 0U; // Momento del último intento de lectura
static bool redraw_now = true; // Un cambio de pantalla no espera el siguiente periodo
static uint32_t last_update_ms = 0U; // Momento del último redibujo
static uint32_t last_retry_ms = 0U; // Momento del último intento de inicializar la OLED

static void draw_header(void); // Encabezado común
static void draw_joystick(void); // Pantalla del joystick
static void draw_date(void); // Pantalla de fecha
static void draw_capture(void); // Pantalla de captura
static void draw_signal(uint8_t signal, int y); // Datos de una señal
static void draw_plot(uint8_t signal, int y); // Gráfica de una señal
static int plot_y(int top, uint16_t value); // Cuenta ADC -> fila de pantalla
static void draw_rgb(void); // Pantalla del LED RGB
static void draw_bar(int x, int y, int width, uint32_t value, uint32_t max); // Barra de nivel

void display_ui_init(void) // Inicialización
{
    (void)ssd1306_init(); // Intenta configurar la OLED
    last_retry_ms = HAL_GetTick(); // Guarda cuándo se intentó
}

bool display_ui_due(void) // Consulta para la FSM
{
    return redraw_now || ((HAL_GetTick() - last_update_ms) >= UI_REFRESH_MS); // Cambio de pantalla o ya pasaron 100 ms
}

void display_ui_read_rtc(void) // Lee el RTC para mostrarlo
{
    redraw_now = false; // Atiende el pedido de redibujo
    last_update_ms = HAL_GetTick(); // Marca el momento
    // Sin respuesta, cada intento puede costar decenas de ms: se reintenta con menos frecuencia
    if (rtc_absent && ((last_update_ms - last_rtc_ms) < UI_RETRY_MS)) { // ¿No responde y aún no toca reintentar?
        return; // Sale
    }
    last_rtc_ms = last_update_ms; // Marca el intento
    ds1307_status_t status = ds1307_read(&rtc_time, &rtc_date); // Lee hora y fecha
    rtc_ok = (status == DS1307_OK); // ¿Datos válidos?
    rtc_absent = (status == DS1307_BUS_ERROR); // ¿El chip no contestó?
}

void display_ui_draw(void) // Dibuja la pantalla actual
{
    joystick_update(); // Actualiza la lectura del joystick
    if (!ssd1306_online()) { // ¿Sin display?
        if ((HAL_GetTick() - last_retry_ms) < UI_RETRY_MS) { // ¿Aún no toca reintentar?
            return; // Sale
        }
        last_retry_ms = HAL_GetTick(); // Marca el reintento
        if (!ssd1306_init()) { // Intenta de nuevo; si falla...
            return; // ...sale
        }
    }
    ssd1306_clear(); // Framebuffer en blanco
    draw_header(); // Hora y título
    switch (page) { // Según la pantalla elegida
    case PAGE_DATE: // Fecha
        draw_date(); // Dibuja fecha
        break; // Sale del switch
    case PAGE_CAPTURE: // Captura
        draw_capture(); // Dibuja captura
        break; // Sale del switch
    case PAGE_RGB: // RGB
        draw_rgb(); // Dibuja RGB
        break; // Sale del switch
    case PAGE_JOYSTICK: // Comparte con default
    default: // Cualquier otro caso
        draw_joystick(); // Dibuja joystick
        break; // Sale del switch
    }
    ssd1306_commit(); // Marca las páginas que cambiaron
}

void display_ui_next_page(void) // Siguiente pantalla
{
    display_ui_show_page((display_page_t)(((uint32_t)page + 1U) % NUM_PAGES)); // Suma 1 y vuelve a 0 después de la última (módulo)
}

void display_ui_show_page(display_page_t new_page) // Cambia de pantalla
{
    if (new_page < NUM_PAGES) { // ¿Pantalla válida?
        page = new_page; // La guarda
        redraw_now = true; // Pide redibujar ya
    }
}

display_page_t display_ui_page(void) // Consulta
{
    return page; // Pantalla actual
}

// ---- Pantallas ---------------------------------------------------------

static void draw_header(void) // Dibuja la hora (izquierda) y el título (derecha)
{
    static const char *const titles[NUM_PAGES] = { "JOYSTICK", "DATE", "CAPTURE", "RGB" }; // Títulos en el orden de display_page_t
    char text[TEXT_BUF_SIZE]; // Texto temporal
    int length = 0; // Largo del título

    if (rtc_ok) { // ¿Hora válida?
        (void)snprintf(text, sizeof text, "%02u:%02u:%02u", (unsigned)rtc_time.hours, // Formato hh:mm:ss
                       (unsigned)rtc_time.minutes, (unsigned)rtc_time.seconds); // Minutos y segundos
    } else { // Sin hora válida
        (void)snprintf(text, sizeof text, "--:--:--"); // Muestra guiones
    }
    ssd1306_text(0, HEADER_TEXT_Y, text, &Font12); // Hora en la esquina izquierda
    const char *title = titles[page]; // Título de la pantalla
    if ((page == PAGE_CAPTURE) && (adc_acq_state() == ADC_ACQ_READY)) { // En captura con datos, el título muestra la Fs
        uint32_t fs_hz = adc_acq_data_fs_chz() / 100U; // Fs de los datos graficados
        (void)snprintf(text, sizeof text, "Fs %lu.%luk", (unsigned long)(fs_hz / 1000U), // Formato en kHz con un decimal
                       (unsigned long)((fs_hz % 1000U) / 100U)); // Parte decimal
        title = text; // Reemplaza el título
    }
    while (title[length] != '\0') { // Cuenta los caracteres
        length++; // Uno más
    }
    ssd1306_text(SSD1306_WIDTH - (length * (int)Font12.Width), HEADER_TEXT_Y, title, &Font12); // Alinea el título a la derecha
    ssd1306_hline(0, HEADER_LINE_Y, SSD1306_WIDTH); // Línea separadora
}

static void draw_joystick(void) // Pantalla del joystick
{
    const joystick_t *joy = joystick_state(); // Estado del joystick
    char text[TEXT_BUF_SIZE]; // Texto temporal
    int center_x = BOX_X + (BOX_SIZE / 2); // Centro horizontal del recuadro
    int center_y = BOX_Y + (BOX_SIZE / 2); // Centro vertical del recuadro

    if (joy->valid) { // ¿Hay lectura?
        (void)snprintf(text, sizeof text, "X1: %4u", (unsigned)joy->raw_x); // Texto de X
        ssd1306_text(0, 17, text, &Font12); // Lo dibuja
        (void)snprintf(text, sizeof text, "Y1: %4u", (unsigned)joy->raw_y); // Texto de Y
        ssd1306_text(0, 28, text, &Font12); // Lo dibuja
    } else { // Sin lectura
        ssd1306_text(0, 17, "X1: ----", &Font12); // Guiones en X
        ssd1306_text(0, 28, "Y1: ----", &Font12); // Guiones en Y
    }
    ssd1306_text(0, 40, "Lvl X:", &Font12); // Etiqueta de la barra X
    draw_bar(LVL_BAR_X, 41, LVL_BAR_WIDTH, (uint32_t)((joy->x < 0) ? -joy->x : joy->x), // Barra con el valor absoluto de X
             JOY_FULL_SCALE); // Máximo 1000
    ssd1306_text(0, 52, "Lvl Y:", &Font12); // Etiqueta de la barra Y
    draw_bar(LVL_BAR_X, 53, LVL_BAR_WIDTH, (uint32_t)((joy->y < 0) ? -joy->y : joy->y), // Barra con el valor absoluto de Y
             JOY_FULL_SCALE); // Máximo 1000
    ssd1306_rect(BOX_X, BOX_Y, BOX_SIZE, BOX_SIZE); // Recuadro
    if (!joy->live) { // El punto se reemplaza por el aviso: la posición no se está leyendo
        ssd1306_text(BOX_X + 3, center_y - 6, "PAUSED", &Font12); // Aviso de pausa
        return; // No se dibuja el punto
    }
    int dot_x = center_x + ((joy->x * DOT_TRAVEL) / JOY_FULL_SCALE); // Columna del punto según X
    int dot_y = center_y - ((joy->y * DOT_TRAVEL) / JOY_FULL_SCALE); // En pantalla y crece hacia abajo
    ssd1306_fill_rect(dot_x - (DOT_SIZE / 2), dot_y - (DOT_SIZE / 2), DOT_SIZE, DOT_SIZE); // Punto centrado en (dot_x, dot_y)
}

static void draw_date(void) // Pantalla de fecha
{
    char day[TEXT_BUF_SIZE] = "Day:    --"; // Texto del día (valor por defecto)
    char month[TEXT_BUF_SIZE] = "Month:  --"; // Texto del mes
    char year[TEXT_BUF_SIZE] = "Year:   ----"; // Texto del año

    if (rtc_ok) { // ¿Fecha válida?
        (void)snprintf(day, sizeof day, "Day:    %02u", (unsigned)rtc_date.day); // Día
        (void)snprintf(month, sizeof month, "Month:  %02u", (unsigned)rtc_date.month); // Mes
        (void)snprintf(year, sizeof year, "Year:   %04u", (unsigned)rtc_date.year); // Año
    } else { // No válida
        ssd1306_text(8, 53, "RTC not valid", &Font12); // Aviso
    }
    ssd1306_text(8, 18, day, &Font12); // Dibuja el día
    ssd1306_text(8, 30, month, &Font12); // Dibuja el mes
    ssd1306_text(8, 42, year, &Font12); // Dibuja el año
}

// Con datos: frecuencia, Vpp y forma de onda de cada señal. Sin datos: configuración y estado
static void draw_capture(void) // Pantalla de captura
{
    static const char *const names[] = { "IDLE", "CAPTURING", "READY", "ERROR" }; // Textos en el orden de adc_acq_state_t
    char text[TEXT_BUF_SIZE]; // Texto temporal

    if (adc_acq_state() == ADC_ACQ_READY) { // ¿Hay datos capturados?
        draw_signal(ADC_SIGNAL_PA4, SIGNAL_ROW_Y); // Franja de PA4
        draw_signal(ADC_SIGNAL_PA1, SIGNAL_ROW_Y + SIGNAL_ROW_H); // Franja de PA1
        return; // Listo
    }
    (void)snprintf(text, sizeof text, "Fs: %lu Hz", (unsigned long)(adc_acq_get_fs_chz() / 100U)); // Frecuencia configurada
    ssd1306_text(0, 20, text, &Font12); // La dibuja
    ssd1306_text(0, 34, "CH: 4,1", &Font12); // ADC1_IN4 (PA4) y ADC1_IN1 (PA1)
    (void)snprintf(text, sizeof text, "Status: %s", names[adc_acq_state()]); // Estado del ADC
    ssd1306_text(0, 48, text, &Font12); // Lo dibuja
}

// Una franja: nombre del pin, frecuencia, voltaje pico a pico y gráfica
static void draw_signal(uint8_t signal, int y) // Dibuja la franja de una señal
{
    const adc_signal_t *info = adc_analysis_result(signal); // Resultado del análisis
    char text[TEXT_BUF_SIZE]; // Texto temporal
    uint32_t vpp_mv = (((uint32_t)info->max - info->min) * VREF_MV) / ADC_MAX_COUNT; // Cuentas pico a pico -> milivoltios

    ssd1306_text(0, y, (signal == ADC_SIGNAL_PA4) ? "PA4" : "PA1", &Font8); // Nombre del pin
    if (info->freq_chz != 0U) { // ¿Se midió la frecuencia?
        (void)snprintf(text, sizeof text, "%lu Hz", // Frecuencia en Hz
                       (unsigned long)((info->freq_chz + 50U) / 100U)); // Redondeo a 1 Hz
    } else { // No se midió
        (void)snprintf(text, sizeof text, "-- Hz"); // Guiones
    }
    ssd1306_text(0, y + TEXT_LINE_H, text, &Font8); // Segundo renglón
    (void)snprintf(text, sizeof text, "%lu.%02luVpp", (unsigned long)(vpp_mv / 1000U), // Voltaje pico a pico con dos decimales
                   (unsigned long)((vpp_mv % 1000U) / 10U)); // Parte decimal
    ssd1306_text(0, y + (2 * TEXT_LINE_H), text, &Font8); // Tercer renglón
    draw_plot(signal, y + 1); // Gráfica a la derecha
}

// Escala vertical fija de 0 a 3,3 V: se ven la amplitud y el offset reales.
// Cada columna toma la señal interpolada y se une con la anterior por un tramo vertical.
static void draw_plot(uint8_t signal, int y) // Dibuja la forma de onda
{
    const adc_signal_t *info = adc_analysis_result(signal); // Ventana de muestras a graficar
    int previous = plot_y(y, adc_analysis_value(signal, info->view_start_q8)); // Fila del primer punto

    for (int x = 0; x < PLOT_WIDTH; x += PLOT_DASH) { // Cada 4 columnas
        ssd1306_pixel(PLOT_X + x, y + (PLOT_HEIGHT / 2)); // Referencia: 1,65 V
    }
    for (int x = 0; x < PLOT_WIDTH; x++) { // Una columna por punto
        uint32_t pos = info->view_start_q8 // Posición en la señal que corresponde a esta columna
                       + ((info->view_span_q8 * (uint32_t)x) / (uint32_t)(PLOT_WIDTH - 1)); // Reparte la ventana en el ancho disponible
        int current = plot_y(y, adc_analysis_value(signal, pos)); // Fila de este punto
        int upper = (current < previous) ? current : previous; // Extremo superior del tramo
        int lower = (current < previous) ? previous : current; // Extremo inferior

        ssd1306_fill_rect(PLOT_X + x, upper, 1, (lower - upper) + 1); // Tramo vertical que une con el punto anterior
        previous = current; // Guarda para la siguiente columna
    }
}

// 0 cuentas -> fila inferior; 4095 -> fila superior (en pantalla y crece hacia abajo)
static int plot_y(int top, uint16_t value) // Convierte cuentas a fila
{
    return top + (PLOT_HEIGHT - 1) - (int)(((uint32_t)value * (PLOT_HEIGHT - 1)) / ADC_MAX_COUNT); // Fila inferior menos la altura proporcional al valor
}

// Las barras muestran la intensidad configurada, no el duty instantáneo de la respiración
static void draw_rgb(void) // Pantalla del LED RGB
{
    static const char *const modes[NUM_RGB_MODES] = { "OFF", "BREATH", "STATIC" }; // Textos de los modos
    static const char labels[3] = { 'R', 'G', 'B' }; // Letra de cada color
    const rgb_config_t *rgb = rgb_led_config(); // Configuración actual
    const uint8_t levels[3] = { rgb->red, rgb->green, rgb->blue }; // Intensidades en un arreglo
    char text[TEXT_BUF_SIZE]; // Texto temporal

    for (int i = 0; i < 3; i++) { // Un renglón por color
        int y = 16 + (i * 9); // La fuente deja filas vacías: los renglones no se tocan
        (void)snprintf(text, sizeof text, "%c:%3u%%", labels[i], (unsigned)levels[i]); // Letra y porcentaje
        ssd1306_text(0, y, text, &Font12); // Lo dibuja
        draw_bar(RGB_BAR_X, y + 1, RGB_BAR_WIDTH, levels[i], RGB_LEVEL_MAX); // Barra proporcional
    }
    (void)snprintf(text, sizeof text, "Period: %u.%u s", (unsigned)(rgb->period_ms / 1000U), // Periodo en segundos con un decimal
                   (unsigned)((rgb->period_ms % 1000U) / 100U)); // Parte decimal
    ssd1306_text(0, 43, text, &Font12); // Lo dibuja
    (void)snprintf(text, sizeof text, "Mode: %s", modes[rgb->mode]); // Nombre del modo
    ssd1306_text(0, 53, text, &Font12); // Lo dibuja
}

// Barra horizontal de 7 píxeles de alto: el relleno es proporcional a value / max
static void draw_bar(int x, int y, int width, uint32_t value, uint32_t max) // Dibuja una barra
{
    int filled = (int)((value * (uint32_t)width) / max); // Píxeles a rellenar

    ssd1306_hline(x, y + 6, width); // Línea base: marca el recorrido total
    ssd1306_fill_rect(x, y + 1, filled, 5); // Relleno
}
