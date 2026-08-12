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
#define FRECUENCIA_PARPADEO   500    // ms (parpadeo de 2 Hz)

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

/* === Private variable definitions ============================================================ */

static board_t board;
static clock_t reloj;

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
        tiempo_f1_presionado++;
        if (tiempo_f1_presionado >= TIEMPO_PULSACION_3S && 
           (modo_actual == MODO_NORMAL || modo_actual == MODO_SIN_AJUSTAR)) {
            ClockGetCurrentTime(reloj, hora_trabajo);
            modo_actual = MODO_MINUTOS_RELOJ;
            tiempo_f1_presionado = 0;
        }
    } else {
        tiempo_f1_presionado = 0;
    }

    // Detección de F2 sostenido 3 segundos -> Ajustar Alarma
    if (DigitalInputGetState(board->f2)) {
        tiempo_f2_presionado++;
        if (tiempo_f2_presionado >= TIEMPO_PULSACION_3S && modo_actual == MODO_NORMAL) {
            ClockGetAlarm(reloj, hora_trabajo);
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
            ClockSetupCurrentTime(reloj, hora_trabajo);
            reloj_configurado = true; // <-- HORA VÁLIDA
            modo_actual = MODO_NORMAL;
        } else if (modo_actual == MODO_MINUTOS_ALARMA) {
            modo_actual = MODO_HORAS_ALARMA;
        } else if (modo_actual == MODO_HORAS_ALARMA) {
            ClockSetupAlarm(reloj, hora_trabajo);
            modo_actual = MODO_NORMAL;
        } else if (modo_actual == MODO_NORMAL) {
            hora_t alarm_current;
            ClockGetAlarm(reloj, alarm_current);
            ClockToggleAlarm(reloj, true); // Activa alarma
        } else if (modo_actual == MODO_ALARMA_SONANDO) {
            ClockSnoozeAlarm(reloj, 5); // Posponer 5 minutos
            modo_actual = MODO_NORMAL;
        }
    }

    // Tecla Cancelar
    if (DigitalInputHasActivated(board->cancel)) {
    tecla_presionada = true;
    
    if (modo_actual == MODO_MINUTOS_RELOJ || modo_actual == MODO_HORAS_RELOJ) {
        // Evaluamos el rombo del diagrama: ¿Tenía hora válida previa?
        if (reloj_configurado) {
            modo_actual = MODO_NORMAL;
        } else {
            modo_actual = MODO_SIN_AJUSTAR; // Volver a hacer parpadear todo
        }
        } 
        else if (modo_actual == MODO_MINUTOS_ALARMA || modo_actual == MODO_HORAS_ALARMA) {
            modo_actual = MODO_NORMAL;
        } 
        else if (modo_actual == MODO_NORMAL) {
            ClockToggleAlarm(reloj, false);
        } 
        else if (modo_actual == MODO_ALARMA_SONANDO) {
            ClockToggleAlarm(reloj, true);
            modo_actual = MODO_NORMAL;
        }
    }

    // Control de Timeout por inactividad (30 segundos)
    if (tecla_presionada) {
        contador_inactividad = 0;
    } else if (modo_actual != MODO_NORMAL && modo_actual != MODO_SIN_AJUSTAR) {
        contador_inactividad++;
        if (contador_inactividad >= TIMEOUT_INACTIVIDAD) {
        contador_inactividad = 0;
        
        // Evalúa el rombo al vencer el tiempo
            if (reloj_configurado) {
                modo_actual = MODO_NORMAL;
            } else {
                modo_actual = MODO_SIN_AJUSTAR;
            }
        }
    }
}

/* === Public function implementation ========================================================== */

int main(void) {
    board = BoardCreate();
    reloj = ClockCreate(TICKS_POR_SEGUNDO, ManejadorAlarma);

    while (true) {
        ClockTick(reloj);
        ProcesarTeclas();
        ActualizarPantalla();
        ActualizarModoPantalla();

        // Demora de refresco para la multiplexación del display
        for (int index = 0; index < 10; index++) {
            for (int delay = 0; delay < 1645; delay++) {
                __asm("NOP");
            }
            DisplayRefresh(board->display);
        }
    }
}

/* === End of documentation ==================================================================== */
