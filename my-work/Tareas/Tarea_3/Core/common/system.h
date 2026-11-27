// Core/common/system.h — reloj del sistema y manejo de errores
#ifndef SYSTEM_H // Guarda de inclusión
#define SYSTEM_H // Marca el archivo como ya incluido

void SystemClock_Config(void); // Configura el reloj del sistema (HSI 16 MHz)
void Error_Handler(void); // Deshabilita las interrupciones y se queda en un lazo infinito

#endif // SYSTEM_H
