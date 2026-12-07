// Core/common/app.h — las dos funciones que toda etapa provee

/* -
 * Es el punto de entrada de la aplicación. main() llama una vez a app_init() para
 * preparar los periféricos y repite app_loop() para ejecutar la máquina de estados.
 */

#ifndef APP_H // Guarda de inclusión: si APP_H no existe, se procesa el archivo
#define APP_H // Marca el archivo como ya incluido

void app_init(void); // Se llama una vez, después de configurar el reloj del sistema
void app_loop(void); // Se llama indefinidamente desde el lazo while (1) de main()

#endif // APP_H
