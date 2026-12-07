// ******************************************************************************
// @brief     STM32F411xx device vector table for GCC toolchain.
//            This module performs:
//                - Set the initial SP
//                - Set the initial PC == Reset_Handler,
//                - Set the vector table entries with the exceptions ISR address
//                - Branches to main in the C library (which eventually
//                  calls main()).
// ******************************************************************************
// @attention
//
// Copyright (c) 2025 STMicroelectronics.
// All rights reserved.
//
// This software is licensed under terms that can be found in the LICENSE file
// in the root directory of this software component.
// If no LICENSE file comes with this software, it is provided AS-IS.
//
// ******************************************************************************

.syntax unified // Sintaxis unificada de ensamblador ARM
.cpu cortex-m4 // Procesador Cortex-M4
.fpu softvfp // Aritmética flotante por software en este archivo
.thumb // Instrucciones Thumb (las que usa Cortex-M)

.global g_pfnVectors // La tabla de vectores es visible para el linker
.global Default_Handler // El manejador por defecto también

// start address for the initialization values of the .data section.
// defined in linker script
.word _sidata // Dirección en Flash de los valores iniciales de las variables
// start address for the .data section. defined in linker script
.word _sdata // Inicio en RAM de las variables inicializadas (.data)
// end address for the .data section. defined in linker script
.word _edata // Fin de .data
// start address for the .bss section. defined in linker script
.word _sbss // Inicio de las variables sin valor inicial (.bss)
// end address for the .bss section. defined in linker script
.word _ebss // Fin de .bss

// @brief  This is the code that gets called when the processor first
//          starts execution following a reset event. Only the absolutely
//          necessary set is performed, after which the application
//          supplied main() routine is called.
// @param  None
// @retval : None

  .section .text.Reset_Handler // Sección de código del manejador de reset
  .weak Reset_Handler // weak: otro archivo podría reemplazarlo
  .type Reset_Handler, %function // Es una función
Reset_Handler: // Primer código que se ejecuta tras encender o reiniciar
  ldr   r0, =_estack // r0 = tope de la RAM
  mov   sp, r0 // La pila (stack) empieza allí
// Call the clock system initialization function.
  bl  SystemInit // Llama a SystemInit(): habilita la FPU

// Copy the data segment initializers from flash to SRAM
  ldr r0, =_sdata // r0 = inicio del destino en RAM
  ldr r1, =_edata // r1 = fin del destino
  ldr r2, =_sidata // r2 = origen en Flash
  movs r3, #0 // r3 = desplazamiento, en 0
  b LoopCopyDataInit // Salta a la comprobación

CopyDataInit: // Lazo que copia las variables inicializadas
  ldr r4, [r2, r3] // Lee una palabra de la Flash
  str r4, [r0, r3] // La escribe en la RAM
  adds r3, r3, #4 // Avanza 4 bytes

LoopCopyDataInit: // Comprobación del lazo
  adds r4, r0, r3 // r4 = dirección destino actual
  cmp r4, r1 // ¿Ya llegó al final?
  bcc CopyDataInit // Si no, copia otra palabra

// Zero fill the bss segment.
  ldr r2, =_sbss // r2 = inicio de .bss
  ldr r4, =_ebss // r4 = fin de .bss
  movs r3, #0 // r3 = 0, el valor de relleno
  b LoopFillZerobss // Salta a la comprobación

FillZerobss: // Lazo que pone en cero las demás variables
  str  r3, [r2] // Escribe 0
  adds r2, r2, #4 // Avanza 4 bytes

LoopFillZerobss: // Comprobación del lazo
  cmp r2, r4 // ¿Ya llegó al final?
  bcc FillZerobss // Si no, continúa

// Call static constructors
  bl __libc_init_array // Inicialización de la librería de C
// Call the application's entry point.
  bl main // Llama a main()

LoopForever: // Si main() retornara...
  b LoopForever // ...se queda aquí

  .size Reset_Handler, .-Reset_Handler // Tamaño de la función

// @brief  This is the code that gets called when the processor receives an
//         unexpected interrupt.  This simply enters an infinite loop, preserving
//         the system state for examination by a debugger.
//
// @param  None
// @retval : None
  .section .text.Default_Handler,"ax",%progbits // Sección del manejador por defecto
Default_Handler: // Atiende cualquier interrupción sin manejador propio
Infinite_Loop: // Etiqueta del lazo
  b Infinite_Loop // Lazo infinito: permite ver la falla con el depurador
  .size Default_Handler, .-Default_Handler // Tamaño de la función

//*****************************************************************************
//
// The STM32F411xx vector table.  Note that the proper constructs
// must be placed on this to ensure that it ends up at physical address
// 0x0000.0000.
//
//*****************************************************************************
  .section .isr_vector,"a",%progbits // Sección de la tabla de vectores (va al inicio de la Flash)
  .type g_pfnVectors, %object // Es un dato, no una función

g_pfnVectors: // Tabla: cada .word es la dirección que atiende un evento
  .word _estack // Posición 0: valor inicial de la pila
  .word Reset_Handler // Reset: arranque del programa
  .word NMI_Handler // Interrupción no enmascarable
  .word HardFault_Handler // Falla grave
  .word	MemManage_Handler // Falla de protección de memoria
  .word	BusFault_Handler // Falla de bus
  .word	UsageFault_Handler // Instrucción o uso inválido
  .word	0 // Reservado
  .word	0 // Reservado
  .word	0 // Reservado
  .word	0 // Reservado
  .word	SVC_Handler // Llamada al sistema operativo (no se usa)
  .word	DebugMon_Handler // Monitor de depuración
  .word	0 // Reservado
  .word	PendSV_Handler // Cambio de contexto de sistema operativo (no se usa)
  .word	SysTick_Handler // Tick de 1 ms: lo usamos (HAL_IncTick)
  .word	WWDG_IRQHandler // Window Watchdog interrupt
  .word	PVD_IRQHandler // EXTI Line 16 interrupt / PVD through EXTI
  .word	TAMP_STAMP_IRQHandler // Tamper and TimeStamp interrupts through
  .word	RTC_WKUP_IRQHandler // RTC Wakeup interrupt through the EXTI line
  .word	FLASH_IRQHandler // FLASH global interrupt
  .word	RCC_IRQHandler // RCC global interrupt
  .word	EXTI0_IRQHandler // EXTI línea 0: pulsador PA0 (lo usamos)
  .word	EXTI1_IRQHandler // EXTI Line1 interrupt
  .word	EXTI2_IRQHandler // EXTI Line2 interrupt
  .word	EXTI3_IRQHandler // EXTI Line3 interrupt
  .word	EXTI4_IRQHandler // EXTI Line4 interrupt
  .word	DMA1_Stream0_IRQHandler // DMA1 Stream0 global interrupt
  .word	DMA1_Stream1_IRQHandler // DMA1 Stream1 global interrupt
  .word	DMA1_Stream2_IRQHandler // DMA del LED RGB (lo usamos)
  .word	DMA1_Stream3_IRQHandler // DMA1 Stream3 global interrupt
  .word	DMA1_Stream4_IRQHandler // DMA1 Stream4 global interrupt
  .word	DMA1_Stream5_IRQHandler // DMA de recepción UART (lo usamos)
  .word	DMA1_Stream6_IRQHandler // DMA de transmisión UART (lo usamos)
  .word	ADC_IRQHandler // ADC: overrun (lo usamos)
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	EXTI9_5_IRQHandler // EXTI Line[9:5] interrupts
  .word	TIM1_BRK_TIM9_IRQHandler // TIM1 Break interrupt and TIM9 global interrupt
  .word	TIM1_UP_TIM10_IRQHandler // TIM10: debounce (lo usamos)
  .word	TIM1_TRG_COM_TIM11_IRQHandler // TIM11: blinky (lo usamos)
  .word	TIM1_CC_IRQHandler // TIM1 Capture Compare interrupt
  .word	TIM2_IRQHandler // TIM2 global interrupt
  .word	TIM3_IRQHandler // TIM3 global interrupt
  .word	TIM4_IRQHandler // TIM4 global interrupt
  .word	I2C1_EV_IRQHandler // I2C1 event interrupt
  .word	I2C1_ER_IRQHandler // I2C1 error interrupt
  .word	I2C2_EV_IRQHandler // I2C2 event interrupt
  .word	I2C2_ER_IRQHandler // I2C2 error interrupt
  .word	SPI1_IRQHandler // SPI1 global interrupt
  .word	SPI2_IRQHandler // SPI2 global interrupt
  .word	USART1_IRQHandler // USART1 global interrupt
  .word	USART2_IRQHandler // USART2: comunicación con el PC (lo usamos)
  .word	0 // Reserved
  .word	EXTI15_10_IRQHandler // EXTI Line[15:10] interrupts
  .word	RTC_Alarm_IRQHandler // RTC Alarms (A and B) through EXTI line interrupt
  .word	OTG_FS_WKUP_IRQHandler // USB On-The-Go FS Wakeup through EXTI line interrupt
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	DMA1_Stream7_IRQHandler // DMA1 Stream7 global interrupt
  .word	0 // Reserved
  .word	SDIO_IRQHandler // SDIO global interrupt
  .word	TIM5_IRQHandler // TIM5 global interrupt
  .word	SPI3_IRQHandler // SPI3 global interrupt
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	DMA2_Stream0_IRQHandler // DMA del ADC (lo usamos)
  .word	DMA2_Stream1_IRQHandler // DMA2 Stream1 global interrupt
  .word	DMA2_Stream2_IRQHandler // DMA2 Stream2 global interrupt
  .word	DMA2_Stream3_IRQHandler // DMA2 Stream3 global interrupt
  .word	DMA2_Stream4_IRQHandler // DMA2 Stream4 global interrupt
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	OTG_FS_IRQHandler // USB On The Go FS global interrupt
  .word	DMA2_Stream5_IRQHandler // DMA2 Stream5 global interrupt
  .word	DMA2_Stream6_IRQHandler // DMA2 Stream6 global interrupt
  .word	DMA2_Stream7_IRQHandler // DMA2 Stream7 global interrupt
  .word	USART6_IRQHandler // USART6 global interrupt
  .word	I2C3_EV_IRQHandler // I2C3 event interrupt
  .word	I2C3_ER_IRQHandler // I2C3 error interrupt
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	0 // Reserved
  .word	SPI4_IRQHandler // SPI 4 global interrupt
  .word	SPI5_IRQHandler // SPI 5 global interrupt
  .size g_pfnVectors, .-g_pfnVectors

//******************************************************************************
//
// Provide weak aliases for each Exception handler to the Default_Handler.
// As they are weak aliases, any function with the same name will override
// this definition.
//
//******************************************************************************

	// Desde aquí: cada manejador apunta por defecto (weak) a Default_Handler.
	// Si en C definimos una función con ese nombre (stm32f4xx_it.c), reemplaza al alias.
	.weak	NMI_Handler
	.thumb_set NMI_Handler,Default_Handler

	.weak	HardFault_Handler
	.thumb_set HardFault_Handler,Default_Handler

	.weak	MemManage_Handler
	.thumb_set MemManage_Handler,Default_Handler

	.weak	BusFault_Handler
	.thumb_set BusFault_Handler,Default_Handler

	.weak	UsageFault_Handler
	.thumb_set UsageFault_Handler,Default_Handler

	.weak	SVC_Handler
	.thumb_set SVC_Handler,Default_Handler

	.weak	DebugMon_Handler
	.thumb_set DebugMon_Handler,Default_Handler

	.weak	PendSV_Handler
	.thumb_set PendSV_Handler,Default_Handler

	.weak	SysTick_Handler
	.thumb_set SysTick_Handler,Default_Handler

	.weak	WWDG_IRQHandler
	.thumb_set WWDG_IRQHandler,Default_Handler

	.weak	PVD_IRQHandler
	.thumb_set PVD_IRQHandler,Default_Handler

	.weak	TAMP_STAMP_IRQHandler
	.thumb_set TAMP_STAMP_IRQHandler,Default_Handler

	.weak	RTC_WKUP_IRQHandler
	.thumb_set RTC_WKUP_IRQHandler,Default_Handler

	.weak	FLASH_IRQHandler
	.thumb_set FLASH_IRQHandler,Default_Handler

	.weak	RCC_IRQHandler
	.thumb_set RCC_IRQHandler,Default_Handler

	.weak	EXTI0_IRQHandler
	.thumb_set EXTI0_IRQHandler,Default_Handler

	.weak	EXTI1_IRQHandler
	.thumb_set EXTI1_IRQHandler,Default_Handler

	.weak	EXTI2_IRQHandler
	.thumb_set EXTI2_IRQHandler,Default_Handler

	.weak	EXTI3_IRQHandler
	.thumb_set EXTI3_IRQHandler,Default_Handler

	.weak	EXTI4_IRQHandler
	.thumb_set EXTI4_IRQHandler,Default_Handler

	.weak	DMA1_Stream0_IRQHandler
	.thumb_set DMA1_Stream0_IRQHandler,Default_Handler

	.weak	DMA1_Stream1_IRQHandler
	.thumb_set DMA1_Stream1_IRQHandler,Default_Handler

	.weak	DMA1_Stream2_IRQHandler
	.thumb_set DMA1_Stream2_IRQHandler,Default_Handler

	.weak	DMA1_Stream3_IRQHandler
	.thumb_set DMA1_Stream3_IRQHandler,Default_Handler

	.weak	DMA1_Stream4_IRQHandler
	.thumb_set DMA1_Stream4_IRQHandler,Default_Handler

	.weak	DMA1_Stream5_IRQHandler
	.thumb_set DMA1_Stream5_IRQHandler,Default_Handler

	.weak	DMA1_Stream6_IRQHandler
	.thumb_set DMA1_Stream6_IRQHandler,Default_Handler

	.weak	ADC_IRQHandler
	.thumb_set ADC_IRQHandler,Default_Handler

	.weak	EXTI9_5_IRQHandler
	.thumb_set EXTI9_5_IRQHandler,Default_Handler

	.weak	TIM1_BRK_TIM9_IRQHandler
	.thumb_set TIM1_BRK_TIM9_IRQHandler,Default_Handler

	.weak	TIM1_UP_TIM10_IRQHandler
	.thumb_set TIM1_UP_TIM10_IRQHandler,Default_Handler

	.weak	TIM1_TRG_COM_TIM11_IRQHandler
	.thumb_set TIM1_TRG_COM_TIM11_IRQHandler,Default_Handler

	.weak	TIM1_CC_IRQHandler
	.thumb_set TIM1_CC_IRQHandler,Default_Handler

	.weak	TIM2_IRQHandler
	.thumb_set TIM2_IRQHandler,Default_Handler

	.weak	TIM3_IRQHandler
	.thumb_set TIM3_IRQHandler,Default_Handler

	.weak	TIM4_IRQHandler
	.thumb_set TIM4_IRQHandler,Default_Handler

	.weak	I2C1_EV_IRQHandler
	.thumb_set I2C1_EV_IRQHandler,Default_Handler

	.weak	I2C1_ER_IRQHandler
	.thumb_set I2C1_ER_IRQHandler,Default_Handler

	.weak	I2C2_EV_IRQHandler
	.thumb_set I2C2_EV_IRQHandler,Default_Handler

	.weak	I2C2_ER_IRQHandler
	.thumb_set I2C2_ER_IRQHandler,Default_Handler

	.weak	SPI1_IRQHandler
	.thumb_set SPI1_IRQHandler,Default_Handler

	.weak	SPI2_IRQHandler
	.thumb_set SPI2_IRQHandler,Default_Handler

	.weak	USART1_IRQHandler
	.thumb_set USART1_IRQHandler,Default_Handler

	.weak	USART2_IRQHandler
	.thumb_set USART2_IRQHandler,Default_Handler

	.weak	EXTI15_10_IRQHandler
	.thumb_set EXTI15_10_IRQHandler,Default_Handler

	.weak	RTC_Alarm_IRQHandler
	.thumb_set RTC_Alarm_IRQHandler,Default_Handler

	.weak	OTG_FS_WKUP_IRQHandler
	.thumb_set OTG_FS_WKUP_IRQHandler,Default_Handler

	.weak	DMA1_Stream7_IRQHandler
	.thumb_set DMA1_Stream7_IRQHandler,Default_Handler

	.weak	SDIO_IRQHandler
	.thumb_set SDIO_IRQHandler,Default_Handler

	.weak	TIM5_IRQHandler
	.thumb_set TIM5_IRQHandler,Default_Handler

	.weak	SPI3_IRQHandler
	.thumb_set SPI3_IRQHandler,Default_Handler

	.weak	DMA2_Stream0_IRQHandler
	.thumb_set DMA2_Stream0_IRQHandler,Default_Handler

	.weak	DMA2_Stream1_IRQHandler
	.thumb_set DMA2_Stream1_IRQHandler,Default_Handler

	.weak	DMA2_Stream2_IRQHandler
	.thumb_set DMA2_Stream2_IRQHandler,Default_Handler

	.weak	DMA2_Stream3_IRQHandler
	.thumb_set DMA2_Stream3_IRQHandler,Default_Handler

	.weak	DMA2_Stream4_IRQHandler
	.thumb_set DMA2_Stream4_IRQHandler,Default_Handler

	.weak	OTG_FS_IRQHandler
	.thumb_set OTG_FS_IRQHandler,Default_Handler

	.weak	DMA2_Stream5_IRQHandler
	.thumb_set DMA2_Stream5_IRQHandler,Default_Handler

	.weak	DMA2_Stream6_IRQHandler
	.thumb_set DMA2_Stream6_IRQHandler,Default_Handler

	.weak	DMA2_Stream7_IRQHandler
	.thumb_set DMA2_Stream7_IRQHandler,Default_Handler

	.weak	USART6_IRQHandler
	.thumb_set USART6_IRQHandler,Default_Handler

	.weak	I2C3_EV_IRQHandler
	.thumb_set I2C3_EV_IRQHandler,Default_Handler

	.weak	I2C3_ER_IRQHandler
	.thumb_set I2C3_ER_IRQHandler,Default_Handler

	.weak	SPI4_IRQHandler
	.thumb_set SPI4_IRQHandler,Default_Handler

	.weak	SPI5_IRQHandler
	.thumb_set SPI5_IRQHandler,Default_Handler

	.weak	SystemInit

//*********************** (C) COPYRIGHT STMicroelectronics *****END OF FILE***
