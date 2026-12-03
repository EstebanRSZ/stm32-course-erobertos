// Core/common/app.h — las dos funciones que toda etapa provee
#ifndef APP_H // Guarda de inclusión: evita incluir el archivo dos veces
#define APP_H

void app_init(void); // Se llama una vez, cuando el reloj y el heartbeat ya están corriendo
void app_loop(void); // Se llama indefinidamente desde el lazo while (1) de main()

#endif // APP_H
