// Core/common/display_ui.h — las cuatro pantallas de la OLED
#ifndef DISPLAY_UI_H
#define DISPLAY_UI_H

#include <stdbool.h>

#define UI_REFRESH_MS     100U // 10 redibujos por segundo
#define UI_RETRY_MS      2000U // Reintento si la OLED no responde

typedef enum {
    PAGE_JOYSTICK, // Pantalla inicial
    PAGE_DATE,
    PAGE_CAPTURE,
    PAGE_RGB,
    NUM_PAGES
} display_page_t;

void display_ui_init(void); // Inicializa la OLED; si no está, se reintenta después

bool display_ui_due(void); // Para get_next_event(): toca actualizar (no modifica nada)

// Acciones de los estados de la FSM
void display_ui_read_rtc(void); // Lee el DS1307 y guarda fecha y hora
void display_ui_draw(void); // Redibuja la pantalla actual en el framebuffer

void display_ui_next_page(void);
void display_ui_show_page(display_page_t new_page);
display_page_t display_ui_page(void);

#endif // DISPLAY_UI_H
