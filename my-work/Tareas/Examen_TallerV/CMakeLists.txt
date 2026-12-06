# Set the minimum version of CMake that can be used
cmake_minimum_required(VERSION 3.20)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)
set(CMAKE_C_COMPILER_FORCED TRUE)
set(CMAKE_CXX_COMPILER_FORCED TRUE)

# Set target definition variables required by the toolchain file
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/target.cmake)

# Set the toolchain file for cross-compilation
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/gcc-arm-none-eabi.cmake)

# Project definition
project(Examen_TallerV)

# Enable CMake support for ASM and C/CPP languages
enable_language(C ASM)

set(PROJECT_NAME Examen_TallerV)

#Ruta al paquete de firmeware de ST para la familia STM32F4
set(CMSIS_ROOT "$ENV{HOME}/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.0")

# Create an executable object type
add_executable(${PROJECT_NAME})

# Include additional CMake files for flags, components, and files
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/flags.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/components.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/files.cmake)

# Add sources to executable/library
target_sources(${PROJECT_NAME} PRIVATE
  # Project files (main.c, startup, syscall.c and sysmem.c are already
  # listed by the extension in cmake/files.cmake — do not repeat them)
  ${CMAKE_SOURCE_DIR}/Core/Src/stm32f4xx_it.c
  ${CMAKE_SOURCE_DIR}/Core/Src/system_stm32f4xx.c
  ${CMAKE_SOURCE_DIR}/Core/common/system.c
  ${CMAKE_SOURCE_DIR}/Core/common/heartbeat.c
  ${CMAKE_SOURCE_DIR}/Core/common/uart_link.c
  ${CMAKE_SOURCE_DIR}/Core/common/cmd_parser.c
  ${CMAKE_SOURCE_DIR}/Core/common/commands.c
  ${CMAKE_SOURCE_DIR}/Core/common/mco.c
  ${CMAKE_SOURCE_DIR}/Core/common/adc_acq.c
  ${CMAKE_SOURCE_DIR}/Core/common/adc_dump.c
  ${CMAKE_SOURCE_DIR}/Core/common/adc_analysis.c
  ${CMAKE_SOURCE_DIR}/Core/common/i2c_bus.c
  ${CMAKE_SOURCE_DIR}/Core/common/ds1307.c
  ${CMAKE_SOURCE_DIR}/Core/common/cmd_rtc.c
  ${CMAKE_SOURCE_DIR}/Core/common/rgb_led.c
  ${CMAKE_SOURCE_DIR}/Core/common/cmd_rgb.c
  ${CMAKE_SOURCE_DIR}/Core/common/ssd1306.c
  ${CMAKE_SOURCE_DIR}/Core/common/font8.c
  ${CMAKE_SOURCE_DIR}/Core/common/font12.c
  ${CMAKE_SOURCE_DIR}/Core/common/display_ui.c
  ${CMAKE_SOURCE_DIR}/Core/common/joystick.c
  ${CMAKE_SOURCE_DIR}/Core/common/cmd_joy.c
  ${CMAKE_SOURCE_DIR}/Core/common/button.c
  ${CMAKE_SOURCE_DIR}/Core/app/app.c

  # Drivers HAL: una línea por archivo
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_flash.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr.c

  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_adc.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_adc_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_usart.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_uart.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_i2c.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_i2c_ex.c

)

# Add include directories
target_include_directories(${PROJECT_NAME} PRIVATE
  # User defined include directories
  ${CMSIS_ROOT}/Drivers/CMSIS/Core/Include # Estas son las rutas de los archivos de cabecera del CMSIS, para los procesadores Cortex M4
  ${CMSIS_ROOT}/Drivers/CMSIS/Device/ST/STM32F4xx/Include # Estas son las rutas de los archivos de cabecera del CMSIS y del dispositivo STM32F4xx
  
  # User defined include directories
  ${CMAKE_SOURCE_DIR}/Core/Inc # stm32f4xx_hal_conf.h
  ${CMSIS_ROOT}/Drivers/STM32F4xx_HAL_Driver/Inc # HAL headers ← new

  ${CMAKE_SOURCE_DIR}/Core/common
)

# Compiler options
target_compile_options(${PROJECT_NAME} PRIVATE
  # User defined compiler options
)

# Add additional defined symbols
target_compile_definitions(${PROJECT_NAME} PRIVATE
  # Add additional defined symbols here
  STM32F411xE 
)

# Linker options
target_link_options(${PROJECT_NAME} PRIVATE 
  # User defined linker options
)

# Add additional linker search directories
target_link_directories(${PROJECT_NAME} PRIVATE
  # Add additional linker search directories here
)

# Add additional linker libraries
target_link_libraries(${PROJECT_NAME} PRIVATE
  # Add additional linker libraries here
  m # sinf(): -lm debe ir después de los objetos (los flags de la extensión lo ponen antes)
)
