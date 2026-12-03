# Etapa 1: infraestructura básica

Fecha: 2026-12-03. Estado: **compila (Debug y Release, 0 warnings); pendiente de prueba en la tarjeta**.

## Archivos

| Archivo | Contenido |
|---|---|
| `Core/Src/main.c` | `HAL_Init`, reloj, `app_init`, `app_loop` |
| `Core/Src/stm32f4xx_it.c` | Todos los vectores |
| `Core/app/app.c` | FSM, tabla de transiciones y mapa de pines |
| `Core/common/system.c` | PLL a 100 MHz y reloj de timers |
| `Core/common/heartbeat.c` | PH1 + TIM11 |
| `Core/common/uart_link.c` | UART DMA (base: app_4 de la Tarea_3) |
| `Core/common/mco.c` | LSE y MCO1 |
| `Core/common/commands.c`, `cmd_parser.c` | Comandos |

Eliminado de la copia: `app_0`..`app_4`, `pwm.c/.h`, selector `APP` (CMake y `.vscode/settings.json`), comandos `info`, `blink`, `echo`, `pwm`.

## Para entender

**Reloj.** 16 MHz / 8 x 100 / 2 = 100 MHz. Antes de subir la frecuencia se fija la escala 1 del regulador y 3 wait states en Flash. APB1 queda a 50 MHz y sus timers a 100 MHz.

**Blink.** TIM11: 100 MHz / 10000 = 10 kHz; 2500 ticks = 250 ms. Cadena: UIF -> `TIM1_TRG_COM_TIM11_IRQHandler` -> `HAL_TIM_IRQHandler` -> callback (`blink_flag = 1`) -> `get_next_event` -> `STATE_BLINK`.

**FSM.** Solo `STATE_IDLE` consume eventos. `blink_flag` la levanta un callback; los eventos de UART se consultan al módulo `uart_link`, que es dueño de sus banderas.

**UART.** El DMA llena un bloque de 32 bytes; la línea IDLE o el bloque lleno disparan `HAL_UARTEx_RxEventCallback`, que cambia al otro bloque. La TX copia a un buffer exclusivo del DMA.

**MCO1.** `HAL_RCC_MCOConfig` pone PA8 en AF0 y escribe `RCC->CFGR` (MCO1 bits 22:21, MCO1PRE bits 26:24). El campo SW no cambia.

**LSE.** Está en el dominio de respaldo: requiere `PWR->CR DBP = 1`. Se enciende sin esperar; `RCC->BDCR LSERDY` indica cuándo sirve.

## Pruebas en la tarjeta

Terminal a 115200 8N1; los comandos van en minúsculas y terminan con Enter.

| Prueba | Esperado | Resultado |
|---|---|---|
| Reset | Mensaje de bienvenida y `> ` | |
| PH1 en osciloscopio | Cuadrada de 2 Hz (250 ms por nivel) | |
| `help` | Lista de comandos | |
| `clock` | SYSCLK 100000000, PCLK1 50000000 | |
| PA8 tras reset | 20 MHz | |
| `mco source hsi` + `mco div 4` | 4 MHz | |
| `mco source lse` + `mco div 1` | 32.768 kHz | |
| `mco source pll` + `mco div 2` | 50 MHz | |
| `mco div 9`, `hola` | Mensaje de error, el sistema sigue | |

`clock` reporta lo calculado desde los registros; la verificación física es PA8. El HSI tiene tolerancia del orden de 1 %, así que las medidas derivadas de HSI y PLL no serán exactas.

## Depuración

- SFR: `RCC->CFGR` SWS = 10 (PLL), `FLASH->ACR` LATENCY = 3, `TIM11->PSC` = 9999, `TIM11->ARR` = 2499.

## Preguntas de repaso

1. ¿Qué pasaría si se dejara `FLASH_LATENCY_0` a 100 MHz?
2. ¿Por qué `mco source pll` no cambia la velocidad del procesador?
3. ¿Por qué el buffer de TX del DMA es distinto del buffer donde se agrega texto?
