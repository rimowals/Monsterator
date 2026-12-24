#ifndef AUDIO_H
#define AUDIO_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define AUDIO_BLOCK 64u
#define AUDIO_FS    48828.125f
bool     audio_init(void);                 /* false: kodek nie odpowiada */
void     audio_set_main(int db);           /* glosnosc w kodeku, -57..0 dB; nizej = wyciszenie. Petla glowna (I2C). */
void     audio_start(void);                /* od teraz gra silnik */
void     audio_fill(int16_t *lr);          /* AUDIO_BLOCK ramek; wolane z PendSV, pisze engine.cpp */
uint32_t audio_underruns(void);
#ifdef __cplusplus
}
#endif
#endif
