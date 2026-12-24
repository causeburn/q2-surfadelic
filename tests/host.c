/* Runs the game on a PC without a screen: the same runs as tests/compare.mjs, for checking against the
 * mockup, plus a speed test.  host run SPOT MODE SPINS TICKS out.bin | host screen NAME out.bin | host speed
 * host boost: how the boost plays, for balance
 * host fuzz SEED FRAMES SAVE: random keys and wheel, then checks that the save reads back the same | host sound MUSIC.mp3 out.raw */
#include "../src/game.h"
#include "../src/synth.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static int sfx[S_COUNT];
void audio_sfx(int id) { sfx[id]++; }
void audio_restart_music(void) {}
void audio_state(int a, int b, float c) { (void)a, (void)b, (void)c; }
void volume_ask(int v) { if (v < 0) volume = 40; }
/* pixels of the interface that the Q2's rounded glass would hide */
static int hidden(void) {
    int n = 0;
    for (int i = 0; i < W * H; i++) buf[i] = RGB(0x123456);
    draw_screens();
    u32 shaded = PIX(0, 0);          /* a panel's shade may run under the glass */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int dx = x < 80 ? 80 - x : x > W - 81 ? x - (W - 81) : 0, dy = y < 80 ? 80 - y : y > H - 81 ? y - (H - 81) : 0;
            n += dx * dx + dy * dy > 6400 && PIX(x, y) != RGB(0x123456) && PIX(x, y) != shaded;
        }
    return n;
}
static void dump(const char *path) {
    FILE *f = fopen(path, "wb");
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) fwrite(&PIX(x, y), 4, 1, f);
    fclose(f);
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    scene_init();
    ui_init("");
    if (!strcmp(argv[1], "run")) {
        int mode = atoi(argv[3]), spins = atoi(argv[4]), n = atoi(argv[5]);
        look l = {1, 0, RGB(0xff5fb0)};
        spot = atoi(argv[2]);
        rnd_seed(1), new_run(&R, mode, 180, 0), R.goal = first_goal(mode, 180), R.pb = mode ? 300 : 1500, scene_new_gulls(3), clock_t_ = 0;
        for (int i = 1; i <= n; i++) {
            step(&R, bot(&R, spins));
            draw_scene(&R, DT, l, 0);
            if (i % 60 == 0) printf("%d %.4f %.4f %.4f %.4f %.0f %.3f %d %s\n", i, R.gap, R.y, R.th, R.s, R.score, R.dist, R.combo, R.last);
        }
        dump(argv[6]);
    } else if (!strcmp(argv[1], "screen")) {
        /* a script of keys: C R P L N, digits turn that many notches, - turns one back, . waits a second, B lets the bot surf 10 s */
        for (const char *s = argv[2]; *s; s++) {
            const char *k = strchr("CRPLN", *s);
            if (k) key((int)(k - "CRPLN"));
            else if (*s >= '0' && *s <= '9') for (int i = 0; i < *s - '0'; i++) turn(scr == NAME ? 8 : 14);
            else if (*s == '-') turn(scr == NAME ? -8 : -14);
            else for (int i = 0; i < (*s == 'B' ? 600 : 60); i++) { if (*s == 'B' && scr == RUN) turn(bot(&R, 1)); tick(), paint(DT); }
        }
        perf(60, 7.2), paint(DT);
        dump(argv[3]);
        printf("scr %d score %.0f state %d\n", scr, R.score, R.state);
    } else if (!strcmp(argv[1], "fuzz")) {
        unsigned r = (unsigned)atoi(argv[2]), seen = 0;
        int worst[11] = {0}, cut = 0;
        char a[4096] = "", b[4096] = "";
        remove(argv[4]), ui_init(argv[4]);
        for (int i = atoi(argv[3]); i--;) {
            r = r * 1103515245u + 12345u;
            unsigned q = r >> 16;
            seen |= 1u << scr;
            if (scr == RUN && R.state == RIDE) { /* surf mostly well, now and then pause or let go */
                turn(q % 97 ? bot(&R, 1 + (int)(R.el / 9) % 2) : (int)(q % 41) - 20);
                if (q % 1499 == 0) key(K_RETURN);
                if (q % 61 == 0) key(K_CENTRE);
                if (R.demo == 0 && R.remain > 9 && q % 311 == 0) R.remain -= 6; /* reach the end sooner */
            } else if (q % 5 == 0) key((int)(q / 5 % 5));
            else if (q % 5 == 1) turn((int)(q / 5 % 81) - 40);
            quit = 0, tick();
            if (q % 7 == 0) {
                paint(DT);
                /* the wipeout lettering starts bigger than the screen */
                int n = scr == RUN && R.state == WIPE && R.end_t < .5 ? 0 : hidden();
                if (n > worst[scr]) worst[scr] = n;
            }
        }
        save_now();
        FILE *f = fopen(argv[4], "r");
        size_t n = f ? fread(a, 1, sizeof a - 1, f) : 0;
        if (f) fclose(f);
        ui_init(argv[4]), key(K_CENTRE), scr = BOARD, key(K_CENTRE); /* saving again must change nothing */
        f = fopen(argv[4], "r");
        size_t m = f ? fread(b, 1, sizeof b - 1, f) : 0;
        if (f) fclose(f);
        printf("screens seen %x of 7ff, save %zu bytes, %s\n", seen, n, n && n == m && !strcmp(a, b) ? "reads back the same" : "DIFFERS");
        for (int i = 0; i < 11; i++) if (worst[i]) cut = 1, printf("screen %d: %d pixels under the glass\n", i, worst[i]);
        return cut || seen != 0x7ff || !n || strcmp(a, b);
    } else if (!strcmp(argv[1], "boost")) {
        /* how often a steady surfer earns one, and what it is worth: with and without pressing Centre */
        for (int use = 0; use < 2; use++) {
            double score = 0, secs = 0, dist = 0, top = 0, high = 0, gap = 0;
            int n = 0, wiped = 0, boosts = 0;
            for (int i = 0; i < 40; i++) {
                rnd_seed((u32)i + 1), new_run(&R, i & 1, 180, 0), R.goal = 1 << 30;
                int skill = 6 + i % 9; /* spins only now and then */
                while (R.state == RIDE && R.el < 180) {
                    if (use && R.stoke >= 1 && (!R.air.on || i % 3 == 0)) boosts += boost(&R);
                    step(&R, bot(&R, R.airs % skill == 0) + (rnd() - .5) * (i % 4));
                    top = fmax(top, R.s), high = fmax(high, R.y), gap = fmax(gap, R.gap);
                }
                n++, wiped += R.state == WIPE, score += R.score, secs += R.el, dist += R.dist;
            }
            printf("%s: score/min %.0f, metres/min %.0f, wipeouts %d of %d, %.0f s a run, a boost every %.0f s, top speed %.0f, highest %.0f, furthest ahead %.0f\n",
                   use ? "boosting" : "no boost", score / secs * 60, dist / secs * 60, wiped, n, secs / n, boosts ? secs / boosts : 0, top, high, gap);
        }
        /* the slingshot: into the barrel for a while, then Centre must throw the board clear of the curl */
        for (int hold = 0; hold < 4; hold++) {
            new_run(&R, SCORE, 180, 0), R.goal = 1 << 30, R.stoke = 1;
            R.gap = 20, R.y = 14, R.th = R.want = 0, R.s = 120;
            for (int i = 0; i < 15 + hold * 20 && R.state == RIDE; i++) step(&R, clampd(wrap(R.th - (14 - R.y) * .02) * 6, -4, 4));
            double in = R.tube_t;
            int ok = boost(&R), k = 0;
            for (; k < 180 && R.state == RIDE && R.gap < R.h * .62; k++) step(&R, clampd(wrap(R.th - (40 - R.y) * .02) * 6, -4, 4));
            printf("slingshot after %.1f s in the barrel: fired %d, %s in %.1f s, speed %.0f, %s\n", in, ok, R.state == RIDE ? "clear" : R.end, k / 60., R.s, R.last);
        }
    } else if (!strcmp(argv[1], "sound")) {
        static int16_t o[960];
        FILE *f = fopen(argv[3], "wb");
        printf("music %d\n", synth_init(argv[2]));
        for (int i = 0; i < 100 * 24; i++) { /* a second of surf, each effect, the music, then silence */
            if (i >= 100 && i % 100 == 0 && i / 100 <= S_COUNT) synth_sfx(i / 100 - 1);
            synth_mix(o, 480, i < 2300 ? SND_ALL : SND_OFF, i >= 1300 && i < 2200, .1f, 1), fwrite(o, 4, 480, f);
        }
        fclose(f);
    } else {
        double sim = 0, draw = 0;
        int n = argc > 2 ? atoi(argv[2]) : 3000;
        key(K_CENTRE), key(K_CENTRE), key(K_CENTRE), key(K_CENTRE), key(K_CENTRE);
        for (int i = 0; i < n; i++) {
            double a = now();
            if (scr != RUN || R.state != RIDE) new_run(&R, SCORE, 180, 0), R.goal = 28000, scr = RUN;
            turn(bot(&R, 1)), tick();
            double b = now();
            paint(DT);
            sim += b - a, draw += now() - b;
        }
        printf("per frame: step %.3f ms, draw %.3f ms\n", sim / n, draw / n);
    }
    return 0;
}
