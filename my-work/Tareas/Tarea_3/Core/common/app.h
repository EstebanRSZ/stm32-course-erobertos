/* Core/common/app.h — las dos funciones que toda etapa provee */
#ifndef APP_H
#define APP_H

void app_init(void);   /* se llama una vez, cuando el reloj y el heartbeat ya están corriendo */
void app_loop(void);   /* se llama indefinidamente desde el lazo while (1) de main() */

#endif