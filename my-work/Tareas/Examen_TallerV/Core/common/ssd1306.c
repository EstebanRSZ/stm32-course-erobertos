// Core/common/ssd1306.c — framebuffer de 1024 bytes; solo se envían las páginas que cambian
#include <string.h> // memset(), memcmp() y memcpy()
#include "ssd1306.h"
#include "i2c_bus.h"

#define CONTROL_COMMAND  0x00U // Byte de control: lo que sigue son comandos (D/C# = 0)
#define CONTROL_DATA     0x40U // Byte de control: lo que sigue va a la GDDRAM (D/C# = 1)
#define CMD_PAGE_START   0xB0U // + número de página
#define CMD_COLUMN_LOW   0x00U // Columna inicial 0, nibble bajo
#define CMD_COLUMN_HIGH  0x10U // Columna inicial 0, nibble alto
#define FONT_FIRST_CHAR  ' ' // Las tablas van de ' ' a '~'
#define FONT_LAST_CHAR   '~'
#define ALL_PAGES_DIRTY  0xFFU

static uint8_t frame[SSD1306_PAGES][SSD1306_WIDTH]; // Lo que se está dibujando
static uint8_t shown[SSD1306_PAGES][SSD1306_WIDTH]; // Lo que ya tiene el display
static uint8_t address = SSD1306_ADDRESS;
static uint8_t dirty = 0U; // Bit n: la página n está por enviar
static uint8_t next_page = 0U; // Turno rotativo para no postergar ninguna página
static bool online = false;

// Secuencia de arranque del datasheet para un panel de 128x64 con charge pump interno
static const uint8_t init_sequence[] = {
    0xAE,       // Display apagado
    0xD5, 0x80, // Reloj del oscilador interno
    0xA8, 0x3F, // Multiplex: 64 filas
    0xD3, 0x00, // Sin desplazamiento vertical
    0x40,       // Línea inicial 0
    0x8D, 0x14, // Charge pump activado (el módulo solo recibe 3.3 V)
    0x20, 0x02, // Direccionamiento por páginas
    0xA1,       // Columnas invertidas (orientación del módulo)
    0xC8,       // Filas invertidas
    0xDA, 0x12, // Cableado de los COM para 128x64
    0x81, 0xCF, // Contraste
    0xD9, 0xF1, // Precarga
    0xDB, 0x40, // Nivel VCOMH
    0xA4,       // Mostrar el contenido de la GDDRAM
    0xA6,       // Sin invertir
    0x2E,       // Sin scroll
    0xAF        // Display encendido
};

static bool send_page(uint8_t page);

bool ssd1306_init(void)
{
    online = false;
    if (i2c_bus_probe(SSD1306_ADDRESS)) {
        address = SSD1306_ADDRESS;
    } else if (i2c_bus_probe(SSD1306_ADDRESS_ALT)) {
        address = SSD1306_ADDRESS_ALT;
    } else {
        return false;
    }
    if (!i2c_bus_write(address, CONTROL_COMMAND, init_sequence, sizeof init_sequence)) {
        return false;
    }
    online = true;
    dirty = ALL_PAGES_DIRTY; // La GDDRAM arranca con basura: hay que escribirla toda
    return true;
}

bool ssd1306_online(void)
{
    return online;
}

void ssd1306_clear(void)
{
    memset(frame, 0, sizeof frame);
}

// Página = y / 8; bit dentro del byte = y % 8
void ssd1306_pixel(int x, int y)
{
    if ((x < 0) || (x >= SSD1306_WIDTH) || (y < 0) || (y >= SSD1306_HEIGHT)) {
        return;
    }
    frame[y / 8][x] |= (uint8_t)(1U << (y % 8));
}

void ssd1306_hline(int x, int y, int width)
{
    ssd1306_fill_rect(x, y, width, 1);
}

void ssd1306_rect(int x, int y, int width, int height)
{
    ssd1306_fill_rect(x, y, width, 1);
    ssd1306_fill_rect(x, y + height - 1, width, 1);
    ssd1306_fill_rect(x, y, 1, height);
    ssd1306_fill_rect(x + width - 1, y, 1, height);
}

void ssd1306_fill_rect(int x, int y, int width, int height)
{
    for (int row = 0; (row < height) && (row < SSD1306_HEIGHT); row++) {
        for (int col = 0; (col < width) && (col < SSD1306_WIDTH); col++) {
            ssd1306_pixel(x + col, y + row);
        }
    }
}

// Fuentes de ancho <= 8: un byte por fila, con el píxel izquierdo en el bit 7
void ssd1306_text(int x, int y, const char *text, const sFONT *font)
{
    for (int i = 0; (text[i] != '\0') && (x < SSD1306_WIDTH); i++) {
        char c = text[i];
        if ((c < FONT_FIRST_CHAR) || (c > FONT_LAST_CHAR)) {
            c = '?';
        }
        const uint8_t *glyph = &font->table[(size_t)(c - FONT_FIRST_CHAR) * font->Height];
        for (int row = 0; row < (int)font->Height; row++) {
            for (int col = 0; col < (int)font->Width; col++) {
                if ((glyph[row] & (0x80U >> col)) != 0U) {
                    ssd1306_pixel(x + col, y + row);
                }
            }
        }
        x += (int)font->Width;
    }
}

void ssd1306_commit(void)
{
    for (uint8_t page = 0U; page < SSD1306_PAGES; page++) {
        if (memcmp(frame[page], shown[page], SSD1306_WIDTH) != 0) {
            dirty |= (uint8_t)(1U << page);
        }
    }
}

bool ssd1306_flush_pending(void)
{
    return online && (dirty != 0U);
}

void ssd1306_flush_step(void)
{
    if (!ssd1306_flush_pending()) {
        return;
    }
    for (uint8_t i = 0U; i < SSD1306_PAGES; i++) {
        uint8_t page = (uint8_t)((next_page + i) % SSD1306_PAGES);
        if ((dirty & (1U << page)) != 0U) {
            if (send_page(page)) {
                dirty &= (uint8_t)~(1U << page);
                next_page = (uint8_t)((page + 1U) % SSD1306_PAGES);
            } else {
                online = false; // display_ui reintenta ssd1306_init() más tarde
            }
            return;
        }
    }
}

// ---- Funciones privadas ------------------------------------------------

static bool send_page(uint8_t page)
{
    const uint8_t position[] = { (uint8_t)(CMD_PAGE_START + page), CMD_COLUMN_LOW, CMD_COLUMN_HIGH };

    if (!i2c_bus_write(address, CONTROL_COMMAND, position, sizeof position)) {
        return false;
    }
    // Se copia primero: 'shown' queda igual a lo que realmente se transmite
    memcpy(shown[page], frame[page], SSD1306_WIDTH);
    return i2c_bus_write(address, CONTROL_DATA, shown[page], SSD1306_WIDTH);
}
