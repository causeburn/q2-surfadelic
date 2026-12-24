#ifndef SYNTH_H
#define SYNTH_H
#include <stdint.h>
#define SYNTH_RATE 48000            /* the music's own rate */
int synth_init(const char *mp3_path);   /* 0 when the music can't be read; the rest still plays */
void synth_sfx(int id);
void synth_restart_music(void);
void synth_mix(int16_t *out, int frames, int mode, int music, float sea, float gain);
#endif
