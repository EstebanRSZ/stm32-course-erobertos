# Etapa 3: bus I2C y RTC DS1307

Fecha: 2026-12-04. Estado: compila en Debug y Release sin warnings; el driver y los comandos se probaron en el PC con una HAL simulada. **Pendiente de prueba en la tarjeta.**

## 0. Antes de conectar: alimentación del DS1307

El DS1307 **no está especificado para 3.3 V**: su hoja de datos pide VCC entre 4.5 y 5.5 V. Además, cuando VCC cae por debajo de ~1.25 x VBAT (unos 3.75 V con pila de 3 V) entra en modo de respaldo e **ignora el I2C**. El contexto (sección 8.1) indica 3.3 V: con esa conexión es esperable que no responda.

Conexión propuesta (verificar con la hoja de datos y el módulo físico):

```
5V  Nucleo ──> VCC del módulo RTC
3V3 ──┬── 4.7k ── SCL (PB8)        Pull-ups SOLO hacia 3.3 V
      └── 4.7k ── SDA (PB9)        (o las de la OLED, cuando esté conectada)
GND común
```

- El módulo RTC suele traer pull-ups hacia su VCC. Alimentado a 5 V hay que **retirarlas** (medir con el módulo desconectado la resistencia entre SDA/SCL y VCC).
- 3.3 V es un nivel alto válido para el DS1307 (VIH mínimo 2.2 V).
- Algunos módulos cargan la pila desde VCC: eso solo sirve con pila recargable. Revisar cuál trae.
- Antes de unir al STM32, medir SDA y SCL en reposo: deben estar en 3.3 V.

El contexto (sección 9) pide revisar el bit **OSF**: ese bit es del DS3231, no existe en el DS1307. Su equivalente es **CH** (Clock Halt, registro 0x00 bit 7), que es lo que revisa el driver. Si el módulo físico resultara ser un DS3231, la hora y la fecha usan los mismos registros y dirección, pero habría que cambiar esa verificación.

## 1. Archivos

| Archivo | Contenido |
|---|---|
| `common/i2c_bus.c/.h` | I2C1 en PB8/PB9, lectura, escritura, búsqueda y recuperación del bus |
| `common/ds1307.c/.h` | Registros, BCD, validación de fechas |
| `common/cmd_rtc.c/.h` | Comandos `rtc ...` e `i2c scan` |
| `hal_conf.h`, `CMakeLists.txt` | `HAL_I2C_MODULE_ENABLED` y drivers `hal_i2c`, `hal_i2c_ex` |

## 2. Comandos

| Comando | Respuesta |
|---|---|
| `rtc settime hh:mm:ss` | Escribe la hora (24 h) y arranca el oscilador |
| `rtc gettime` | `time: hh:mm:ss` |
| `rtc setdate yyyy-mm-dd` | Escribe la fecha (2000..2099) |
| `rtc getdate` | `date: yyyy-mm-dd` |
| `rtc status` | CH, formato 12/24 h y registro de control |
| `i2c scan` | Direcciones de 7 bits que responden |

Chip nuevo (CH = 1): primero `rtc setdate`, después `rtc settime`.

## 3. Para entender

**Open-drain.** El pin solo puede llevar la línea a 0; el 1 lo pone la resistencia pull-up. Así dos dispositivos nunca quedan en corto.

**Dirección.** 0x68 es la dirección de 7 bits. La HAL pide `0x68 << 1` (0xD0); el desplazamiento está solo en `i2c_bus.c`.

**Lectura coherente.** `ds1307_read` trae los registros 0x00..0x06 en una sola transferencia; el chip congela una copia en el START.

**BCD.** 0x59 = decenas 5 y unidades 9. `bin = decenas*10 + unidades`; `bcd = (v/10) << 4 | (v%10)`.

**Polling.** El examen no exige IT ni DMA para I2C. Cada comando tarda cerca de 1 ms dentro de `STATE_UART_RX`, con timeout de 10 ms. El arranque no escribe el RTC.

**Reloj.** APB1 = 50 MHz; `HAL_I2C_Init` calcula `CCR` = 250 y `TRISE` = 51 para 100 kHz.

## 4. Pruebas en la tarjeta

| Prueba | Esperado | Resultado |
|---|---|---|
| `i2c scan` | `0x68` (y `0x50` si el módulo trae EEPROM; `0x3C` con la OLED) | |
| `rtc status` con chip nuevo | `oscillator HALTED` | |
| `rtc setdate 2026-12-04`, `rtc settime 12:30:00` | `ok:` | |
| `rtc gettime` dos veces con 10 s | Avanza 10 s | |
| `rtc settime 23:59:55` con fecha 2028-02-28, esperar | Fecha 2028-02-29 | |
| Reset de la Nucleo | Conserva fecha y hora | |
| Quitar USB 1 minuto | Conserva fecha y hora (pila) | |
| `rtc setdate 2026-02-29`, `rtc settime 25:00:00` | `error: value out of range` | |
| Desconectar SDA y `rtc gettime` | Error, y el sistema sigue (PH1 parpadea) | |

## 5. Preguntas para la sustentación

1. ¿Qué pasa en el bus si PB8/PB9 se configuran push-pull?
2. ¿Por qué se leen los siete registros en una sola transferencia?
3. ¿Qué indica el bit CH y quién lo pone en 0 en este programa?
