/*********************************************************************************************************************
Copyright 2016-2026, Electronica IV
Facultad de Ciencias Exactas y Tecnologia
Universidad Nacional de Tucuman

Copyright 2016-2026, Chaile Diego Fernando <chailediegofernando@gmail.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

SPDX-License-Identifier: MIT
*************************************************************************************************/

/** @file main.c
 ** @brief Plantilla para la creación de archivos de código fuente en lenguaje C
 **/

/* === Headers files inclusions ================================================================ */

#ifndef EDU_CIAA_NXP
#error "This program can only be compiled for the EDU-CIAA-NXP board"
#endif

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "timers.h"
#include "semphr.h"

#include "bsp.h"
#include "digital.h"
#include "screen.h"
#include "clock.h"
#include "poncho.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* === Macros definitions ====================================================================== */

#define TICKS_POR_SEGUNDO     1000
#define TIEMPO_PULSACION_3S   3000   // 3000 ms = 3 segundos
#define TIMEOUT_INACTIVIDAD   30000  // 30000 ms = 30 segundos
#define FRECUENCIA_PARPADEO   200    // ms (parpadeo de 2 Hz)

/* === Private data type declarations ========================================================== */

typedef enum {
    MODO_SIN_AJUSTAR,       // Reloj no configurado
    MODO_NORMAL,            // Modo normal mostrando hora y min
    MODO_MINUTOS_RELOJ,     // Ajuste de minutos del reloj
    MODO_HORAS_RELOJ,       // Ajuste de horas del reloj
    MODO_MINUTOS_ALARMA,    // Ajuste de minutos de alarma
    MODO_HORAS_ALARMA,      // Ajuste de horas de alarma
    MODO_ALARMA_SONANDO     // Alarma activada/sonando
} modo_t;

/* === Private function declarations =========================================================== */

static void ManejadorAlarma(clock_t clock);
static void ModificarDigitosBCD(uint8_t * decenas, uint8_t * unidades, int8_t incremento, uint8_t maximo);
static void ActualizarPantalla(void);
static void ActualizarModoPantalla(void);
static void ProcesarTeclas(void);

//Tareas de FreeRTOS
static void TareaSysTick(void *pvParameters);
static void TareaTeclado(void *pvParameters);
static void TareaPantalla(void *pvParameters);

/* === Hook de Desbordamiento de Pila (Stack Overflow) ====================== */

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    /* Si el programa entra acá, una tarea superó su límite de RAM.
     * Podés apagar interrupciones o hacer titilar un LED de error de la placa */
    (void)xTask;
    (void)pcTaskName;

    for (;;) {
        // Bucle infinito de seguridad
    }
}

/* === Private variable definitions ============================================================ */

static board_t board;
static clock_t reloj;
static SemaphoreHandle_t xMutexReloj = NULL;

static modo_t modo_actual = MODO_SIN_AJUSTAR;
static modo_t modo_anterior = (modo_t)-1;
static hora_t hora_trabajo; // Buffer temporal de edición BCD
static uint32_t contador_inactividad = 0;
static uint32_t tiempo_f1_presionado = 0;
static uint32_t tiempo_f2_presionado = 0;
static bool alarma_sonando = false;
static bool reloj_configurado = false;

/* === Public variable definition  ============================================================= */

/* === Private function definitions ============================================================ */

/**
 * @brief Callback de disparo de alarma invocado por la librería clock.c
 */
static void ManejadorAlarma(clock_t clock) {
    (void)clock;
    alarma_sonando = true;
    modo_actual = MODO_ALARMA_SONANDO;
}

/**
 * @brief Incrementa o mecrementa minutos o horas BCD con rollover
 */
static void ModificarDigitosBCD(uint8_t * decenas, uint8_t * unidades, int8_t incremento, uint8_t maximo) {
    int8_t valor = (*decenas) * 10 + (*unidades) + incremento;

    if (valor >= maximo) {
        valor = 0;
    } else if (valor < 0) {
        valor = maximo - 1;
    }

    *decenas = (uint8_t)(valor / 10);
    *unidades = (uint8_t)(valor % 10);
}

/**
 * @brief Actualiza la visualización de los valores BCD y los puntos
 */
static void ActualizarPantalla(void) {
    hora_t hora_mostrar;
    uint8_t entrada_bcd[4];

    // 1. Cargar valores BCD
    if (modo_actual == MODO_MINUTOS_RELOJ || modo_actual == MODO_HORAS_RELOJ ||
        modo_actual == MODO_MINUTOS_ALARMA || modo_actual == MODO_HORAS_ALARMA) {
        entrada_bcd[0] = hora_trabajo[0];
        entrada_bcd[1] = hora_trabajo[1];
        entrada_bcd[2] = hora_trabajo[2];
        entrada_bcd[3] = hora_trabajo[3];
    } else {
        ClockGetCurrentTime(reloj, hora_mostrar);
        entrada_bcd[0] = hora_mostrar[0];
        entrada_bcd[1] = hora_mostrar[1];
        entrada_bcd[2] = hora_mostrar[2];
        entrada_bcd[3] = hora_mostrar[3];
    }

    // 2. Escribir BCD base
    DisplayWriteBCD(board->display, entrada_bcd, sizeof(entrada_bcd));

    // 3. Control de Puntos Decimales
    if (modo_actual == MODO_MINUTOS_ALARMA || modo_actual == MODO_HORAS_ALARMA) {
        // En ajuste de alarma: todos los puntos encendidos
        DisplayToggleDots(board->display, 0, 3);
    } else {
        // Punto dígito 3 ("mas significativo"): Alarma activa/inactiva
        hora_t alarma_dummy;
        if (ClockGetAlarm(reloj, alarma_dummy)) {
            DisplayToggleDots(board->display, 0, 0);
        }

        // Punto dígito 1: Parpadeo 1 Hz en MODO_NORMAL
        if (modo_actual == MODO_NORMAL) {
            static uint32_t refrescos = 0;
            refrescos++;

            if ((refrescos / 500) % 2 == 0) {
                DisplayToggleDots(board->display, 1, 1);
            }
        }
    }
}

/**
 * @brief Configura el parpadeo de los dígitos SOLO cuando la FSM cambia de modo
 */
static void ActualizarModoPantalla(void) {
    if (modo_actual != modo_anterior) {
        modo_anterior = modo_actual;

        switch (modo_actual) {
            case MODO_SIN_AJUSTAR:
                // Parpadean todos los dígitos
                DisplayFlashDigits(board->display, 0, 3, FRECUENCIA_PARPADEO);
                break;

            case MODO_ALARMA_SONANDO:
                // Parpadean todos los dígitos a 5 Hz
                DisplayFlashDigits(board->display, 0, 3, 200);
                break; 

            case MODO_MINUTOS_RELOJ:
            case MODO_MINUTOS_ALARMA:
                // Parpadean solo minutos (dígitos 2 y 3)
                DisplayFlashDigits(board->display, 2, 3, FRECUENCIA_PARPADEO);
                break;

            case MODO_HORAS_RELOJ:
            case MODO_HORAS_ALARMA:
                // Parpadean solo horas (dígitos 0 y 1)
                DisplayFlashDigits(board->display, 0, 1, FRECUENCIA_PARPADEO);
                break;

            default:
                // Apaga el parpadeo de los dígitos en modo normal o sonando
                DisplayFlashDigits(board->display, 0, 3, 0);
                break;
        }
    }
}

/**
 * @brief Procesa la entrada de teclas y transiciones de la FSM
 */
static void ProcesarTeclas(void) {
    bool tecla_presionada = false;

    // Detección de F1 sostenido 3 segundos -> Ajustar Hora
if (DigitalInputGetState(board->f1)) {
        tiempo_f1_presionado += 10;
        if (tiempo_f1_presionado >= TIEMPO_PULSACION_3S && 
           (modo_actual == MODO_NORMAL || modo_actual == MODO_SIN_AJUSTAR)) {
            
            // Solo pedimos Mutex para leer la hora actual
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockGetCurrentTime(reloj, hora_trabajo);
                xSemaphoreGive(xMutexReloj);
            }
            modo_actual = MODO_MINUTOS_RELOJ;
            tiempo_f1_presionado = 0;
        }
    } else {
        tiempo_f1_presionado = 0;
    }

    // Detección de F2 sostenido 3 segundos -> Ajustar Alarma
    if (DigitalInputGetState(board->f2)) {
        tiempo_f2_presionado += 10;
        if (tiempo_f2_presionado >= TIEMPO_PULSACION_3S && modo_actual == MODO_NORMAL) {
            
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockGetAlarm(reloj, hora_trabajo);
                xSemaphoreGive(xMutexReloj);
            }
            modo_actual = MODO_MINUTOS_ALARMA;
            tiempo_f2_presionado = 0;
        }
    } else {
        tiempo_f2_presionado = 0;
    }

    // Tecla F4: Incrementar
    if (DigitalInputHasActivated(board->f4)) {
        tecla_presionada = true;
        if (modo_actual == MODO_MINUTOS_RELOJ || modo_actual == MODO_MINUTOS_ALARMA) {
            ModificarDigitosBCD(&hora_trabajo[2], &hora_trabajo[3], 1, 60);
        } else if (modo_actual == MODO_HORAS_RELOJ || modo_actual == MODO_HORAS_ALARMA) {
            ModificarDigitosBCD(&hora_trabajo[0], &hora_trabajo[1], 1, 24);
        }
    }

    // Tecla F3: Decrementar
    if (DigitalInputHasActivated(board->f3)) {
        tecla_presionada = true;
        if (modo_actual == MODO_MINUTOS_RELOJ || modo_actual == MODO_MINUTOS_ALARMA) {
            ModificarDigitosBCD(&hora_trabajo[2], &hora_trabajo[3], -1, 60);
        } else if (modo_actual == MODO_HORAS_RELOJ || modo_actual == MODO_HORAS_ALARMA) {
            ModificarDigitosBCD(&hora_trabajo[0], &hora_trabajo[1], -1, 24);
        }
    }

    // Tecla Aceptar
    if (DigitalInputHasActivated(board->accept)) {
        tecla_presionada = true;
        if (modo_actual == MODO_MINUTOS_RELOJ) {
            modo_actual = MODO_HORAS_RELOJ;
        } else if (modo_actual == MODO_HORAS_RELOJ) {
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockSetupCurrentTime(reloj, hora_trabajo);
                xSemaphoreGive(xMutexReloj);
            }
            reloj_configurado = true;
            modo_actual = MODO_NORMAL;
        } else if (modo_actual == MODO_MINUTOS_ALARMA) {
            modo_actual = MODO_HORAS_ALARMA;
        } else if (modo_actual == MODO_HORAS_ALARMA) {
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockSetupAlarm(reloj, hora_trabajo);
                xSemaphoreGive(xMutexReloj);
            }
            modo_actual = MODO_NORMAL;
        } else if (modo_actual == MODO_NORMAL) {
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockToggleAlarm(reloj, true);
                xSemaphoreGive(xMutexReloj);
            }
        } else if (modo_actual == MODO_ALARMA_SONANDO) {
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockSnoozeAlarm(reloj, 5);
                xSemaphoreGive(xMutexReloj);
            }
            modo_actual = MODO_NORMAL;
        }
    }

    // Tecla Cancelar
    if (DigitalInputHasActivated(board->cancel)) {
        tecla_presionada = true;
        if (modo_actual == MODO_MINUTOS_RELOJ || modo_actual == MODO_HORAS_RELOJ) {
            modo_actual = reloj_configurado ? MODO_NORMAL : MODO_SIN_AJUSTAR;
        } 
        else if (modo_actual == MODO_MINUTOS_ALARMA || modo_actual == MODO_HORAS_ALARMA) {
            modo_actual = MODO_NORMAL;
        } 
        else if (modo_actual == MODO_NORMAL) {
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockToggleAlarm(reloj, false);
                xSemaphoreGive(xMutexReloj);
            }
        } 
        else if (modo_actual == MODO_ALARMA_SONANDO) {
            if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
                ClockToggleAlarm(reloj, true);
                xSemaphoreGive(xMutexReloj);
            }
            modo_actual = MODO_NORMAL;
        }
    }

    // Control de Timeout por inactividad (30 segundos)
    if (tecla_presionada) {
        contador_inactividad = 0;
    } else if (modo_actual != MODO_NORMAL && modo_actual != MODO_SIN_AJUSTAR) {
        contador_inactividad += 10;
        if (contador_inactividad >= TIMEOUT_INACTIVIDAD) {
            contador_inactividad = 0;
            modo_actual = reloj_configurado ? MODO_NORMAL : MODO_SIN_AJUSTAR;
        }
    }
}

/* === Tareas FreeRTOS ========================================================================= */

// Tarea 1: Avanza 1 milisegundo en el reloj (Alta Prioridad)
static void TareaSysTick(void *pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriodo = pdMS_TO_TICKS(1000 / TICKS_POR_SEGUNDO); // 1 ms

    for (;;) {
        vTaskDelayUntil(&xLastWakeTime, xPeriodo);
        if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(5)) == pdTRUE) {
            ClockTick(reloj);
            xSemaphoreGive(xMutexReloj);
        }
    }
}

// Tarea 2: Muestreo de botones y Maquina de Estados (Prioridad Media)
static void TareaTeclado(void *pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriodo = pdMS_TO_TICKS(10);

    for (;;) {
        vTaskDelayUntil(&xLastWakeTime, xPeriodo);
        ProcesarTeclas(); // Ya no encierra todo en un Mutex gigante
    }
}

// Tarea 3: Multiplexación del Display (Prioridad Normal)
static void TareaPantalla(void *pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriodo = pdMS_TO_TICKS(1); // 1 ms para evitar parpadeos visuales

    for (;;) {
        vTaskDelayUntil(&xLastWakeTime, xPeriodo);

        // Toma el mutex SOLO para actualizar la estructura de datos a mostrar
        if (xSemaphoreTake(xMutexReloj, pdMS_TO_TICKS(2)) == pdTRUE) {
            ActualizarPantalla();
            ActualizarModoPantalla();
            xSemaphoreGive(xMutexReloj);
        }

        // El refresco físico del multiplexado se hace fuera del Mutex
        DisplayRefresh(board->display);
    }
}

/* === Public function implementation ========================================================== */

int main(void) {
    board = BoardCreate();
    reloj = ClockCreate(TICKS_POR_SEGUNDO, ManejadorAlarma);
    xMutexReloj = xSemaphoreCreateMutex();

    if (reloj != NULL && xMutexReloj != NULL) {
        BaseType_t res1, res2, res3;

        // 2. Crear las 3 Tareas de FreeRTOS
        res1 = xTaskCreate(TareaSysTick,  "SysTick",  configMINIMAL_STACK_SIZE * 2, NULL, tskIDLE_PRIORITY + 3, NULL);
        res2 = xTaskCreate(TareaTeclado,  "Teclado",  configMINIMAL_STACK_SIZE * 2, NULL, tskIDLE_PRIORITY + 2, NULL);
        res3 = xTaskCreate(TareaPantalla, "Pantalla", configMINIMAL_STACK_SIZE * 2, NULL, tskIDLE_PRIORITY + 1, NULL);

        if (res1 == pdPASS && res2 == pdPASS && res3 == pdPASS) {
            vTaskStartScheduler(); // Arranca el RTOS
        }
    }

    // Si llegó hasta acá, faltó memoria RAM para el Scheduler o las Tareas
    while (1) {
        // Podés hacer titilar un LED de error de la EDU-CIAA
    }
    return 0;
}
/* === End of documentation ==================================================================== */
