// Core/common/i2c_bus.c — I2C1 a 100 kHz con timeouts acotados
#include "i2c_bus.h"
#include "system.h" // Error_Handler()

#define I2C_PORT            GPIOB
#define I2C_SCL_PIN         GPIO_PIN_8
#define I2C_SDA_PIN         GPIO_PIN_9
#define I2C_CLOCK_HZ        100000U // Standard Mode
#define I2C_RECOVERY_PULSES 9U // 8 bits + ACK: suficiente para que el esclavo suelte SDA
#define I2C_PROBE_TIMEOUT_MS 2U // Por dirección durante la búsqueda

I2C_HandleTypeDef hi2c1;

static void i2c1_init(void);
static void i2c1_release_bus(void);
static void i2c1_reset(void);

void i2c_bus_init(void)
{
    i2c1_release_bus();
    i2c1_init();
}

bool i2c_bus_read(uint8_t address, uint8_t reg, uint8_t *data, uint16_t length)
{
    // START, dirección+W, registro, START repetido, dirección+R, datos, STOP
    if (HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(address << 1), reg, I2C_MEMADD_SIZE_8BIT,
                         data, length, I2C_BUS_TIMEOUT_MS) == HAL_OK) {
        return true;
    }
    i2c1_reset(); // Deja el periférico limpio para el siguiente intento
    return false;
}

bool i2c_bus_write(uint8_t address, uint8_t reg, const uint8_t *data, uint16_t length)
{
    // Una página de la OLED (128 bytes) tarda unos 12 ms: el timeout crece con la longitud
    uint32_t timeout = I2C_BUS_TIMEOUT_MS + ((uint32_t)length / I2C_BUS_BYTES_PER_MS);

    // La HAL no declara const el buffer, pero al transmitir solo lo lee
    if (HAL_I2C_Mem_Write(&hi2c1, (uint16_t)(address << 1), reg, I2C_MEMADD_SIZE_8BIT,
                          (uint8_t *)data, length, timeout) == HAL_OK) {
        return true;
    }
    i2c1_reset();
    return false;
}

bool i2c_bus_probe(uint8_t address)
{
    HAL_StatusTypeDef status = HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(address << 1),
                                                     1U, I2C_PROBE_TIMEOUT_MS);
    if (status == HAL_BUSY) {
        i2c1_reset();
    }
    return status == HAL_OK;
}

int i2c_bus_scan(uint8_t *found, uint8_t max_found)
{
    uint8_t count = 0U;

    for (uint8_t addr = I2C_BUS_FIRST_ADDR; addr <= I2C_BUS_LAST_ADDR; addr++) {
        HAL_StatusTypeDef status = HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1),
                                                         1U, I2C_PROBE_TIMEOUT_MS);
        if (status == HAL_BUSY) { // Líneas tomadas: seguir tardaría 25 ms por dirección
            i2c1_reset();
            return -1;
        }
        if ((status == HAL_OK) && (count < max_found)) {
            found[count] = addr;
            count++;
        }
    }
    return (int)count;
}

// ---- Callbacks de la HAL ------------------------------------------------

// Relojes y pines de I2C1; la llama HAL_I2C_Init()
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
    GPIO_InitTypeDef gpio = {0};

    if (hi2c->Instance != I2C1) {
        return;
    }
    __HAL_RCC_GPIOB_CLK_ENABLE(); // RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN
    gpio.Pin = I2C_SCL_PIN | I2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_AF_OD; // Open-drain: el bus solo se baja; lo suben las pull-up
    gpio.Pull = GPIO_NOPULL; // Las pull-up están en los módulos
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(I2C_PORT, &gpio);
    __HAL_RCC_I2C1_CLK_ENABLE(); // RCC->APB1ENR |= RCC_APB1ENR_I2C1EN
}

// ---- Funciones privadas ------------------------------------------------

static void i2c1_init(void)
{
    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = I2C_CLOCK_HZ; // La HAL calcula CCR y TRISE con PCLK1 = 50 MHz
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2; // Solo aplica en Fast Mode
    hi2c1.Init.OwnAddress1 = 0U; // El STM32 es el único maestro
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0U;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        Error_Handler();
    }
}

/*
 * Si el STM32 se reinicia en mitad de una lectura, el esclavo puede quedarse con
 * SDA en bajo esperando más pulsos. Se le entregan pulsos de SCL por GPIO hasta
 * que la suelte. Con el bus libre (SDA en alto) no hace nada.
 */
static void i2c1_release_bus(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN | I2C_SDA_PIN, GPIO_PIN_SET); // Open-drain: soltar
    gpio.Pin = I2C_SCL_PIN | I2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(I2C_PORT, &gpio);

    for (uint8_t i = 0U; (i < I2C_RECOVERY_PULSES) &&
                         (HAL_GPIO_ReadPin(I2C_PORT, I2C_SDA_PIN) == GPIO_PIN_RESET); i++) {
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_RESET);
        HAL_Delay(1U); // Solo corre con el bus fallando, nunca en el camino normal
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
        HAL_Delay(1U);
    }
}

// Reinicia el periférico (borra un BUSY pegado) después de un error
static void i2c1_reset(void)
{
    (void)HAL_I2C_DeInit(&hi2c1);
    __HAL_RCC_I2C1_FORCE_RESET(); // RCC->APB1RSTR: registros de I2C1 a su valor de reset
    __HAL_RCC_I2C1_RELEASE_RESET();
    i2c_bus_init();
}
