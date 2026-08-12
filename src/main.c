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
#define FRECUENCIA_PARPADEO   250    // ms (parpadeo de 2 Hz / 500 ms ciclo)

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
static void ProcesarTeclas(void);

/* === Private variable definitions ============================================================ */

static board_t board;
static clock_t reloj;

static modo_t modo_actual = MODO_SIN_AJUSTAR;
static hora_t hora_trabajo; // Buffer temporal de edición BCD
static uint32_t contador_inactividad = 0;
static uint32_t tiempo_f1_presionado = 0;
static uint32_t tiempo_f2_presionado = 0;
static bool alarma_sonando = false;

/* === Public variable definition  ============================================================= */

/* === Private function definitions ============================================================ */

/* === Public function implementation ========================================================== */

int main(void) {
    uint8_t entrada[4] = {7, 8, 9, 4};
    uint16_t frecuencia = 0;

    board = BoardCreate();
    DisplayWriteBCD(board->display, entrada, sizeof(entrada));
    while (true) {
        if (DigitalInputHasChanged(board->accept)){
            if (frecuencia == 0) {
                frecuencia = 100;
            } else if (frecuencia == 100){
                frecuencia =250;
            } else {
                frecuencia = 0;
            }
            DisplayFlashDigits(board->display, 0, 3, frecuencia);
        }

        if (DigitalInputHasActivated(board->cancel)){
            DisplayToggleDots(board->display, 0, 3);
        }

        if (DigitalInputHasActivated(board->f1)){
            entrada[3] = (entrada[3] + 1) % 10;
            DisplayWriteBCD(board->display, entrada, sizeof(entrada));
        }

        if (DigitalInputHasActivated(board->f2)){
            entrada[2] = (entrada[2] + 1) % 10;
            DisplayWriteBCD(board->display, entrada, sizeof(entrada));
        }

        if (DigitalInputHasActivated(board->f3)){
            entrada[1] = (entrada[1] + 1) % 10;
            DisplayWriteBCD(board->display, entrada, sizeof(entrada));
        }

        if (DigitalInputHasActivated(board->f4)){
            entrada[0] = (entrada[0] + 1) % 10;
            DisplayWriteBCD(board->display, entrada, sizeof(entrada));
        }

        for (int index = 0; index < 50; index++) {
            for (int delay = 0; delay < 10000; delay++){
                __asm("NOP");
            }
            DisplayRefresh(board->display);
        }
    }
}

/* === End of documentation ==================================================================== */
