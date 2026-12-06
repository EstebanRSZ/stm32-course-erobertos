// Core/common/ssd1306.h — OLED SSD1306 de 128x64 por I2C, con framebuffer y envío por páginas
#ifndef SSD1306_H
#define SSD1306_H

#include <stdbool.h>
#include <stdint.h>
#include "fonts.h" // sFONT, Font12 y Font8 (paquete STM32Cube F4, ver fonts_LICENSE.txt)

#define SSD1306_WIDTH   128
#define SSD1306_HEIGHT   64
#define SSD1306_PAGES     8 // Cada página son 8 filas; un byte = 8 píxeles verticales
#define SSD1306_ADDRESS      0x3CU // Dirección de 7 bits habitual
#define SSD1306_ADDRESS_ALT  0x3DU // Con SA0 en alto

bool ssd1306_init(void); // Busca el display (0x3C o 0x3D) y lo configura
bool ssd1306_online(void); // false si no se encontró o falló una transferencia

// Dibujo: solo modifican la RAM del STM32. Lo que cae fuera de la pantalla se recorta
void ssd1306_clear(void);
void ssd1306_pixel(int x, int y);
void ssd1306_hline(int x, int y, int width);
void ssd1306_rect(int x, int y, int width, int height); // Solo el borde
void ssd1306_fill_rect(int x, int y, int width, int height);
void ssd1306_text(int x, int y, const char *text, const sFONT *font);

void ssd1306_commit(void); // Marca como pendientes las páginas que cambiaron
bool ssd1306_flush_pending(void); // Hay páginas por enviar
void ssd1306_flush_step(void); // Envía UNA página (unos 12 ms a 100 kHz)

#endif // SSD1306_H
