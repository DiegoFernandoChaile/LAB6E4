#include "unity.h"
#include "clock.h"

static const hora_t INITIAL_TIME = {0, 0, 0, 0, 0, 0};

static bool alarma_activada = false;

static void FakeAlarmHandler(clock_t clock) {
    alarma_activada = true;
}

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
void test_ajustar_hora_valida(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t NUEVA_HORA = {1, 4, 3, 0, 0, 0}; // 14:30:00 en BCD
    hora_t hora_actual;
    bool es_valida;

    TEST_ASSERT_TRUE(ClockSetupCurrentTime(reloj, NUEVA_HORA));
    es_valida = ClockGetCurrentTime(reloj, hora_actual);

    TEST_ASSERT_TRUE(es_valida);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(NUEVA_HORA, hora_actual, 6);
}


// Test 3: La librería deberá permitir la configuración, una vez al inicio, de la cantidad de veces por
// segundo que se llamará a la función para mantener la hora actualizada.
void test_avanzar_un_segundo_segun_ticks_por_segundo(void) {
    const uint8_t TICKS_POR_SEGUNDO = 5;
    clock_t reloj = ClockCreate(TICKS_POR_SEGUNDO, NULL);
    const hora_t HORA_INICIAL = {1, 2, 3, 0, 0, 0}; // 12:30:00
    const hora_t HORA_ESPERADA = {1, 2, 3, 0, 0, 1}; // 12:30:01
    hora_t hora_actual;

    ClockSetupCurrentTime(reloj, HORA_INICIAL);

    // Llamamos 4 veces a ClockTick (todavía no debe avanzar el segundo)
    for (int i = 0; i < TICKS_POR_SEGUNDO - 1; i++) {
        ClockTick(reloj);
    }
    ClockGetCurrentTime(reloj, hora_actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_INICIAL, hora_actual, 6);

    // La 5ta llamada cumple el segundo exacto, por lo que la hora debe cambiar
    ClockTick(reloj);
    ClockGetCurrentTime(reloj, hora_actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_ESPERADA, hora_actual, 6);
}

// Test 4: Avanzar un segundo en :09 produce el desborde BCD a :10 segundos
void test_desborde_de_unidades_a_decenas_de_segundo(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t HORA_INICIAL = {1, 2, 3, 0, 0, 9};  // 12:30:09
    const hora_t HORA_ESPERADA = {1, 2, 3, 0, 1, 0}; // 12:30:10
    hora_t hora_actual;

    ClockSetupCurrentTime(reloj, HORA_INICIAL);
    ClockTick(reloj); // Avanza 1 segundo
    
    ClockGetCurrentTime(reloj, hora_actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_ESPERADA, hora_actual, 6);
}

// Test 5: Avanzar un segundo en :59 produce el desborde BCD a minutos (:01:00)
void test_desborde_de_segundos_a_minutos(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t HORA_INICIAL = {1, 2, 3, 0, 5, 9};  // 12:30:59
    const hora_t HORA_ESPERADA = {1, 2, 3, 1, 0, 0}; // 12:31:00
    hora_t hora_actual;

    ClockSetupCurrentTime(reloj, HORA_INICIAL);
    ClockTick(reloj); // Avanza 1 segundo

    ClockGetCurrentTime(reloj, hora_actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_ESPERADA, hora_actual, 6);
}

// Test 6: Avanzar un segundo en 23:59:59 reinicia el reloj a 00:00:00 (desborde de 24 hs)
void test_desborde_de_24_horas_reinicia_a_cero(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t HORA_INICIAL = {2, 3, 5, 9, 5, 9};
    const hora_t HORA_ESPERADA = {0, 0, 0, 0, 0, 0};
    hora_t hora_actual;

    ClockSetupCurrentTime(reloj, HORA_INICIAL);
    ClockTick(reloj);

    ClockGetCurrentTime(reloj, hora_actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_ESPERADA, hora_actual, 6);
}

// Test 7: Configurar y recuperar la hora de la alarma
void test_configurar_y_consultar_alarma(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t HORA_ALARMA = {1, 2, 3, 0, 0, 0}; // 12:30:00
    hora_t alarma_guardada;
    bool estado;

    TEST_ASSERT_TRUE(ClockSetupAlarm(reloj, HORA_ALARMA));
    estado = ClockGetAlarm(reloj, alarma_guardada);

    TEST_ASSERT_TRUE(estado);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_ALARMA, alarma_guardada, 6);
}

// Test 8: Habilitar y deshabilitar la alarma
void test_habilitar_y_deshabilitar_alarma(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t HORA_ALARMA = {1, 2, 3, 0, 0, 0};
    hora_t alarma_guardada;

    ClockSetupAlarm(reloj, HORA_ALARMA);
    TEST_ASSERT_TRUE(ClockGetAlarm(reloj, alarma_guardada));

    TEST_ASSERT_TRUE(ClockToggleAlarm(reloj, false));
    TEST_ASSERT_FALSE(ClockGetAlarm(reloj, alarma_guardada));

    TEST_ASSERT_TRUE(ClockToggleAlarm(reloj, true));
    TEST_ASSERT_TRUE(ClockGetAlarm(reloj, alarma_guardada));
}

// Test 9: Activar el callback de la alarma al coincidir la hora actual con la alarma
void test_suena_alarma_en_hora(void) {
    clock_t reloj = ClockCreate(1, FakeAlarmHandler);
    const hora_t HORA_INICIAL = {1, 2, 2, 9, 5, 9}; // 12:29:59
    const hora_t HORA_ALARMA  = {1, 2, 3, 0, 0, 0}; // 12:30:00

    alarma_activada = false;

    ClockSetupCurrentTime(reloj, HORA_INICIAL);
    ClockSetupAlarm(reloj, HORA_ALARMA);

    ClockTick(reloj);

    TEST_ASSERT_TRUE(alarma_activada);
}

// Test 10: No activar la alarma si esta se encuentra desactivada
void test_no_suena_alarma_si_esta_desactivada(void) {
    clock_t reloj = ClockCreate(1, FakeAlarmHandler);
    const hora_t HORA_INICIAL = {1, 2, 2, 9, 5, 9};
    const hora_t HORA_ALARMA  = {1, 2, 3, 0, 0, 0};

    alarma_activada = false;

    ClockSetupCurrentTime(reloj, HORA_INICIAL);
    ClockSetupAlarm(reloj, HORA_ALARMA);
    ClockToggleAlarm(reloj, false); // Desactivamos la alarma

    ClockTick(reloj);

    TEST_ASSERT_FALSE(alarma_activada);
}

// Test 11: Posponer la alarma 5 minutos
void test_posponer_alarma(void) {
    clock_t reloj = ClockCreate(1, NULL);
    const hora_t HORA_ALARMA = {1, 2, 3, 0, 0, 0};  // 12:30:00
    const hora_t HORA_ESPERADA = {1, 2, 3, 5, 0, 0}; // 12:35:00
    hora_t alarma_guardada;

    ClockSetupAlarm(reloj, HORA_ALARMA);
    
    // Posponemos 5 minutos
    TEST_ASSERT_TRUE(ClockSnoozeAlarm(reloj, 5));

    // Verificamos que la nueva hora de alarma sea 12:35:00
    ClockGetAlarm(reloj, alarma_guardada);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(HORA_ESPERADA, alarma_guardada, 6);
}