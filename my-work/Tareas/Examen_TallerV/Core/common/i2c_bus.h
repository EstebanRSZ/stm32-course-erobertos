// Core/common/i2c_bus.h — I2C1 (PB8/PB9) en polling; lo comparten el RTC y la OLED

/* -
 * Declara las funciones para inicializar el bus, leer o escribir datos y detectar
 * dispositivos. Publica el handle de I2C1, los límites del escaneo y los parámetros de
 * tiempo de espera.
 */

#ifndef I2C_BUS_H // Guarda de inclusión
#define I2C_BUS_H // Marca el archivo como ya incluido

#include <stdbool.h> // Tipo bool
#include <stdint.h> // Tipos enteros de tamaño fijo
#include "stm32f4xx_hal.h" // Tipo I2C_HandleTypeDef

#define I2C_BUS_TIMEOUT_MS  10U // Base; 8 bytes a 100 kHz tardan menos de 1 ms
#define I2C_BUS_BYTES_PER_MS 8U // Holgura extra: a 100 kHz salen unos 11 bytes por ms
#define I2C_BUS_FIRST_ADDR  0x08U // Primera dirección de 7 bits no reservada
#define I2C_BUS_LAST_ADDR   0x77U // Última dirección de 7 bits no reservada

extern I2C_HandleTypeDef hi2c1; // Handle de I2C1

void i2c_bus_init(void); // Libera el bus si quedó tomado y configura I2C1

// 'address' es la dirección de 7 bits; el desplazamiento que pide la HAL se hace aquí
// Lee 'length' bytes desde el registro 'reg' del dispositivo
bool i2c_bus_read(uint8_t address, uint8_t reg, uint8_t *data, uint16_t length);
// Escribe 'length' bytes desde el registro 'reg' del dispositivo
bool i2c_bus_write(uint8_t address, uint8_t reg, const uint8_t *data, uint16_t length);

// true si el dispositivo responde con ACK a su dirección
bool i2c_bus_probe(uint8_t address);

// Escribe en 'found' las direcciones que responden; devuelve cuántas son o -1 si el bus falla
int i2c_bus_scan(uint8_t *found, uint8_t max_found);

#endif // Fin de la guarda de inclusión
