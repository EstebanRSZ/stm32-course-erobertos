// Core/common/app.h — las dos funciones que toda etapa provee
#ifndef APP_H // Guarda de inclusión: si APP_H no existe, se procesa el archivo
#define APP_H // Marca el archivo como ya incluido

void app_init(void); // Se llama una vez, cuando el reloj y el heartbeat ya están corriendo
void app_loop(void); // Se llama indefinidamente desde el lazo while (1) de main()

#endif // APP_H
