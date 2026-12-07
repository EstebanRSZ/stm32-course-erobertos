// Core/common/ssd1306.c — framebuffer de 1024 bytes; solo se envían las páginas que cambian

/* -
 * Inicializa la OLED y dibuja píxeles y texto en una imagen en RAM. Compara esa imagen
 * con la que ya envió y transmite por I2C una página pendiente por pasada de la FSM.
 */

#include <string.h> // memset(), memcmp() y memcpy()
#include "ssd1306.h" // Prototipos y constantes
#include "i2c_bus.h" // Escritura por I2C

#define CONTROL_COMMAND  0x00U // Byte de control: lo que sigue son comandos (D/C# = 0)
#define CONTROL_DATA     0x40U // Byte de control: lo que sigue va a la GDDRAM (D/C# = 1)
#define CMD_PAGE_START   0xB0U // + número de página
#define CMD_COLUMN_LOW   0x00U // Columna inicial 0, nibble bajo
#define CMD_COLUMN_HIGH  0x10U // Columna inicial 0, nibble alto
#define FONT_FIRST_CHAR  ' ' // Las tablas van de ' ' a '~'
#define FONT_LAST_CHAR   '~' // Último carácter de las tablas
#define ALL_PAGES_DIRTY  0xFFU // Un bit por página: las 8 pendientes

static uint8_t frame[SSD1306_PAGES][SSD1306_WIDTH]; // Lo que se está dibujando
static uint8_t shown[SSD1306_PAGES][SSD1306_WIDTH]; // Lo que ya tiene el display
static uint8_t address = SSD1306_ADDRESS; // Dirección detectada del display
static uint8_t dirty = 0U; // Bit n: la página n está por enviar
static uint8_t next_page = 0U; // Turno rotativo para no postergar ninguna página
static bool online = false; // true si el display responde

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
}; // Fin de la secuencia de arranque

static bool send_page(uint8_t page); // Envía una página

bool ssd1306_init(void) // Detecta y configura el display
{
    online = false; // Se asume ausente
    if (i2c_bus_probe(SSD1306_ADDRESS)) { // ¿Responde en 0x3C?
        address = SSD1306_ADDRESS; // Usa 0x3C
    } else if (i2c_bus_probe(SSD1306_ADDRESS_ALT)) { // ¿Responde en 0x3D?
        address = SSD1306_ADDRESS_ALT; // Usa 0x3D
    } else { // No hay display
        return false; // Falló
    }
    if (!i2c_bus_write(address, CONTROL_COMMAND, init_sequence, sizeof init_sequence)) { // Envía todos los comandos de arranque
        return false; // Falló
    }
    online = true; // Display disponible
    dirty = ALL_PAGES_DIRTY; // La GDDRAM arranca con basura: hay que escribirla toda
    return true; // Inicializado
}

bool ssd1306_online(void) // Consulta
{
    return online; // Estado del display
}

void ssd1306_clear(void) // Borra el dibujo
{
    memset(frame, 0, sizeof frame); // Pone en cero los 1024 bytes (todo apagado)
}

// Página = y / 8; bit dentro del byte = y % 8
void ssd1306_pixel(int x, int y) // Enciende un píxel del framebuffer
{
    if ((x < 0) || (x >= SSD1306_WIDTH) || (y < 0) || (y >= SSD1306_HEIGHT)) { // ¿Fuera de la pantalla?
        return; // Se ignora
    }
    frame[y / 8][x] |= (uint8_t)(1U << (y % 8)); // Pone en 1 el bit de esa fila, sin tocar los demás
}

void ssd1306_hline(int x, int y, int width) // Línea horizontal
{
    ssd1306_fill_rect(x, y, width, 1); // Rectángulo de 1 píxel de alto
}

void ssd1306_rect(int x, int y, int width, int height) // Borde de un rectángulo
{
    ssd1306_fill_rect(x, y, width, 1); // Lado superior
    ssd1306_fill_rect(x, y + height - 1, width, 1); // Lado inferior
    ssd1306_fill_rect(x, y, 1, height); // Lado izquierdo
    ssd1306_fill_rect(x + width - 1, y, 1, height); // Lado derecho
}

void ssd1306_fill_rect(int x, int y, int width, int height) // Rellena un rectángulo
{
    for (int row = 0; (row < height) && (row < SSD1306_HEIGHT); row++) { // Fila por fila
        for (int col = 0; (col < width) && (col < SSD1306_WIDTH); col++) { // Columna por columna
            ssd1306_pixel(x + col, y + row); // Enciende cada punto
        }
    }
}

// Fuentes de ancho <= 8: un byte por fila, con el píxel izquierdo en el bit 7
void ssd1306_text(int x, int y, const char *text, const sFONT *font) // Dibuja un texto
{
    for (int i = 0; (text[i] != '\0') && (x < SSD1306_WIDTH); i++) { // Carácter por carácter mientras quepa
        char c = text[i]; // Carácter actual
        if ((c < FONT_FIRST_CHAR) || (c > FONT_LAST_CHAR)) { // ¿No está en la fuente?
            c = '?'; // Se muestra '?'
        }
        const uint8_t *glyph = &font->table[(size_t)(c - FONT_FIRST_CHAR) * font->Height]; // Inicio del dibujo de la letra en la tabla de la fuente
        for (int row = 0; row < (int)font->Height; row++) { // Filas de la letra
            for (int col = 0; col < (int)font->Width; col++) { // Columnas de la letra
                if ((glyph[row] & (0x80U >> col)) != 0U) { // ¿El bit de esa columna está en 1?
                    ssd1306_pixel(x + col, y + row); // Enciende el píxel
                }
            }
        }
        x += (int)font->Width; // Avanza al siguiente carácter
    }
}

void ssd1306_commit(void) // Detecta qué páginas cambiaron
{
    for (uint8_t page = 0U; page < SSD1306_PAGES; page++) { // Las 8 páginas
        if (memcmp(frame[page], shown[page], SSD1306_WIDTH) != 0) { // ¿Difiere de lo que ya muestra?
            dirty |= (uint8_t)(1U << page); // Marca su bit como pendiente
        }
    }
}

bool ssd1306_flush_pending(void) // Consulta para la FSM
{
    return online && (dirty != 0U); // Hay display y alguna página pendiente
}

void ssd1306_flush_step(void) // Envía una sola página
{
    if (!ssd1306_flush_pending()) { // ¿Nada que enviar?
        return; // Sale
    }
    for (uint8_t i = 0U; i < SSD1306_PAGES; i++) { // Busca la siguiente pendiente
        uint8_t page = (uint8_t)((next_page + i) % SSD1306_PAGES); // Recorre en círculo desde next_page
        if ((dirty & (1U << page)) != 0U) { // ¿Está pendiente?
            if (send_page(page)) { // La envía
                dirty &= (uint8_t)~(1U << page); // Borra su bit
                next_page = (uint8_t)((page + 1U) % SSD1306_PAGES); // La próxima vez empieza en la siguiente
            } else {
                online = false; // display_ui reintenta ssd1306_init() más tarde
            }
            return; // Solo una por llamada
        }
    }
}

// ---- Funciones privadas ------------------------------------------------

static bool send_page(uint8_t page) // Envía una página al display
{
    const uint8_t position[] = { (uint8_t)(CMD_PAGE_START + page), CMD_COLUMN_LOW, CMD_COLUMN_HIGH }; // Comandos: página y columna 0

    if (!i2c_bus_write(address, CONTROL_COMMAND, position, sizeof position)) { // Posiciona el cursor del display
        return false; // Falló
    }
    // Se copia primero: 'shown' queda igual a lo que realmente se transmite
    memcpy(shown[page], frame[page], SSD1306_WIDTH);
    return i2c_bus_write(address, CONTROL_DATA, shown[page], SSD1306_WIDTH); // Envía los 128 bytes de la página
}
