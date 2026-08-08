#include "unity.h"
#include "clock.h"

static const hora_t INITIAL_TIME = {0, 0, 0, 0, 0, 0};

// Test 1: Al inicializar el reloj esta en 00:00 y con hora invalida
void test_reloj_inicia_invalido(void) {
    clock_t reloj;
    hora_t hora_actual = {1,2,3,4,5,6};
    bool es_valida;

    reloj = ClockCreate(1, NULL);
    es_valida = ClockGetCurrentTime(reloj, hora_actual);
    TEST_ASSERT_FALSE(es_valida);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(INITIAL_TIME, hora_actual, 6);
}

// Test 2:La librería deberá proporcionar una función para ajustar la hora actual.