// Core/common/display_ui.c — decide qué se dibuja; el envío al display lo hace ssd1306.c
#include <stdio.h> // snprintf()
#include "stm32f4xx_hal.h" // HAL_GetTick()
#include "display_ui.h"
#include "adc_acq.h"
#include "adc_analysis.h"
#include "ds1307.h"
#include "joystick.h"
#include "rgb_led.h"
#include "ssd1306.h"

// Encabezado en la zona amarilla (filas 0..15); contenido en la azul (16..63)
#define HEADER_TEXT_Y     2
#define HEADER_LINE_Y    15
#define TEXT_BUF_SIZE    24
// Recuadro del joystick: lado impar para tener un píxel central exacto
#define BOX_X            81
#define BOX_Y            17
#define BOX_SIZE         47
#define DOT_SIZE          3
#define DOT_TRAVEL       21 // (47 - 2 de borde - 3 del punto) / 2
#define LVL_BAR_X        45
#define LVL_BAR_WIDTH    32
#define RGB_BAR_X        50
#define RGB_BAR_WIDTH    76
// Pantalla CAPTURE con datos: dos franjas de 24 filas, texto a la izquierda y gráfica a la derecha
#define SIGNAL_ROW_Y     16
#define SIGNAL_ROW_H     24
#define TEXT_LINE_H       8 // Altura de Font8
#define PLOT_X           46
#define PLOT_WIDTH       (SSD1306_WIDTH - PLOT_X)
#define PLOT_HEIGHT      22
#define PLOT_DASH         4 // Separación de los puntos de la línea de 1,65 V
#define ADC_MAX_COUNT  4095U
#define VREF_MV        3300U

static display_page_t page = PAGE_JOYSTICK;
static rtc_time_t rtc_time;
static rtc_date_t rtc_date;
static bool rtc_ok = false;
static bool rtc_absent = false; // El último intento no obtuvo respuesta del bus
static uint32_t last_rtc_ms = 0U;
static bool redraw_now = true; // Un cambio de pantalla no espera el siguiente periodo
static uint32_t last_update_ms = 0U;
static uint32_t last_retry_ms = 0U;

static void draw_header(void);
static void draw_joystick(void);
static void draw_date(void);
static void draw_capture(void);
static void draw_signal(uint8_t signal, int y);
static void draw_plot(uint8_t signal, int y);
static int plot_y(int top, uint16_t value);
static void draw_rgb(void);
static void draw_bar(int x, int y, int width, uint32_t value, uint32_t max);

void display_ui_init(void)
{
    (void)ssd1306_init();
    last_retry_ms = HAL_GetTick();
}

bool display_ui_due(void)
{
    return redraw_now || ((HAL_GetTick() - last_update_ms) >= UI_REFRESH_MS);
}

void display_ui_read_rtc(void)
{
    redraw_now = false;
    last_update_ms = HAL_GetTick();
    // Sin respuesta, cada intento puede costar decenas de ms: se reintenta con menos frecuencia
    if (rtc_absent && ((last_update_ms - last_rtc_ms) < UI_RETRY_MS)) {
        return;
    }
    last_rtc_ms = last_update_ms;
    ds1307_status_t status = ds1307_read(&rtc_time, &rtc_date);
    rtc_ok = (status == DS1307_OK);
    rtc_absent = (status == DS1307_BUS_ERROR);
}

void display_ui_draw(void)
{
    joystick_update();
    if (!ssd1306_online()) {
        if ((HAL_GetTick() - last_retry_ms) < UI_RETRY_MS) {
            return;
        }
        last_retry_ms = HAL_GetTick();
        if (!ssd1306_init()) {
            return;
        }
    }
    ssd1306_clear();
    draw_header();
    switch (page) {
    case PAGE_DATE:
        draw_date();
        break;
    case PAGE_CAPTURE:
        draw_capture();
        break;
    case PAGE_RGB:
        draw_rgb();
        break;
    case PAGE_JOYSTICK: // Comparte con default
    default:
        draw_joystick();
        break;
    }
    ssd1306_commit();
}

void display_ui_next_page(void)
{
    display_ui_show_page((display_page_t)(((uint32_t)page + 1U) % NUM_PAGES));
}

void display_ui_show_page(display_page_t new_page)
{
    if (new_page < NUM_PAGES) {
        page = new_page;
        redraw_now = true;
    }
}

display_page_t display_ui_page(void)
{
    return page;
}

// ---- Pantallas ---------------------------------------------------------

static void draw_header(void)
{
    static const char *const titles[NUM_PAGES] = { "JOYSTICK", "DATE", "CAPTURE", "RGB" };
    char text[TEXT_BUF_SIZE];
    int length = 0;

    if (rtc_ok) {
        (void)snprintf(text, sizeof text, "%02u:%02u:%02u", (unsigned)rtc_time.hours,
                       (unsigned)rtc_time.minutes, (unsigned)rtc_time.seconds);
    } else {
        (void)snprintf(text, sizeof text, "--:--:--");
    }
    ssd1306_text(0, HEADER_TEXT_Y, text, &Font12);
    const char *title = titles[page];
    if ((page == PAGE_CAPTURE) && (adc_acq_state() == ADC_ACQ_READY)) {
        uint32_t fs_hz = adc_acq_data_fs_chz() / 100U; // Fs de los datos graficados
        (void)snprintf(text, sizeof text, "Fs %lu.%luk", (unsigned long)(fs_hz / 1000U),
                       (unsigned long)((fs_hz % 1000U) / 100U));
        title = text;
    }
    while (title[length] != '\0') {
        length++;
    }
    ssd1306_text(SSD1306_WIDTH - (length * (int)Font12.Width), HEADER_TEXT_Y, title, &Font12);
    ssd1306_hline(0, HEADER_LINE_Y, SSD1306_WIDTH);
}

static void draw_joystick(void)
{
    const joystick_t *joy = joystick_state();
    char text[TEXT_BUF_SIZE];
    int center_x = BOX_X + (BOX_SIZE / 2);
    int center_y = BOX_Y + (BOX_SIZE / 2);

    if (joy->valid) {
        (void)snprintf(text, sizeof text, "X1: %4u", (unsigned)joy->raw_x);
        ssd1306_text(0, 17, text, &Font12);
        (void)snprintf(text, sizeof text, "Y1: %4u", (unsigned)joy->raw_y);
        ssd1306_text(0, 28, text, &Font12);
    } else {
        ssd1306_text(0, 17, "X1: ----", &Font12);
        ssd1306_text(0, 28, "Y1: ----", &Font12);
    }
    ssd1306_text(0, 40, "Lvl X:", &Font12);
    draw_bar(LVL_BAR_X, 41, LVL_BAR_WIDTH, (uint32_t)((joy->x < 0) ? -joy->x : joy->x),
             JOY_FULL_SCALE);
    ssd1306_text(0, 52, "Lvl Y:", &Font12);
    draw_bar(LVL_BAR_X, 53, LVL_BAR_WIDTH, (uint32_t)((joy->y < 0) ? -joy->y : joy->y),
             JOY_FULL_SCALE);
    ssd1306_rect(BOX_X, BOX_Y, BOX_SIZE, BOX_SIZE);
    if (!joy->live) { // El punto se reemplaza por el aviso: la posición no se está leyendo
        ssd1306_text(BOX_X + 3, center_y - 6, "PAUSED", &Font12);
        return;
    }
    int dot_x = center_x + ((joy->x * DOT_TRAVEL) / JOY_FULL_SCALE);
    int dot_y = center_y - ((joy->y * DOT_TRAVEL) / JOY_FULL_SCALE); // En pantalla y crece hacia abajo
    ssd1306_fill_rect(dot_x - (DOT_SIZE / 2), dot_y - (DOT_SIZE / 2), DOT_SIZE, DOT_SIZE);
}

static void draw_date(void)
{
    char day[TEXT_BUF_SIZE] = "Day:    --";
    char month[TEXT_BUF_SIZE] = "Month:  --";
    char year[TEXT_BUF_SIZE] = "Year:   ----";

    if (rtc_ok) {
        (void)snprintf(day, sizeof day, "Day:    %02u", (unsigned)rtc_date.day);
        (void)snprintf(month, sizeof month, "Month:  %02u", (unsigned)rtc_date.month);
        (void)snprintf(year, sizeof year, "Year:   %04u", (unsigned)rtc_date.year);
    } else {
        ssd1306_text(8, 53, "RTC not valid", &Font12);
    }
    ssd1306_text(8, 18, day, &Font12);
    ssd1306_text(8, 30, month, &Font12);
    ssd1306_text(8, 42, year, &Font12);
}

// Con datos: frecuencia, Vpp y forma de onda de cada señal. Sin datos: configuración y estado
static void draw_capture(void)
{
    static const char *const names[] = { "IDLE", "CAPTURING", "READY", "ERROR" };
    char text[TEXT_BUF_SIZE];

    if (adc_acq_state() == ADC_ACQ_READY) {
        draw_signal(ADC_SIGNAL_PA4, SIGNAL_ROW_Y);
        draw_signal(ADC_SIGNAL_PA1, SIGNAL_ROW_Y + SIGNAL_ROW_H);
        return;
    }
    (void)snprintf(text, sizeof text, "Fs: %lu Hz", (unsigned long)(adc_acq_get_fs_chz() / 100U));
    ssd1306_text(0, 20, text, &Font12);
    ssd1306_text(0, 34, "CH: 4,1", &Font12); // ADC1_IN4 (PA4) y ADC1_IN1 (PA1)
    (void)snprintf(text, sizeof text, "Status: %s", names[adc_acq_state()]);
    ssd1306_text(0, 48, text, &Font12);
}

// Una franja: nombre del pin, frecuencia, voltaje pico a pico y gráfica
static void draw_signal(uint8_t signal, int y)
{
    const adc_signal_t *info = adc_analysis_result(signal);
    char text[TEXT_BUF_SIZE];
    uint32_t vpp_mv = (((uint32_t)info->max - info->min) * VREF_MV) / ADC_MAX_COUNT;

    ssd1306_text(0, y, (signal == ADC_SIGNAL_PA4) ? "PA4" : "PA1", &Font8);
    if (info->freq_chz != 0U) {
        (void)snprintf(text, sizeof text, "%lu Hz",
                       (unsigned long)((info->freq_chz + 50U) / 100U)); // Redondeo a 1 Hz
    } else {
        (void)snprintf(text, sizeof text, "-- Hz");
    }
    ssd1306_text(0, y + TEXT_LINE_H, text, &Font8);
    (void)snprintf(text, sizeof text, "%lu.%02luVpp", (unsigned long)(vpp_mv / 1000U),
                   (unsigned long)((vpp_mv % 1000U) / 10U));
    ssd1306_text(0, y + (2 * TEXT_LINE_H), text, &Font8);
    draw_plot(signal, y + 1);
}

/*
 * Escala vertical fija de 0 a 3,3 V: se ven la amplitud y el offset reales.
 * Cada columna toma la señal interpolada y se une con la anterior por un tramo vertical.
 */
static void draw_plot(uint8_t signal, int y)
{
    const adc_signal_t *info = adc_analysis_result(signal);
    int previous = plot_y(y, adc_analysis_value(signal, info->view_start_q8));

    for (int x = 0; x < PLOT_WIDTH; x += PLOT_DASH) {
        ssd1306_pixel(PLOT_X + x, y + (PLOT_HEIGHT / 2)); // Referencia: 1,65 V
    }
    for (int x = 0; x < PLOT_WIDTH; x++) {
        uint32_t pos = info->view_start_q8
                       + ((info->view_span_q8 * (uint32_t)x) / (uint32_t)(PLOT_WIDTH - 1));
        int current = plot_y(y, adc_analysis_value(signal, pos));
        int upper = (current < previous) ? current : previous;
        int lower = (current < previous) ? previous : current;

        ssd1306_fill_rect(PLOT_X + x, upper, 1, (lower - upper) + 1);
        previous = current;
    }
}

// 0 cuentas -> fila inferior; 4095 -> fila superior (en pantalla y crece hacia abajo)
static int plot_y(int top, uint16_t value)
{
    return top + (PLOT_HEIGHT - 1) - (int)(((uint32_t)value * (PLOT_HEIGHT - 1)) / ADC_MAX_COUNT);
}

// Las barras muestran la intensidad configurada, no el duty instantáneo de la respiración
static void draw_rgb(void)
{
    static const char *const modes[NUM_RGB_MODES] = { "OFF", "BREATH", "STATIC" };
    static const char labels[3] = { 'R', 'G', 'B' };
    const rgb_config_t *rgb = rgb_led_config();
    const uint8_t levels[3] = { rgb->red, rgb->green, rgb->blue };
    char text[TEXT_BUF_SIZE];

    for (int i = 0; i < 3; i++) {
        int y = 16 + (i * 9); // La fuente deja filas vacías: los renglones no se tocan
        (void)snprintf(text, sizeof text, "%c:%3u%%", labels[i], (unsigned)levels[i]);
        ssd1306_text(0, y, text, &Font12);
        draw_bar(RGB_BAR_X, y + 1, RGB_BAR_WIDTH, levels[i], RGB_LEVEL_MAX);
    }
    (void)snprintf(text, sizeof text, "Period: %u.%u s", (unsigned)(rgb->period_ms / 1000U),
                   (unsigned)((rgb->period_ms % 1000U) / 100U));
    ssd1306_text(0, 43, text, &Font12);
    (void)snprintf(text, sizeof text, "Mode: %s", modes[rgb->mode]);
    ssd1306_text(0, 53, text, &Font12);
}

// Barra horizontal de 7 píxeles de alto: el relleno es proporcional a value / max
static void draw_bar(int x, int y, int width, uint32_t value, uint32_t max)
{
    int filled = (int)((value * (uint32_t)width) / max);

    ssd1306_hline(x, y + 6, width); // Línea base: marca el recorrido total
    ssd1306_fill_rect(x, y + 1, filled, 5);
}
