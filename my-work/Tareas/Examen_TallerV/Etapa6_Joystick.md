# Etapa 6: joystick y pulsador

Fecha: 2026-12-04. Estado: compila en Debug y Release sin warnings; la lógica se probó en el PC con una HAL simulada. **No probado en la tarjeta** (la lectura del joystick de la Etapa 2 sí se había probado, antes de cruzar los cables).

## 1. Conexión

| Joystick | Conexión |
|---|---|
| +5V | **3.3 V** |
| GND | GND |
| VRX | PA4 (eje vertical en pantalla) y 100 nF a GND |
| VRY | PA1 (eje horizontal en pantalla) y 100 nF a GND |
| SW | PA0 (pull-up interno, sin componentes) |

Por la orientación del montaje, el eje horizontal del joystick es el pin VRY. El cableado es recto y el intercambio se hace en `joystick.c` (`read_axes`), controlado por `JOY_SWAP_AXES` en `joystick.h`. La captura no cambia: señal 1 = PA4, señal 2 = PA1.

## 2. Archivos

| Archivo | Cambio |
|---|---|
| `common/joystick.c/.h` | Nuevo: calibración, zona muerta, posición |
| `common/button.c/.h` | Nuevo: PA0, EXTI0, TIM10 one-pulse |
| `common/cmd_joy.c/.h` | Nuevo: `joy status`, `joy cal` |
| `common/adc_acq.c/.h` | Modo joystick (DMA circular) y transición con la captura |
| `common/commands.c`, `cmd_parser.c/.h` | `adc mode <joystick\|capture>`, comando `joy` |
| `app/app.c`, `Src/stm32f4xx_it.c` | Tres estados, `EXTI0_IRQHandler`, `TIM1_UP_TIM10_IRQHandler` |

## 3. Un ADC, dos usos

| | Modo joystick | Captura |
|---|---|---|
| TIM2 ARR | 999999 (100 Hz) | `100 MHz / Fs - 1` |
| DMA2 Stream0 | circular, 2 datos | normal, 1024 datos |
| `ADC1->CR2 DDS` | 1 | 0 |
| Interrupción TC/HT | deshabilitada | TC |
| Buffer | `joy_dma_buf` | `adc_dma_buf` -> `adc_pa4`, `adc_pa1` |

Transición: parar TIM2 -> `HAL_ADC_Stop_DMA` -> modo DMA y DDS -> `HAL_ADC_Start_DMA` -> ARR -> arrancar TIM2. Canales y ranks no cambian. Al terminar (o fallar) una captura se vuelve al modo elegido.

- `adc mode joystick` (por defecto): lectura continua entre capturas.
- `adc mode capture`: ADC en reposo entre capturas; la pantalla muestra `PAUSED`.

Corrección incluida: si el DMA ya completó las 1024 transferencias, un error posterior no invalida la captura (ahora el lazo puede tardar unos 12 ms en atenderla).

## 4. Posición

```
lado positivo: n = (raw - centro) * 1000 / (max - centro)
lado negativo: n = (raw - centro) * 1000 / (centro - min)
|n| <= 60  -> 0                         (zona muerta, 6 %)
|n| >  60  -> (|n| - 60) * 1000 / 940   (sin salto al salir)

punto_x = 104 + x * 21 / 1000
punto_y =  40 - y * 21 / 1000           (en pantalla y crece hacia abajo)
```

X1 e Y1 muestran la lectura cruda; la zona muerta solo afecta al punto y a las barras.

Calibración: constantes en `joystick.h`. Los centros iniciales (X 2064, Y 2159) salen de la medición del 2026-12-03 intercambiada por el cruce de cables: **hay que verificarlos**. `joy cal` toma la posición actual como centro hasta el siguiente reset; para dejarlo fijo, copiar el valor a `JOY_X_CENTER` / `JOY_Y_CENTER`.

## 5. Debounce

```
TIM10: 100 MHz / 10000 = 10 kHz; ARR 300 - 1 -> 30 ms, one-pulse (CR1.OPM)

PA0  ‾‾‾|_|‾|_|________________|‾|_|‾‾‾‾‾‾‾‾‾‾
EXTI0    ^ primer flanco: enmascarar y abrir ventana
              |30 ms| ¿bajo? sí -> cambia de pantalla
                      |30|30|30| ... sigue presionado: no pasa nada
                                   alto 2 ventanas seguidas -> desenmascarar EXTI0
```

| Estado | Evento | Acción |
|---|---|---|
| `STATE_DEBOUNCE_START` | `EV_BUTTON_EDGE` | `EXTI->IMR` bit 0 = 0, arrancar TIM10 |
| `STATE_DEBOUNCE_CHECK` | `EV_DEBOUNCE_DONE` | Validar pulsación o liberación |
| `STATE_NEXT_PAGE` | condicional | `display_ui_next_page()` |

Las ISR solo suben `button_flag` y `debounce_flag`. Prioridad NVIC 4 para EXTI0 y TIM10.

## 6. Prueba en la tarjeta

| Prueba | Esperado | Resultado |
|---|---|---|
| `joy status` en reposo | x1 e y1 cerca del centro, pos 0/0 | |
| Derecha / izquierda | X1 cerca de 4095 / 0; punto a la derecha / izquierda | |
| Arriba / abajo | Y1 cerca de 4095 / 0; punto arriba / abajo | |
| Soltar | Punto al centro, barras vacías | |
| Pulsar 20 veces | Exactamente 20 cambios, orden JOYSTICK, DATE, CAPTURE, RGB | |
| Mantener 5 s y soltar | Un solo cambio | |
| `adc mode capture` | `PAUSED` en el recuadro | |
| `adc capture`, `adc read`, volver a JOYSTICK | CSV válido y el punto vuelve a moverse | |
| Mover el joystick durante `adc read` | El CSV no cambia | |
| Depurador, modo joystick | `TIM2->ARR = 999999`, `DMA2_Stream0->CR CIRC = 1`, `ADC1->CR2 DDS = 1` | |

Antes de la prueba con generador: `adc mode capture`, retirar el joystick y los capacitores de PA4/PA1 y seguir la sección 12.2 del contexto.

## 7. Preguntas para la sustentación

1. ¿Por qué el DMA del joystick es circular y el de la captura normal? ¿Qué papel tiene DDS?
2. ¿Por qué se enmascara EXTI0 en vez de deshabilitar todas las interrupciones?
3. ¿Qué pasaría si al soltar el botón se desenmascarara EXTI0 sin esperar las dos ventanas?
