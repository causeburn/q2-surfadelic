/* All the sound, mixed to 48 kHz stereo: the music (an MP3), the hushed surf, splashes and small effects.
 * Same shapes and levels as the mockup, where every effect is a tone or a breath of filtered noise. */
#include "synth.h"
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#include "minimp3.h"

enum { BLOCK = 32, VOICES = 24, SEA = 1 << 17 };
enum { SINE, TRI, SQUARE, HISS };
typedef struct {
    int kind;                       /* waiting while at < 0, free when at >= len */
    int at, len, attack;
    float f, df, v, dv, decay;      /* pitch and level, and their change each block (a factor) */
    float phase, z[4];
} voice;
static voice V[VOICES];
static mp3dec_t dec;
static uint8_t *mp3;
static int mp3_len, mp3_at;
static int16_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int frame_n, frame_at;
static int16_t sea[SEA];
static int sea_at;
static float sea_v, music_v, out_v;
static uint32_t noise = 22222;
static int splash_in = 6 * SYNTH_RATE;

static float white(void) {
    noise ^= noise << 13, noise ^= noise >> 17, noise ^= noise << 5;
    return (float)(int32_t)noise * (1.f / 2147483648.f);
}
static float chance(void) { return white() * .5f + .5f; }

int synth_init(const char *mp3_path) {
    float l = 0;
    for (int i = 0; i < SEA; i++) l = l * .97f + white() * .03f, sea[i] = (int16_t)(clampf(l * 6, -1, 1) * 32767);
    mp3dec_init(&dec);
    FILE *f = fopen(mp3_path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    if (n > 0 && n < 32 << 20 && (mp3 = malloc((size_t)n)) && fread(mp3, 1, (size_t)n, f) == (size_t)n) mp3_len = (int)n;
    fclose(f);
    return mp3_len > 0;
}

static voice *spare(void) {
    voice *old = V;
    for (int i = 0; i < VOICES; i++) {
        if (V[i].at >= V[i].len) return &V[i];
        if (V[i].at > old->at) old = &V[i];
    }
    return old;
}
static void tone(float f, float t, float d, float v, int kind, float f2) {
    voice *o = spare();
    float blocks = d * SYNTH_RATE / BLOCK;
    memset(o, 0, sizeof *o);
    o->kind = kind, o->at = -(int)(t * SYNTH_RATE), o->len = (int)(d * SYNTH_RATE);
    o->f = f, o->df = powf(f2 / f, 1 / blocks), o->v = v, o->dv = powf(.001f / v, 1 / blocks);
}
static void hiss(float d, float v, float f, float f2, float attack) {
    voice *o = spare();
    memset(o, 0, sizeof *o);
    o->kind = HISS, o->len = (int)((d + .3f) * SYNTH_RATE), o->attack = (int)(attack * SYNTH_RATE);
    o->f = f, o->df = powf(f2 / f, BLOCK / (d * SYNTH_RATE)), o->v = v, o->dv = expf(-BLOCK / (d / 4 * SYNTH_RATE));
    o->decay = f2;                  /* where the sweep stops */
}
static void big_splash(void) {
    float v = 60 / 110.f;
    hiss(.7f, .16f * v, 3400, 1500, .09f), hiss(1.6f, .14f * v, 2000, 800, .22f);
    for (int i = 0, n = 3 + (int)(chance() * 4); i < n; i++) {
        float f = 700 + chance() * 900;
        tone(f, .25f + chance() * .7f, .06f, .012f * v, SINE, f * 1.7f);
    }
}
static void run_of(const float *f, int n, float gap, float d, float v, int kind, float up) {
    for (int i = 0; i < n; i++) tone(f[i], (float)i * gap, d, v, kind, f[i] * up);
}
void synth_sfx(int id) {
    static const float best[] = {523, 659, 784, 988, 1175, 1319}, gold[] = {784, 988, 1175, 1568}, ext[] = {523, 659, 784, 1047}, done[] = {784, 659, 523}, full[] = {880, 1175, 1760};
    switch (id) {
    case S_BEST: run_of(best, 6, .08f, .35f, .08f, SINE, 1.5f); break;
    case S_GOLD: run_of(gold, 4, .07f, .3f, .08f, TRI, 1); break;
    case S_LAUNCH: hiss(.45f, .1f, 900, 3200, .1f), tone(260, 0, .2f, .05f, SINE, 620); break;
    case S_LAND: hiss(.4f, .13f, 2600, 1000, .03f); break;
    case S_PTS: tone(660, 0, .1f, .09f, TRI, 660), tone(990, .07f, .16f, .09f, TRI, 990); break;
    case S_WIPE: hiss(1.4f, .24f, 2400, 600, .05f), tone(300, 0, .6f, .1f, TRI, 70); break;
    case S_BEEP: tone(880, 0, .08f, .09f, SQUARE, 880); break;
    case S_EXT: run_of(ext, 4, .09f, .2f, .1f, TRI, 1); break;
    case S_DONE: run_of(done, 3, .14f, .25f, .1f, TRI, 1); break;
    case S_FULL: run_of(full, 3, .06f, .22f, .08f, SINE, 1); break;
    case S_BOOST: hiss(1.1f, .2f, 700, 4200, .12f), tone(180, 0, .55f, .1f, SINE, 1100), tone(270, .04f, .55f, .06f, TRI, 1650); break;
    case S_TICK: tone(1300, 0, .025f, .05f, SQUARE, 1300); break;
    case S_OK: tone(600, 0, .07f, .09f, TRI, 600), tone(900, .05f, .1f, .09f, TRI, 900); break;
    }
}

/* one block of a voice, added to o */
static void play(voice *p, float *o) {
    int i = 0;
    if (p->at < 0) {
        if (p->at <= -BLOCK) { p->at += BLOCK; return; }
        i = -p->at, p->at = 0;
    }
    float v = p->v, next = v * p->dv, dv;
    if (p->kind == HISS) {
        if (p->at < p->attack) next = v; /* rising: the level itself is still */
        dv = (next - v) / BLOCK;
        /* band-pass (Q .6) at f, then high-pass (Q 1.12) at 350 */
        float w = (float)TAU * p->f / SYNTH_RATE, s = sinf(w), a = s / 1.2f, g = 1 / (1 + a), b0 = a * g, a1 = -2 * cosf(w) * g, a2 = (1 - a) * g;
        static float h0, h1, h2;
        if (h0 == 0) {
            float W0 = (float)TAU * 350 / SYNTH_RATE, A = sinf(W0) / (2 * 1.122f), G = 1 / (1 + A);
            h0 = (1 + cosf(W0)) / 2 * G, h1 = -2 * cosf(W0) * G, h2 = (1 - A) * G;
        }
        float *z = p->z;
        for (; i < BLOCK && p->at < p->len; i++, p->at++, v += dv) {
            float x = white(), y = b0 * x + z[0];
            z[0] = z[1] - a1 * y, z[1] = -b0 * x - a2 * y;
            x = y, y = h0 * x + z[2];
            z[2] = -2 * h0 * x - h1 * y + z[3], z[3] = h0 * x - h2 * y;
            o[i] += y * v * (p->at < p->attack ? (float)p->at / (float)p->attack : 1);
        }
        if ((p->df > 1) == (p->f < p->decay)) p->f *= p->df;
    } else {
        float ph = p->phase, d = p->f / SYNTH_RATE;
        dv = (next - v) / BLOCK;
        for (; i < BLOCK && p->at < p->len; i++, p->at++, v += dv) {
            float y = p->kind == TRI ? 1 - 4 * fabsf(ph - .5f) : p->kind == SQUARE ? (ph < .5f ? 1.f : -1.f) : 0;
            if (p->kind == SINE) { float q = ph * 2 - 1; y = -4 * q * (1 - fabsf(q)); y = .225f * (y * fabsf(y) - y) + y; }
            o[i] += y * v;
            if ((ph += d) >= 1) ph -= 1;
        }
        p->phase = ph, p->f *= p->df;
    }
    p->v = next;
}

static int next_frame(void) {
    for (int tries = 0; tries < 200; tries++) {
        mp3dec_frame_info_t info;
        if (mp3_at >= mp3_len) mp3_at = 0, mp3dec_init(&dec); /* the track loops */
        int n = mp3dec_decode_frame(&dec, mp3 + mp3_at, mp3_len - mp3_at, frame, &info);
        if (!info.frame_bytes) { mp3_at = mp3_len; continue; }
        mp3_at += info.frame_bytes;
        if (n && info.channels == 2) { frame_n = n, frame_at = 0; return 1; }
    }
    mp3_len = 0;                    /* nothing playable in it */
    return 0;
}
void synth_restart_music(void) { mp3_at = 0, frame_n = frame_at = 0; if (mp3_len) mp3dec_init(&dec); }

/* n frames, a multiple of 32 */
void synth_mix(int16_t *out, int n, int mode, int music, float sea_want, float gain) {
    const int16_t *pcm = frame;
    int tune = music && mode == SND_ALL && mp3_len;
    for (; n > 0; n -= BLOCK, out += 2 * BLOCK) {
        float fx[BLOCK] = {0};
        for (int i = 0; i < VOICES; i++) if (V[i].at < V[i].len) play(&V[i], fx);
        if (sea_want > 0 && mode != SND_OFF && (splash_in -= BLOCK) < 0) splash_in = (int)((7 + chance() * 10) * SYNTH_RATE), big_splash();
        float o0 = out_v, s0 = sea_v, m0 = music_v; /* every level glides, so nothing clicks */
        out_v += ((mode == SND_OFF ? 0 : .5f) - out_v) * .06f;
        sea_v += (sea_want - sea_v) * (BLOCK / (.2f * SYNTH_RATE));
        music_v += ((tune ? .75f : 0) - music_v) * .06f;
        float dO = (out_v - o0) / BLOCK, dS = (sea_v - s0) / BLOCK, dM = (music_v - m0) / BLOCK;
        int sound = tune || music_v > .001f;
        for (int i = 0; i < BLOCK; i++) {
            float s = (fx[i] * 32767 + (float)sea[sea_at] * s0) * o0, l = s, r = s;
            sea_at = (sea_at + 1) & (SEA - 1);
            o0 += dO, s0 += dS, m0 += dM;
            if (sound && mp3_len) {
                if (frame_at >= frame_n && !next_frame()) sound = 0;
                else l += (float)pcm[2 * frame_at] * m0, r += (float)pcm[2 * frame_at + 1] * m0, frame_at++;
            }
            out[2 * i] = (int16_t)clampf(l * gain, -32767, 32767), out[2 * i + 1] = (int16_t)clampf(r * gain, -32767, 32767);
        }
    }
}
