// Core/common/display_ui.h — las cuatro pantallas de la OLED

/* -
 * Define las cuatro pantallas de la interfaz, el intervalo de refresco y el de
 * reintento. Declara las funciones para seleccionar una pantalla, leer el RTC y preparar
 * el dibujo.
 */

#ifndef DISPLAY_UI_H // Guarda de inclusión
#define DISPLAY_UI_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool

#define UI_REFRESH_MS     100U // 10 redibujos por segundo
#define UI_RETRY_MS      2000U // Reintento si la OLED no responde

typedef enum { // Pantallas disponibles
    PAGE_JOYSTICK, // Pantalla inicial
    PAGE_DATE, // Fecha
    PAGE_CAPTURE, // Captura ADC
    PAGE_RGB, // LED RGB
    NUM_PAGES // Cantidad de pantallas
} display_page_t; // Nombre del tipo

void display_ui_init(void); // Inicializa la OLED; si no está, se reintenta después

bool display_ui_due(void); // Para get_next_event(): toca actualizar (no modifica nada)

// Acciones de los estados de la FSM
void display_ui_read_rtc(void); // Lee el DS1307 y guarda fecha y hora
void display_ui_draw(void); // Redibuja la pantalla actual en el framebuffer

void display_ui_next_page(void); // Pasa a la siguiente pantalla
void display_ui_show_page(display_page_t new_page); // Muestra una pantalla específica
display_page_t display_ui_page(void); // Pantalla actual

#endif // Fin de la guarda de inclusión
