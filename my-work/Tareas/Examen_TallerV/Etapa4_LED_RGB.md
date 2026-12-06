# Etapa 4: LED RGB con respiración por DMA

Fecha: 2026-12-04. Estado: compila en Debug y Release sin warnings; la tabla y los comandos se probaron en el PC con una HAL simulada. **Pendiente de prueba en la tarjeta.**

## 1. Conexión

PC6 (R), PC8 (G), PC9 (B), cada uno con 330 ohm; cátodo común a GND.

## 2. Cadena (sin CPU)

```
TIM3 update (1 kHz) -> petición DMA -> DMA1 Stream2 Ch5 -> TIM3->DMAR -> CCR1, CCR2, CCR3, CCR4
                       tabla circular: una fila por update
```

## 3. Relación con la guía del profesor

| Guía (un LED) | Aquí (RGB) |
|---|---|
| PA6, CH1 | PC6, PC8, PC9: CH1, CH3, CH4 |
| Un CCR por update | Ráfaga (DMA burst) de 4 CCR por update: `DCR` = base CCR1, 4 transferencias |
| Destino `&TIM3->CCR1` | Destino `&TIM3->DMAR` |
| `uint32_t`, WORD | `uint16_t`, HALFWORD (CCR de 16 bits; la mitad de RAM) |
| Tabla senoidal 0..pi | `sin^4` de 0..pi (500 puntos), escalada por la intensidad de cada color (sección 4.1) |
| Arranque manual (paso 5) | Igual: `HAL_DMA_Start_IT` + `__HAL_TIM_ENABLE_DMA(TIM_DMA_UPDATE)` |
| Handle global, `__HAL_LINKDMA`, `DMA1_Stream2_IRQHandler` | Igual |
| Falta `-lm` (error 2) | `m` en `target_link_libraries` |

No se usa `HAL_TIM_DMABurst_WriteStop` porque aborta el DMA con interrupción y el reinicio inmediato podría fallar.

## 4. Cálculos

```
PSC = 100 MHz / 1 MHz - 1 = 99        ARR = 999       PWM = 1 kHz
CCR_pico = intensidad(%) * 1000 / 100                 100 % -> CCR = ARR + 1
filas    = periodo_ms * 1000 Hz / 1000                2000 ms -> 2000 filas
NDTR     = filas * 4                                  máximo 8000 * 4 = 32000
RAM      = 8000 filas * 4 * 2 bytes = 64000 bytes     (uso total 80 KB de 128 KB)
CCR(i)   = CCR_pico * factor(i) / 1000
```

El periodo se cambia con la **longitud de la tabla**; la frecuencia del PWM no se toca.

### 4.1 Forma de la respiración (cambio del 2026-12-05)

En la tarjeta el LED parecía estar mucho más tiempo encendido que apagado. Con `duty = sin(pi t)` la curva llega a 0 con pendiente máxima (rebota) y el ojo percibe el brillo de forma no lineal (aproximadamente `duty^(1/2.2)`). Ahora `duty = sin^4(pi t)`: sin^2 suaviza ambos extremos y el segundo cuadrado compensa la percepción.

| Fracción del periodo (brillo percibido, estimado) | `sin` | `sin^4` |
|---|---|---|
| Por debajo del 10 % | 0,4 % | 18 % |
| Por encima del 90 % | 42 % | 21 % |

## 5. Comandos

| Comando | Efecto |
|---|---|
| `rgb color <r> <g> <b>` | Intensidades 0..100 |
| `rgb period <500..8000>` | Duración de una respiración en ms |
| `rgb mode breath` / `static` | Respiración o color fijo |
| `rgb off` / `rgb on` | Apaga; vuelve al último modo |
| `rgb status` | Configuración actual |

Arranque: 100, 0, 50, 2000 ms, BREATH. Cada cambio reinicia la respiración desde apagado.

Secuencia de un cambio: detener el contador -> UDE = 0 -> abortar el DMA -> escribir CCR -> UG -> reconstruir la tabla -> arrancar el DMA -> UDE = 1 -> CEN = 1. Detener el contador primero evita una ráfaga a medias que correría los colores de registro.

## 6. Pruebas en la tarjeta

| Prueba | Esperado | Resultado |
|---|---|---|
| Reset | Respira en magenta, 2 s | |
| `rgb mode static`, `rgb color 100 0 0` / `0 100 0` / `0 0 100` | Solo rojo / verde / azul | |
| `rgb color 100 40 0` | Mezcla; el tono se mantiene al respirar | |
| Osciloscopio en PC6, estático 50 % | 1 kHz, 50 % | |
| `rgb mode breath`, `rgb period 500` y `8000` | Cambia la velocidad, sin parpadeo visible | |
| `rgb off`, `rgb on` | Apaga y recupera | |
| Durante `adc capture` y `adc read` | Respiración y PH1 sin interrupciones | |
| Depurador con la CPU detenida | `DMA1_Stream2->NDTR` cambia (si el timer no se congela en debug) | |

## 7. Preguntas para la sustentación

1. ¿Por qué no sirve `HAL_TIM_PWM_Start_DMA` en esta configuración?
2. ¿Qué escribe el DMA en `DMAR` y cómo sabe el timer a cuál CCR va cada dato?
3. Si se cambiara el ARR a 1999, ¿qué le pasa al periodo de respiración y a los colores?
