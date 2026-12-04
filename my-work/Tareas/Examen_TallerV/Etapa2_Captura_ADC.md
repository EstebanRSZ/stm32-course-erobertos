# Etapa 2: captura ADC de dos señales

Fecha: 2026-12-03. Estado: compila en Debug y Release sin warnings y la lógica se probó en el PC con una HAL simulada. Prueba en la tarjeta: parcial, solo con joystick (sección 7.1); falta el generador.

## 1. Archivos

| Archivo | Cambio |
|---|---|
| `common/adc_acq.c/.h` | Nuevo: PA4/PA1, ADC1, DMA2 Stream0, TIM2 TRGO, separación en dos arreglos |
| `common/adc_dump.c/.h` | Nuevo: envío del CSV por bloques |
| `common/uart_link.c/.h` | `uart_link_tx_free()`, TX de 2048 bytes, respuesta de 1536, aviso de texto descartado |
| `common/commands.c/.h`, `cmd_parser.c/.h` | Comandos `adc ...`; `commands_execute` indica si va el prompt |
| `app/app.c` | Tres estados y eventos nuevos |
| `Src/stm32f4xx_it.c` | `DMA2_Stream0_IRQHandler`, `ADC_IRQHandler` |
| `CMakeLists.txt` | Los dos fuentes nuevos |

## 2. Cadena de adquisición (sin CPU)

```
TIM2 update -> TRGO -> ADC1 convierte IN4 y luego IN1 -> cada dato pide DMA -> adc_dma_buf
                                                       dato 1024 -> interrupción TC -> done_flag
```

La CPU no inicia ninguna conversión. TIM2 no tiene interrupción habilitada.

| Configuración HAL | Registro | Valor |
|---|---|---|
| `ExternalTrigConvEdge = RISING` | `ADC1->CR2 EXTEN` | 01 |
| `ExternalTrigConv = T2_TRGO` | `ADC1->CR2 EXTSEL` | 0110 |
| `MasterOutputTrigger = TIM_TRGO_UPDATE` | `TIM2->CR2 MMS` | 010 |
| `Resolution = 12B` | `ADC1->CR1 RES` | 00 |
| `ScanConvMode`, `NbrOfConversion = 2` | `CR1 SCAN`, `SQR1 L` | 1, 0001 |
| Rank 1 = IN4, rank 2 = IN1 | `ADC1->SQR3` | SQ1 = 4, SQ2 = 1 |
| `ContinuousConvMode = DISABLE` | `CR2 CONT` | 0 |
| `DMAContinuousRequests = DISABLE` | `CR2 DDS` | 0 |
| `SamplingTime = 84CYCLES` | `ADC1->SMPR2` | 100 por canal |
| `ClockPrescaler = DIV4` | `ADC->CCR ADCPRE` | 01 |

## 3. Cálculos

```
F_TIM2 = 100 MHz (APB1 = 50 MHz, prescaler 2, timers al doble)
ticks  = F_TIM2 / Fs        ARR = ticks - 1        PSC = 0
20 kHz: ticks = 5000, ARR = 4999
7 kHz : ticks = 14285 (truncado) -> Fs real = 7000.35 Hz
ADC    = 100 MHz / 4 = 25 MHz
1 canal  = (84 + 12) / 25 MHz = 3.84 us
2 canales = 7.68 us < periodo mínimo de 10 us (100 kHz)
512 muestras a 20 kHz = 25.6 ms (20 periodos a 800 Hz, 77 a 3000 Hz)
Envío: unos 7.5 KB a 115200 baudios = unos 0.65 s
```

PA1 se muestrea 3.84 us después de PA4: no son simultáneos. A 3 kHz equivale a unos 4 grados de desfase.

## 4. Tipo de dato

`uint16_t`: el resultado es de 12 bits sin signo (0 a 4095), alineado a la derecha. `uint8_t` no alcanza y `uint32_t` duplica la memoria sin aportar. El DMA usa media palabra en periférico y memoria.

Memoria: buffer intercalado 2048 B más dos arreglos de 1024 B.

## 5. FSM

| Evento | Estado | Acción |
|---|---|---|
| `EV_CAPTURE_ERROR` (overrun, error de DMA o tiempo agotado) | `STATE_CAPTURE_ERROR` | Detener y marcar ERROR |
| `EV_CAPTURE_DONE` | `STATE_CAPTURE_PROCESS` | Detener TIM2 y ADC, separar señales |
| `EV_DUMP` (quedan filas y hay 512 B libres) | `STATE_DUMP_CHUNK` | Encolar 16 filas |

Los callbacks solo levantan banderas. Al completar las 1024 transferencias, DDS = 0 hace que el ADC no pida más DMA, aunque TIM2 siga disparando durante los microsegundos que tarda la FSM en detenerlo.

## 6. Comandos

| Comando | Respuesta |
|---|---|
| `adc fs <6000..100000>` | Fs real configurada |
| `adc capture` | `ok: capture started` y luego `[adc] capture ready` |
| `adc read` | CSV: `# Fs=`, `# Samples=`, `Index,PA4,PA1`, 512 filas, `# end` |
| `adc status` | IDLE, CAPTURING, READY o ERROR |

No escribir comandos mientras se reciben las filas: el eco quedaría mezclado en el CSV. Una captura nueva se rechaza hasta que termine el envío.

## 7. Prueba en la tarjeta

Voltaje = código x 3.3 / 4095.

### 7.1 Primero con el joystick (sin generador)

| Prueba | Esperado | Resultado |
|---|---|---|
| `help` | Lista completa, sin cortes | |
| `adc read` tras reset | `error: no data` | |
| Centrado: `adc capture`, `adc read` | PA4 y PA1 constantes, cerca de 2048 | OK: PA4 ~2159, PA1 ~2064, ruido de pocas cuentas |
| Eje X a un extremo y repetir | Solo PA4 cerca de 0 o 4095 | OK (antes de cruzar cables): arriba PA4 ~4088, PA1 ~2049; abajo PA4 0 a 8, PA1 ~2458 |
| Eje Y a un extremo y repetir | Solo PA1 cerca de 0 o 4095 | OK (antes de cruzar cables): izquierda PA4 ~2170, PA1 ~13; derecha PA4 ~2168, PA1 ~4094 |
| `adc read` | 512 filas, índices 0 a 511, `# end` | OK |
| PH1 durante el envío | Sigue parpadeando | |

Resultados reportados el 2026-12-03. En un primer intento el joystick estaba sin alimentación: ambas columnas oscilaban casi iguales (entradas flotantes).

Esas mediciones se hicieron con VRX en PA4. Después se acordó cruzar los cables (sección 7.1 del contexto).

| Tras cruzar los cables | Esperado | Resultado |
|---|---|---|
| Derecha / izquierda | PA4 cerca de 4095 / 0 | |
| Arriba / abajo | PA1 cerca de 4095 / 0 | |

### 7.2 Después con generador

Antes: verificar la señal en el osciloscopio y seguir la sección 12.2 del contexto (retirar joystick y capacitor de 100 nF, 1 kohmio en serie, GND común).

| Prueba | Esperado | Resultado |
|---|---|---|
| Seno 2 kHz, 2 Vpp, offset 1.65 V, Fs 20000 | Códigos de unos 807 a 3288; 10 muestras por periodo | |
| 800 Hz | 25 muestras por periodo | |
| 3000 Hz | 6.7 muestras por periodo | |
| Misma señal, `adc fs 50000` | 2.5 veces más muestras por periodo | |
| Señal en PA1 | Aparece en la columna PA1 | |

Para guardar el CSV en Linux (cerrar antes otros monitores serie):

```
stty -F /dev/ttyACM0 115200 raw -echo
cat /dev/ttyACM0 > captura.csv      # en otra terminal: printf 'adc read\r' > /dev/ttyACM0
```

También sirve copiar la salida del monitor serie y graficarla en una hoja de cálculo.

### 7.3 En el depurador

`ADC1->CR2` (EXTEN, EXTSEL, DMA, DDS), `TIM2->ARR = 4999`, `TIM2->CR2 MMS`, `DMA2_Stream0->NDTR = 0` al terminar.

## 8. Preguntas para la sustentación

1. ¿Qué diferencia hay entre disparar el ADC con TIM2_TRGO y llamar `HAL_ADC_Start` desde la interrupción del timer?
2. ¿Por qué el DMA está en modo normal y qué pasaría con DDS = 1 en una captura finita?
3. ¿Por qué `adc read` no puede enviar las 512 filas de una sola vez?
