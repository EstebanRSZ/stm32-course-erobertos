# Etapa 5: pantalla OLED SSD1306

Fecha: 2026-12-04. Estado: compila en Debug y Release sin warnings; el dibujo y el envío se probaron en el PC con una OLED simulada. **No probado en la tarjeta.**

## 1. Conexión

| OLED | Conexión |
|---|---|
| VCC | 3.3 V |
| GND | GND |
| SCL | PB8 |
| SDA | PB9 |

Comparte el bus con el RTC. Ver la advertencia de alimentación del DS1307 en `Etapa3_I2C_RTC.md` antes de unir los dos módulos: las pull-ups del bus deben ir a 3.3 V.

## 2. Archivos

| Archivo | Cambio |
|---|---|
| `common/ssd1306.c/.h` | Nuevo: inicialización, framebuffer, dibujo, envío por páginas |
| `common/display_ui.c/.h` | Nuevo: encabezado y las cuatro pantallas |
| `common/font12.c`, `fonts.h`, `fonts_LICENSE.txt` | Copiados sin cambios de `STM32Cube_FW_F4_V1.28.0/Utilities/Fonts` (STMicroelectronics, BSD-3-Clause) |
| `common/i2c_bus.c/.h` | `i2c_bus_probe()`; el timeout de escritura crece con la longitud |
| `common/uart_link.c` | Bloques de recepción de 32 a 128 bytes |
| `common/commands.c` | `adc capture` muestra la pantalla CAPTURE |
| `app/app.c` | Estados `STATE_RTC_READ`, `STATE_DRAW`, `STATE_OLED_PAGE` |

## 3. Framebuffer y páginas

```
128 x 64 píxeles / 8 = 1024 bytes
página n = filas 8n .. 8n+7          bit 0 = fila superior
píxel (x, y): frame[y / 8][x] |= 1 << (y % 8)

        x=0 ........ 127
página 0  [byte][byte]...   \ zona amarilla (encabezado)
página 1                    /
página 2..7                   zona azul (contenido)
```

Cada transferencia I2C empieza con un byte de control: `0x00` = comandos, `0x40` = datos. Para escribir una página se envían `0xB0+n, 0x00, 0x10` (página y columna 0) y luego 128 datos.

## 4. Tiempos

```
1 byte I2C = 9 bits; a 100 kHz = 90 us
1 página   = (5 + 130) bytes x 90 us = unos 12 ms
8 páginas  = unos 98 ms
```

- El bus se queda en **100 kHz** porque el DS1307 no admite 400 kHz. (`Etapa0_Analisis.md` decía que ambos chips lo admitían: era un error.)
- Se guarda una copia de lo ya enviado (`shown`) y solo se transmiten las páginas que cambiaron. Con la pantalla quieta solo cambia el reloj, una vez por segundo.
- Se envía **una página por pasada** de la FSM, con la prioridad más baja. Un evento espera como máximo unos 12 ms.
- En esos 12 ms a 115200 baudios pueden llegar unos 138 bytes: por eso los dos bloques de RX pasaron a 128 bytes.
- El blink sigue marcado por TIM11; al conmutar en la FSM puede atrasarse hasta unos 12 ms.
- El ADC, el RGB y la UART TX van por DMA y no se detienen.

## 5. FSM

```
cada 100 ms (HAL_GetTick)
IDLE --EV_UI_TICK--> RTC_READ --> DRAW --> IDLE
IDLE --EV_OLED_PAGE (hay páginas pendientes)--> OLED_PAGE --> IDLE
```

`display_ui_draw()` solo escribe en RAM y marca las páginas distintas. `ssd1306_flush_step()` es lo único que usa el bus para la pantalla.

## 6. Pantallas

Encabezado: hora `HH:MM:SS` (`--:--:--` si el RTC no responde o no es válido), título y línea en la fila 15.

| Pantalla | Contenido |
|---|---|
| JOYSTICK | X1, Y1, barras Lvl X y Lvl Y, recuadro con punto (Etapa 6) |
| DATE | Day, Month, Year leídos del RTC; `RTC not valid` si no hay dato |
| CAPTURE (sin datos) | Fs configurada, CH 4,1, Status IDLE/CAPTURING/ERROR |
| CAPTURE (con datos) | Fs de los datos en el encabezado; por canal: frecuencia, Vpp y gráfica (sección 6.1) |
| RGB | Intensidades **configuradas** (no el duty instantáneo), barras, periodo y modo |

### 6.1 Gráfica y frecuencia (2026-12-05)

- `adc_analysis.c` corre en `STATE_CAPTURE_ANALYZE`, después de separar las señales.
- Frecuencia: cruces ascendentes del nivel medio, con histéresis de Vpp/8 e interpolación entre muestras: `f = Fs * (cruces - 1) / distancia`. Con menos de 100 mVpp o menos de 2 cruces muestra `-- Hz`.
- Gráfica: 3 periodos desde un cruce ascendente, escala fija 0..3,3 V, línea punteada en 1,65 V. Cada canal se sincroniza por separado: la gráfica no muestra el desfase entre PA4 y PA1.
- Fuente `font8.c`, copiada sin cambios del mismo paquete que `font12.c`.
- La pantalla CAPTURE aparece con `adc mode capture`, `adc capture` y `adc read`; `adc mode joystick` vuelve a JOYSTICK.
- En el PC (señales simuladas de 800 a 3000 Hz, Fs 6 a 100 kHz, con ruido) el error máximo fue 0,06 %, sin contar 3000 Hz a Fs 6000 Hz: es exactamente Nyquist y no se puede medir.

## 7. Fallos

- Si la OLED no está, se busca en 0x3C y 0x3D cada 2 s; el resto del sistema sigue.
- Si el RTC no responde, se reintenta cada 2 s en vez de cada 100 ms.
- Sin nada conectado al bus (sin pull-ups) cada intento puede bloquear algunas decenas de ms.

## 8. Prueba en la tarjeta

| Prueba | Esperado | Resultado |
|---|---|---|
| `i2c scan` | `0x3C` (o `0x3D`) y `0x68` | |
| Reset | Pantalla JOYSTICK, sin píxeles basura | |
| Orientación | Texto derecho, encabezado en la zona amarilla | |
| `rtc settime ...` | El encabezado cambia y avanza cada segundo | |
| Pantalla DATE | Coincide con `rtc getdate` | |
| `adc capture` | Salta a CAPTURE y muestra READY | |
| `adc fs 50000` | CAPTURE muestra 50000 Hz | |
| `rgb color 100 40 75`, `rgb period 3000` | Pantalla RGB actualizada; la respiración no se altera | |
| Desconectar y reconectar la OLED | Vuelve en unos 2 s | |
| `help` mientras se actualiza | Lista completa, sin pérdidas | |
| SCL en el osciloscopio | 100 kHz; flancos de subida < 1 us | |

Si el texto sale invertido, cambiar `0xA1`/`0xC8` por `0xA0`/`0xC0` en `init_sequence`.

## 9. Preguntas para la sustentación

1. ¿Por qué no se envían los 1024 bytes de una sola vez?
2. ¿Qué byte y qué bit del framebuffer corresponden al píxel (10, 20)?
3. ¿Por qué hay que escribir las 8 páginas al arrancar aunque la pantalla esté "vacía"?
