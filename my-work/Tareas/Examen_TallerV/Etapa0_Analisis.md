# Etapa 0: análisis y plan del Examen Taller V

Fecha: 2026-12-03. Entrega: **lunes 2026-12-07 antes del mediodía**.
Alcance: solo análisis. No se modificó firmware y `Tarea_3/` no se tocó.

> **Corrección (2026-12-03):** por aclaración del profesor, la captura usa los mismos pines del joystick (PA4 y PA1), retirándolo físicamente. Se eliminaron PC0 y PC1. El detalle de la conexión está en la sección 12.2 del documento de contexto.

## 1. Estructura heredada de la Tarea_3

```
Core/
├── Src/main.c            HAL_Init -> SystemClock_Config -> heartbeat_init -> app_init -> while(app_loop)
├── Src/stm32f4xx_it.c    SysTick y TIM2 (las IRQ de UART/DMA están dentro de cada app.c)
├── Inc/stm32f4xx_hal_conf.h
├── common/               system, heartbeat, cmd_parser, commands, pwm, app.h
└── app_0..app_4/app.c    se elige una con -DAPP=<nombre> en CMake
```

- Proyecto VS Code + CMake, HAL escrita a mano. **No existe ningún `.ioc`.**
- La aplicación más completa es `app_4_pingpong`.
- Una copia temporal del proyecto con `APP=pingpong` compiló y enlazó (RAM 5200 B, FLASH 54004 B). No se probó en la tarjeta.

Flujo de recepción que ya existe:

```
PC -> USART2 RX -> DMA1 S5 -> rx_block[A|B] --(IDLE o lleno)--> RxEventCallback: ready=true
app_loop -> line_add_byte -> cmd_parse -> commands_execute -> tx_fill
uart2_flush -> tx_dma_buf -> DMA1 S6 -> USART2 TX -> TxCpltCallback: tx_busy=false
```

Hay dos buffers en cada sentido para que el DMA y el programa nunca usen la misma memoria a la vez.

## 2. Qué se reutiliza

| Archivo | Decisión | Cambio |
|---|---|---|
| `app_4_pingpong/app.c` (UART) | Reutilizar | Extraer a `uart_link.c`. Agregar consulta de espacio libre en TX, porque hoy `uart2_send_bytes` descarta el texto si no cabe |
| `cmd_parser.c/.h` | Reutilizar | Solo cambia la tabla. `CMD_MAX_ARGS = 4` alcanza para `rgb color r g b` |
| `commands.c/.h` | Reutilizar patrón | `switch` + `snprintf` + `strtol` con validación; comandos nuevos |
| `main.c` | Casi igual | Cambia el nombre de la función del blink |
| `system.c` | Modificar | 100 MHz con PLL |
| `heartbeat.c` | Modificar | TIM2 -> TIM11, PA5 -> PH1. El callback solo levanta una bandera |
| `pwm.c` | Base para `rgb_led.c` | PA6 CH1 -> PC6/PC8/PC9 (CH1, CH3, CH4) |
| `stm32f4xx_it.c` | Modificar | Reunir aquí todos los vectores |
| `app_0` a `app_3`, selector `APP`, comandos `echo`, `info`, `blink`, `pwm` | Eliminar | Solo en la copia del examen |
| Debounce | No existe en Tarea_3 | Tomar la lógica one-pulse de Tarea_2 |
| ADC | HAL habilitada, sin uso en las apps revisadas (app_3, app_4, common) | Desarrollar |

## 3. Matriz de cumplimiento

| # | Requisito (puntos) | Estado actual | Falta |
|---|---|---|---|
| 1 | Blink 250 ms con timer (0) | Parcial: TIM2/PA5 | TIM11/PH1 |
| 2 | 100 MHz + MCO1 por comandos (5) | No: HSI 16 MHz | PLL, LSE, `mco.c` |
| 3 | UART DMA con comandos (15) | Base lista | 11 comandos obligatorios |
| 4 | RTC por UART (10) | No | I2C1 + `ds1307.c` |
| 5 | ADC 12 bits, 2 canales, trigger por timer, 2x512 (10) | No | `adc_acq.c`, TIM2, DMA2 |
| 7 | Elemento de salida por comandos (10) | Parcial: 1 PWM | RGB + respiración |
| 8 | Display (10) | No | `ssd1306.c`, `display_ui.c` |
| 9 | Sustentación (40) | | Este documento y los de cada etapa |

El numeral 6 (acelerómetro) no aplica: te corresponde ADC.

### Comandos propuestos (minúsculas, como en Tarea_3)

| Categoría (mínimo) | Comandos |
|---|---|
| General (1) | `help` |
| MCO (2) | `mco source hsi\|lse\|pll`, `mco div 1..5` |
| RTC (4) | `rtc settime hh:mm:ss`, `rtc gettime`, `rtc setdate aaaa-mm-dd`, `rtc getdate` |
| ADC (2) | `adc fs <hz>`, `adc capture`, `adc read`, `adc status` |
| RGB (2) | `rgb color r g b`, `rgb period <ms>`, `rgb status`, `rgb on\|off` |

## 4. Arquitectura propuesta

```
Core/app/app.c      FSM (app_init / app_loop)
Core/common/        system, heartbeat, uart_link, cmd_parser, commands, mco,
                    i2c_bus, ds1307, ssd1306, display_ui, adc_acq, joystick,
                    button, rgb_led
```

Se conserva `app_init()/app_loop()` de la Tarea_3 y dentro de `app_loop()` va la **FSM canónica del curso**. La Tarea_3 no tiene FSM explícita y las reglas del curso la exigen.

| Estado | Evento que lo activa | Acción |
|---|---|---|
| `STATE_IDLE` | | Único que llama `get_next_event()` |
| `STATE_UART_RX` | `EV_UART_BLOCK` | Procesar bloque y ejecutar comando |
| `STATE_CAPTURE_PROCESS` | `EV_CAPTURE_DONE` | Separar en CH1/CH2 y volver a modo joystick |
| `STATE_DEBOUNCE_START` | `EV_BUTTON_EDGE` | Enmascarar EXTI0, arrancar TIM10 |
| `STATE_DEBOUNCE_CHECK` | `EV_DEBOUNCE_DONE` | Validar pulsación o liberación |
| `STATE_NEXT_PAGE` | (condicional) | Siguiente pantalla |
| `STATE_DUMP_CHUNK` | `EV_TX_FREE` con envío pendiente | Encolar unas filas CSV |
| `STATE_RTC_READ` | `EV_UI_TICK` (100 ms) | Leer DS1307 |
| `STATE_DRAW` | (tras la lectura) | Dibujar framebuffer |
| `STATE_OLED_PAGE` | `EV_PAGE_PENDING` | Enviar 1 de las 8 páginas |
| `STATE_BLINK` | `EV_BLINK_TICK` | Conmutar PH1 |
| `STATE_ERROR` | cualquiera | Recuperar a IDLE |

Prioridad: captura > UART > botón > debounce > blink > UI > página OLED > dump.
Página de pantalla, modo del ADC, estado de captura y modo RGB son `enum` independientes.

El blink pasa por la FSM: el timer marca el tiempo y el estado conmuta. Si el profesor exige que sea totalmente independiente del lazo, la alternativa es PWM/toggle en la ISR; PH1 con TIM11 requiere conmutar en la ISR o en la FSM.

## 5. Configuración (equivalente en CubeMX)

### Reloj

```
HSI 16 MHz /PLLM 8 = 2 MHz  xPLLN 100 = 200 MHz  /PLLP 2 = SYSCLK 100 MHz
PLLQ 4 = 50 MHz (no se usa USB)
AHB /1 = 100 | APB1 /2 = 50 (timers 100) | APB2 /1 = 100 (timers 100)
Voltage scale 1 | FLASH_LATENCY_3 | ADC = PCLK2/4 = 25 MHz
```

- Flash a 100 MHz y 3.3 V necesita 3 wait states.
- APB1 admite máximo 50 MHz. Con prescaler distinto de 1, sus timers reciben el doble.
- PLLM = 8 deja 2 MHz a la entrada del VCO, el valor que recomienda RM0383 para reducir jitter.

### Pines

| Pin | CubeMX | Nota |
|---|---|---|
| PH1 | GPIO_Output | Blink. HSE debe quedar deshabilitado |
| PA8 | RCC_MCO_1, AF0 | |
| PA2 / PA3 | USART2 Asynchronous, AF7 | Virtual COM |
| PB8 / PB9 | I2C1, AF4, open-drain | |
| PC14 / PC15 | RCC LSE Crystal | |
| PA4 / PA1 | ADC1_IN4 / IN1, analog | Joystick; con el joystick retirado, generador |
| PA0 | GPIO_EXTI0, falling, pull-up | Botón joystick |
| PC6 / PC8 / PC9 | TIM3 CH1 / CH3 / CH4, AF2 | RGB |
| PA13 / PA14 | SWD | No tocar |

No hay dos funciones sobre un mismo pin. PA5 queda libre.

### Timers

| Timer | Tarea | PSC | ARR | Resultado |
|---|---|---|---|---|
| TIM11 | Blink | 10000-1 | 2500-1 | 250 ms |
| TIM2 | TRGO = Update, dispara ADC | 0 | 5000-1 | 20 kHz |
| TIM3 | PWM RGB | 100-1 | 2000-1 | 500 Hz |
| TIM10 | Debounce, one-pulse | 10000-1 | 300-1 | 30 ms |
| SysTick | HAL y tick de UI | | | 1 ms |

TIM4 y TIM5 quedan libres.

### ADC1

- 12 bits, scan, 2 rangos, continuous deshabilitado, sampling 84 ciclos.
- `ExternalTrigConv = ADC_EXTERNALTRIGCONV_T2_TRGO` (EXTSEL = 0110), flanco de subida (EXTEN = 01), ambos en `ADC_CR2`.
- Conversión: (84 + 12) / 25 MHz = 3.84 us; dos canales = 7.68 us. Propuesta de rango para `adc fs`: 6 kHz a 100 kHz (periodo mínimo 10 us).
- Si 100 MHz / Fs no es entero, se responde con la Fs real.
- A 20 kHz: 512 muestras = 25.6 ms; unas 20 a 77 periodos entre 800 y 3000 Hz, y 6.7 muestras por periodo a 3 kHz.
- Modo joystick: mismo trigger TIM2 a baja frecuencia, DMA circular de 2 datos.
- Modo captura: DMA normal de 1024 datos, `DMAContinuousRequests` deshabilitado. Al completar se detiene TIM2.
- Los dos modos usan la misma secuencia (rank 1 = IN4, rank 2 = IN1). Cambio de modo: parar TIM2 -> `HAL_ADC_Stop_DMA` -> reconfigurar modo DMA, DDS y frecuencia -> arrancar ADC DMA -> arrancar TIM2. El secuenciador no se modifica.

### DMA y NVIC

| Uso | Stream / canal | Prioridad NVIC |
|---|---|---|
| ADC1 | DMA2 S0 C0, half word | 1 |
| USART2 RX | DMA1 S5 C4 | 2 |
| USART2 TX | DMA1 S6 C4 | 2 |
| USART2 | | 2 |
| TIM3_UP (RGB) | DMA1 S2 C5, circular | 3 |
| EXTI0, TIM10 | | 4 |
| TIM11 | | 5 |
| I2C1 TX (opcional, después) | DMA1 S1 C0 | 3 |

Conflictos detectados:

- TIM2 hoy es el heartbeat: se libera al pasar el blink a TIM11.
- I2C1_TX no puede usar DMA1 S6 (ocupado por USART2_TX).
- TIM4_UP usa DMA1 S6: otra razón para no usar TIM4 en DMA.
- Vectores compartidos: `TIM1_UP_TIM10_IRQHandler` y `TIM1_TRG_COM_TIM11_IRQHandler`.
- `HAL_TIM_PeriodElapsedCallback` es único: debe filtrar por `Instance`.

### Efecto de respiración

Propuesta, siguiendo la guía del profesor (TIM3_UP + DMA circular) adaptada a RGB:

- **DMA burst**: en cada update de TIM3 el DMA escribe CCR1..CCR4 (CCR2 en cero).
- Tabla de N filas x 4 `uint16_t`; N = periodo_ms / 2 (carrier 500 Hz).
- Periodo de 500 a 5000 ms: 250 a 2500 filas, máximo 20 000 bytes.
- La portadora no cambia con el periodo y los colores conservan su proporción.
- Cambiar color o periodo: detener DMA, recalcular tabla, reiniciar.
- API: `HAL_TIM_DMABurst_MultiWriteStart` (registros `TIM3->DCR` y `DMAR`).

Alternativa: interrupción de TIM5 que calcula los tres CCR. Es más fácil de explicar, pero usa CPU y se aleja de la guía.

### I2C1 y OLED

- Arrancar a 100 kHz; pasar a 400 kHz verificado el bus (ambos chips lo admiten).
- Framebuffer de 1024 bytes: unos 93 ms a 100 kHz y 23 ms a 400 kHz. Por eso se envía una página (128 bytes) por pasada de la FSM, con timeout.
- La recepción UART y el ADC siguen por DMA durante ese tiempo.

### MCO1

- `HAL_RCC_MCOConfig` escribe `RCC->CFGR` MCO1[1:0] (HSI 00, LSE 01, PLL 11) y MCO1PRE. No toca el bit SW, así que no cambia el SYSCLK.
- Valor inicial propuesto: PLL /5 = 20 MHz, más fácil de medir que 100 MHz.
- LSE se enciende sin esperas infinitas; si no hay `LSERDY`, el comando responde error. No se sustituye por LSI.

### Build

- `stm32f4xx_hal_conf.h`: habilitar `HAL_I2C_MODULE_ENABLED`.
- Copiar `stm32f4xx_hal_i2c.c` e `_i2c_ex.c` a `Drivers/` y listarlos en `CMakeLists.txt`.

## 6. Contradicciones encontradas

| Tema | Conflicto | Propuesta |
|---|---|---|
| LED de estado | Tabla de pines: PA5. Secciones 4.2 y 15: PH1 | PH1 |
| Timer del blink | Sección 6: TIM4. Secciones 4.2 y 15: TIM11 | TIM11 |
| Entorno | Contexto: CubeIDE/CubeMX y `.ioc`. Real: VS Code + CMake sin `.ioc` | Seguir a mano; la sección 5 sirve para verificar en CubeMX |
| Reloj | Reglas del curso: HSI 16 MHz. Examen: 100 MHz | Manda el examen |
| Comandos | "Por lo menos 10"; la suma da 11 | 11 o más |
| Sustentación | Introducción: 50 puntos. Numeral 9: 40 | Preguntar al profesor (los numerales suman 100 con 40) |

## 7. Orden de implementación

Cambio frente al contexto: la captura ADC sube al segundo lugar porque es obligatoria, solo depende de reloj y UART, y la OLED puede esperar.

| Etapa | Contenido | Prueba de salida | Día |
|---|---|---|---|
| 1 | 100 MHz, FSM, UART DMA, `help`, blink, MCO | PH1 a 250 ms; PA8 en osciloscopio | jue 3 |
| 2 | Captura ADC, `adc fs/capture/read/status` | CSV de una senoidal de 2 kHz graficado en el PC | jue 3 / vie 4 |
| 3 | I2C1, DS1307, comandos RTC | La hora sobrevive a quitar la alimentación | vie 4 |
| 4 | RGB, respiración, comandos | Color y periodo cambian por UART | vie 4 / sáb 5 |
| 5 | OLED: encabezado, DATE, RGB, CAPTURE | Páginas correctas | sáb 5 |
| 6 | Joystick, botón con debounce, pantalla JOYSTICK | Un cambio por pulsación | sáb 5 |
| 7 | Integración, comandos inválidos, subir al repo, repaso | Pruebas de la sección 19 del contexto | dom 6 |

La gráfica de la señal en la OLED es opcional y va al final.

## 8. Pendiente de confirmar o probar en físico

- [ ] Revisión de la Nucleo (etiqueta MB1136): C-02 o superior trae el cristal LSE.
- [ ] PH1 llega al LED de la breadboard (en C-02+ depende de los solder bridges; en Tarea_2 se usó PH1).
- [ ] Dirección de la OLED (0x3C o 0x3D) y pull-ups presentes en el bus.
- [ ] Módulo DS1307 alimentado a 3.3 V y con batería. Algunos módulos traen circuito de carga: no usar CR2032 no recargable en ese caso.
- [ ] Centros y extremos reales del joystick y orientación de los ejes.
- [ ] LED RGB realmente de cátodo común.
- [ ] Generador verificado en osciloscopio (0 a 3.3 V) antes de conectar.
- [ ] Joystick y capacitores de 100 nF retirados de PA4/PA1 antes de conectar el generador.
- [ ] Preguntar al profesor: ¿una señal o dos? ¿La entrada libre va a GND? ¿El pulsador SW puede quedar conectado?
- [ ] Existe `Documentos Tecnicos/Examen_Recursos/Breadboard_NucleoSTM_Examen.pdf`, no listado en el contexto: ya se confirmo que visualmente que coincide con la v2.

## 9. Preguntas de repaso para la sustentación

1. ¿Por qué TIM2 en TRGO es distinto de iniciar el ADC desde su interrupción?
2. ¿Por qué los timers de APB1 corren a 100 MHz si APB1 está a 50 MHz?
3. ¿Qué pasaría si el DMA del ADC fuera circular durante una captura finita?
