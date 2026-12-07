// Core/common/i2c_bus.c — I2C1 a 100 kHz con timeouts acotados

/* -
 * Configura I2C1 a 100 kHz para que el RTC y la OLED compartan PB8 y PB9. Lee, escribe y
 * busca dispositivos mediante polling. Si falla una operación, puede reiniciar el
 * periférico e intentar liberar el bus con pulsos en SCL.
 */

#include "i2c_bus.h" // Prototipos de este módulo
#include "system.h" // Error_Handler()

#define I2C_PORT            GPIOB // Puerto B
#define I2C_SCL_PIN         GPIO_PIN_8 // PB8 = reloj I2C
#define I2C_SDA_PIN         GPIO_PIN_9 // PB9 = datos I2C
#define I2C_CLOCK_HZ        100000U // Standard Mode
#define I2C_RECOVERY_PULSES 9U // 8 bits + ACK: suficiente para que el esclavo suelte SDA
#define I2C_PROBE_TIMEOUT_MS 2U // Por dirección durante la búsqueda

I2C_HandleTypeDef hi2c1; // Handle global de I2C1

static void i2c1_init(void); // Configura el periférico
static void i2c1_release_bus(void); // Libera el bus por GPIO
static void i2c1_reset(void); // Reinicia tras un error

void i2c_bus_init(void) // Inicialización del bus
{
    i2c1_release_bus(); // Primero suelta SDA si quedó tomada
    i2c1_init(); // Luego configura I2C1
}

bool i2c_bus_read(uint8_t address, uint8_t reg, uint8_t *data, uint16_t length) // Lectura de registros de un dispositivo
{
    // START, dirección+W, registro, START repetido, dirección+R, datos, STOP
    if (HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(address << 1), reg, I2C_MEMADD_SIZE_8BIT, // La dirección de 7 bits se desplaza: el bit 0 es lectura/escritura
                         data, length, I2C_BUS_TIMEOUT_MS) == HAL_OK) { // Destino, cantidad y tiempo máximo; HAL_OK = éxito
        return true; // Lectura correcta
    }
    i2c1_reset(); // Deja el periférico limpio para el siguiente intento
    return false; // Falló
}

bool i2c_bus_write(uint8_t address, uint8_t reg, const uint8_t *data, uint16_t length) // Escritura de registros de un dispositivo
{
    // Una página de la OLED (128 bytes) tarda unos 12 ms: el timeout crece con la longitud
    uint32_t timeout = I2C_BUS_TIMEOUT_MS + ((uint32_t)length / I2C_BUS_BYTES_PER_MS);

    // La HAL no declara const el buffer, pero al transmitir solo lo lee
    if (HAL_I2C_Mem_Write(&hi2c1, (uint16_t)(address << 1), reg, I2C_MEMADD_SIZE_8BIT, // Envía dirección, registro y datos
                          (uint8_t *)data, length, timeout) == HAL_OK) { // Origen, cantidad y tiempo máximo
        return true; // Escritura correcta
    }
    i2c1_reset(); // Reinicia el periférico
    return false; // Falló
}

bool i2c_bus_probe(uint8_t address) // ¿Hay alguien en esa dirección?
{
    HAL_StatusTypeDef status = HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(address << 1), // Envía la dirección y espera ACK...
                                                     1U, I2C_PROBE_TIMEOUT_MS); // ...con 1 intento
    if (status == HAL_BUSY) { // ¿El bus está trabado?
        i2c1_reset(); // Reinicia
    }
    return status == HAL_OK; // true solo si respondió
}

int i2c_bus_scan(uint8_t *found, uint8_t max_found) // Recorre todas las direcciones
{
    uint8_t count = 0U; // Dispositivos encontrados

    for (uint8_t addr = I2C_BUS_FIRST_ADDR; addr <= I2C_BUS_LAST_ADDR; addr++) { // De 0x08 a 0x77
        HAL_StatusTypeDef status = HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), // Prueba la dirección actual
                                                         1U, I2C_PROBE_TIMEOUT_MS); // 1 intento
        if (status == HAL_BUSY) { // Líneas tomadas: seguir tardaría 25 ms por dirección
            i2c1_reset(); // Reinicia el periférico
            return -1; // -1 = bus con problemas
        }
        if ((status == HAL_OK) && (count < max_found)) { // ¿Respondió y cabe en la lista?
            found[count] = addr; // Guarda la dirección
            count++; // Cuenta
        }
    }
    return (int)count; // Cantidad encontrada
}

// ---- Callbacks de la HAL ------------------------------------------------

// Relojes y pines de I2C1; la llama HAL_I2C_Init()
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    if (hi2c->Instance != I2C1) { // Solo I2C1
        return; // Sale si es otro
    }
    __HAL_RCC_GPIOB_CLK_ENABLE(); // Da reloj al puerto B (RCC->AHB1ENR, bit GPIOBEN)
    gpio.Pin = I2C_SCL_PIN | I2C_SDA_PIN; // SCL y SDA
    gpio.Mode = GPIO_MODE_AF_OD; // Open-drain: el bus solo se baja; lo suben las pull-up
    gpio.Pull = GPIO_NOPULL; // Las pull-up están en los módulos
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH; // Flancos rápidos
    gpio.Alternate = GPIO_AF4_I2C1; // AF4 = I2C1 en PB8/PB9
    HAL_GPIO_Init(I2C_PORT, &gpio); // Aplica la configuración
    __HAL_RCC_I2C1_CLK_ENABLE(); // Da reloj a I2C1 (RCC->APB1ENR, bit I2C1EN)
}

// ---- Funciones privadas ------------------------------------------------

static void i2c1_init(void) // Configura el modo de operación de I2C1
{
    hi2c1.Instance = I2C1; // El handle corresponde a I2C1
    hi2c1.Init.ClockSpeed = I2C_CLOCK_HZ; // La HAL calcula CCR y TRISE con PCLK1 = 50 MHz
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2; // Solo aplica en Fast Mode
    hi2c1.Init.OwnAddress1 = 0U; // El STM32 es el único maestro
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT; // Direcciones de 7 bits
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE; // Sin segunda dirección propia
    hi2c1.Init.OwnAddress2 = 0U; // No se usa
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE; // No responde a la llamada general
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE; // Permite que el esclavo estire el reloj
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) { // Escribe la configuración
        Error_Handler(); // Si falla, se detiene
    }
}

// Si el STM32 se reinicia en mitad de una lectura, el esclavo puede quedarse con
// SDA en bajo esperando más pulsos. Se le entregan pulsos de SCL por GPIO hasta
// que la suelte. Con el bus libre (SDA en alto) no hace nada.
static void i2c1_release_bus(void) // Recuperación del bus
{
    GPIO_InitTypeDef gpio = {0}; // Configuración de los pines

    __HAL_RCC_GPIOB_CLK_ENABLE(); // Da reloj al puerto B
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN | I2C_SDA_PIN, GPIO_PIN_SET); // Open-drain: soltar
    gpio.Pin = I2C_SCL_PIN | I2C_SDA_PIN; // SCL y SDA
    gpio.Mode = GPIO_MODE_OUTPUT_OD; // Salida open-drain manejada por software
    gpio.Pull = GPIO_NOPULL; // Sin pull interno
    gpio.Speed = GPIO_SPEED_FREQ_LOW; // Velocidad baja
    HAL_GPIO_Init(I2C_PORT, &gpio); // Aplica la configuración

    for (uint8_t i = 0U; (i < I2C_RECOVERY_PULSES) && // Máximo 9 pulsos...
                         (HAL_GPIO_ReadPin(I2C_PORT, I2C_SDA_PIN) == GPIO_PIN_RESET); i++) { // ...mientras SDA siga en bajo
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_RESET); // SCL en bajo
        HAL_Delay(1U); // Solo corre con el bus fallando, nunca en el camino normal
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_SET); // SCL en alto: completa un pulso
        HAL_Delay(1U); // Medio periodo de 1 ms
    }
}

// Reinicia el periférico (borra un BUSY pegado) después de un error
static void i2c1_reset(void)
{
    (void)HAL_I2C_DeInit(&hi2c1); // Apaga y desconfigura el periférico
    __HAL_RCC_I2C1_FORCE_RESET(); // Reset por hardware: los registros de I2C1 vuelven a su valor inicial
    __HAL_RCC_I2C1_RELEASE_RESET(); // Suelta el reset
    i2c_bus_init(); // Vuelve a inicializar todo
}
