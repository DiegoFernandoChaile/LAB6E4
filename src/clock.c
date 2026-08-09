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

/** @file clock.c
 ** @brief Implementación del reloj digital
 **/

/* === Headers files inclusions ================================================================ */

#include "clock.h"
#include <string.h>
#include <stdlib.h>
#include <stddef.h>

/* === Macros definitions ====================================================================== */

/* === Private data type declarations ========================================================== */

struct clock_s {
    hora_t current_time;
    hora_t alarm_time;
    bool valid_time;
    bool alarm_enabled;
    unsigned int ticks_per_second;
    unsigned int tick_count;
    clock_alarm_handler_t alarm_handler;
};

/* === Private function declarations =========================================================== */

static void ClockIncrementTime(clock_t clock);

/* === Private variable definitions ============================================================ */

/* === Public variable definition  ============================================================= */

/* === Private function definitions ============================================================ */

static void ClockIncrementTime(clock_t clock) {
    static const uint8_t LIMITES[] = {2, 9, 5, 9, 5, 9};

    clock->current_time[5]++;

    for (int i = 5; i > 0; i--) {
        if (clock->current_time[i] > LIMITES[i]) {
            clock->current_time[i] = 0;
            clock->current_time[i - 1]++;
        }
    }

    if (clock->current_time[0] >= 2 && clock->current_time[1] >= 4) {
        memset(clock->current_time, 0, sizeof(hora_t));
    }
}

/* === Public function implementation ========================================================== */

clock_t ClockCreate(unsigned int ticks_per_second, clock_alarm_handler_t alarm_handler) {
clock_t self = malloc(sizeof(struct clock_s));
    if (self != NULL) {
        memset(self->current_time, 0, sizeof(hora_t));
        self->valid_time = false;
        self->ticks_per_second = ticks_per_second;
        self->tick_count = 0;
        self->alarm_handler = alarm_handler;
    }
    return self;
}

bool ClockGetCurrentTime(clock_t clock, hora_t current_time) {
if (clock == NULL || current_time == NULL) {
        return false;
    }

    if (!clock->valid_time) {
        memset(current_time, 0, sizeof(hora_t));
        return false;
    }

    memcpy(current_time, clock->current_time, sizeof(hora_t));
    return true;
}

bool ClockSetupCurrentTime(clock_t clock, const hora_t new_time) {
    if (clock == NULL || new_time == NULL) {
        return false;
    }

    memcpy(clock->current_time, new_time, sizeof(hora_t));
    clock->valid_time = true;
    clock->tick_count = 0;
    return true;
}

void ClockTick(clock_t clock) {
    if (clock == NULL || !clock->valid_time || clock->ticks_per_second == 0) {
        return;
    }

    clock->tick_count++;
    if (clock->tick_count >= clock->ticks_per_second) {
        clock->tick_count = 0;
        ClockIncrementTime(clock);

        if (clock->alarm_enabled && clock->alarm_handler != NULL) {
            if (memcmp(clock->current_time, clock->alarm_time, sizeof(hora_t)) == 0) {
                clock->alarm_handler(clock);
            }
        }
    }
}

bool ClockSetupAlarm(clock_t clock, const hora_t alarm_time) {
    if (clock == NULL || alarm_time == NULL) {
        return false;
    }

    memcpy(clock->alarm_time, alarm_time, sizeof(hora_t));
    clock->alarm_enabled = true;
    return true;
}

bool ClockGetAlarm(clock_t clock, hora_t alarm_time) {
    if (clock == NULL || alarm_time == NULL) {
        return false;
    }

    memcpy(alarm_time, clock->alarm_time, sizeof(hora_t));
    return clock->alarm_enabled;
}

bool ClockToggleAlarm(clock_t clock, bool enable) {
if (clock == NULL) {
        return false;
    }

    clock->alarm_enabled = enable;
    return true;
}

bool ClockSnoozeAlarm(clock_t clock, uint8_t minutes) {
    if (clock == NULL || minutes == 0) {
        return false;
    }

    // Convertimos las decenas y unidades BCD de minutos a un entero decimal
    uint8_t min_decimal = clock->alarm_time[2] * 10 + clock->alarm_time[3];
    min_decimal += minutes;

    // Si supera los 60 minutos, acarreamos a la hora
    if (min_decimal >= 60) {
        uint8_t horas_a_sumar = min_decimal / 60;
        min_decimal %= 60;

        uint8_t hs_decimal = clock->alarm_time[0] * 10 + clock->alarm_time[1];
        hs_decimal = (hs_decimal + horas_a_sumar) % 24;

        clock->alarm_time[0] = hs_decimal / 10;
        clock->alarm_time[1] = hs_decimal % 10;
    }

    // Guardamos los nuevos minutos en formato BCD
    clock->alarm_time[2] = min_decimal / 10;
    clock->alarm_time[3] = min_decimal % 10;

    return true;
}
/* === End of documentation ==================================================================== */
