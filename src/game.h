/* Surfadelic for the Shanling Q2: shared types. */
#ifndef GAME_H
#define GAME_H
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t u32;
enum { W = 375, H = 320 };          /* the view, landscape */
#define TAU 6.283185307179586
#define DT (1.0 / 60)

static inline double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static inline double smooth(double a, double b, double v) {
    v = clampd((v - a) / (b - a), 0, 1);
    return v * v * (3 - 2 * v);
}
static inline float smoothf_(float a, float b, float v) {
    v = clampf((v - a) / (b - a), 0, 1);
    return v * v * (3 - 2 * v);
}
static inline double wrap(double a) { a = fmod(a + TAU / 2, TAU); return (a < 0 ? a + TAU : a) - TAU / 2; }
static inline double sq(double a) { return a * a; }
static inline int roundi(double v) { return (int)floor(v + .5); }
double rnd(void);                   /* 0 to 1, for spray, gulls and shake */
void rnd_seed(u32 seed);

/* ---- the run (sim.c) ---- */
enum { SCORE, DIST };
enum { RIDE, WIPE, DONE };
enum { SAY_PITTED, SAY_GNARLY, SAY_DUDE, SAY_LOOSE };
/* sounds, also a bit each in run.ev */
enum { S_BEST, S_GOLD, S_LAUNCH, S_LAND, S_PTS, S_WIPE, S_BEEP, S_EXT, S_DONE, S_TICK, S_OK, S_FULL, S_BOOST, S_COUNT };
enum { PARTS = 256, TRAIL = 96, PW = 158, PH = 118 };

typedef struct { char s[32], p[20]; u32 c; double t; } toast;
typedef struct { float g, y, vx, vy, l; u32 c; } part;
typedef struct { float g, y, l; int rainbow; } wake;
typedef struct {
    int on, grab, ok, shot, pose, n, has_n;
    double a, rot, t, top, still, held, g;
} air;
typedef struct {
    int mode, demo, state, ext, goal, combo, golden, need, top, left, bd, pb;
    double len, remain, el, score, dist, gap, y, th, want, s, vx, vy, spin, curl, h, ext_len;
    double combo_t, gold, talk_at, beat, psy, lit, float_t, tube_t, cam, end_t, shake, crouch, intro;
    air air;
    char last[32], best_name[32];
    const char *end;
    toast toast[2];
    int toasts;
    int bub; double bub_t;          /* speech bubble, -1 for none */
    double stoke, boost, over;      /* the meter, 0 to 1; seconds of boost left; speed allowed past the usual top */
    int airs, best;
    double best_tube;
    struct { double vx, vy, rot, bg, by, bvx, bvy, bth; } fall;
    int photo, tube_shot;           /* scene.c's picture slots */
    int val;
    u32 ev;
    int parts, trails;
    part part[PARTS];
    wake trail[TRAIL];
    float sx, sy;                   /* the surfer on screen, set by the scene */
} run;

extern run R;
void new_run(run *r, int mode, double len, int demo);
void step(run *r, double units);
int boost(run *r);                  /* spend a full meter; 0 when it isn't full */
double bot(run *r, int spins);
double wave_h(const run *r, double g);
double curtain(const run *r, double g);
double wave_base(double t);
int first_goal(int mode, double len);

/* ---- drawing (draw.c) ---- */
/* The buffer is laid out as the portrait panel is: one view column after another, bottom row first. */
extern u32 buf[W * H];
#define PIX(x, y) buf[(x) * H + H - 1 - (y)]
static inline void px(int x, int y, u32 c) {
    if ((unsigned)x < W && (unsigned)y < H) PIX(x, y) = c;
}
typedef struct { float x, y; } pt;
extern const float BAY[16];
void rect(int x, int y, int x1, int y1, u32 c);  /* x1, y1 not included */
static inline void box(int x, int y, int w, int h, u32 c) { rect(x, y, x + w, y + h, c); }
void disc(float x, float y, float r, u32 c);
void seg(pt a, pt b, float r, u32 c);
void shade(int x, int y, int w, int h, float k);
int text_w(const char *s, int k);
enum { LEFT, MID, RIGHT };
void text(const char *s, float x, float y, int k, u32 c, int align);
void text_plain(const char *s, float x, float y, int k, u32 c, int align); /* no outline */
void image(const u32 *d, int w, int h, float cx, float cy, float z);
const char *num(double n);          /* 12,345 from a ring of buffers */

#define RGB(n) (0xff000000u | (n))
#define INK RGB(0x2d1238)
#define WHITE RGB(0xfff8e4)
#define GOLD RGB(0xffd24a)
#define CORAL RGB(0xff5d5d)
#define AQUA RGB(0x8ff0d4)
#define SUN RGB(0xfffbe0)
#define PLUM RGB(0x4a1f52)
#define ORANGE RGB(0xff9d3c)

/* ---- the scene (scene.c) ---- */
typedef struct { int girl, board; u32 wear; } look;
extern double clock_t_;             /* seconds of drawn time */
extern int spot;
extern const u32 *const foam;
void scene_init(void);
void scene_new_gulls(double t);
void draw_scene(run *r, double dt, look l, int party);
void take_photos(run *r);           /* after draw_scene, before the interface */
void draw_photo(const run *r, int x, int y);
void portrait(look l, int x, int y, int k);
void board(float x, float y, float th, int glow, int design);
extern const char *const SPOT_NAME[4], *const BOARD_NAME[3];

/* ---- screens and saves (ui.c) ---- */
enum { K_CENTRE, K_RETURN, K_PLAY, K_PREV, K_NEXT };
enum { WHO, COLOUR, BOARD, MENU, SURFER, NAME, SPOT, RUN, PAUSE, RESULT, TABLE };
enum { SND_ALL, SND_FX, SND_OFF };
extern int scr, sound_mode, quit, volume;
void ui_init(const char *save_path);
void key(int k);
void turn(double units);            /* clockwise is positive, 200 a turn */
void tick(void);                    /* one 1/60 s step */
void paint(double dt);
void save_now(void);
void draw_screens(void);            /* all but the scene */
int glass(int y, int h);            /* how far the rounded glass reaches in, for rows y to y + h */
void perf(double fps, double ms);   /* shown on the pause screen */

/* ---- what the platform gives (audio.c or a test) ---- */
void audio_sfx(int id);
void audio_restart_music(void);
void audio_state(int mode, int music, float sea);
void volume_ask(int level);         /* -1 asks for the level */
#endif
