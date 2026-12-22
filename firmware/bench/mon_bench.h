// Pomiar cykli silnika na STM32H7S (licznik DWT). Wywolanie z main.c po konfiguracji zegara i cache.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    // Cykle na probke stereo.
    float osc1;        // 1 glos unisono
    float osc2;        // 2 glosy
    float osc8;        // 8 glosow
    float filter12;    // filtr LP12 stereo
    float filter24;    // filtr LP24 stereo
    float note_heavy;  // 4 oscylatory x 8 + 2 filtry LP24 (najciezsza nuta)
    float per_voice;   // koszt jednego glosu: (osc8 - osc2) / 6
    float table_ms;    // czas budowy tablic fal, ms przy 600 MHz
    float checksum;    // tylko po to, zeby kompilator nie usunal obliczen
} mon_bench_result;

extern volatile mon_bench_result g_mon_bench;   // podglad w debuggerze (Live Expressions)
void mon_bench_run(void);

#ifdef __cplusplus
}
#endif
