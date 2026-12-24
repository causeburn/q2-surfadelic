/* The sea, the wave and the surfer. Per-pixel work is integer only: colours come from
 * ramps, indexed by depth plus baked textures plus an ordered dither. */
#include "game.h"
#define ART_TABLES
#include "art.h"

#define TEX(name) (art_bin + name##_AT)
enum { SH = 300, HZ = 230, SX = 272, WX = 74, WY = 69, WR = 46, PIER = 3 };
double clock_t_;
int spot = PIER;
const u32 *const foam = FOAM;
const char *const SPOT_NAME[4] = {"Open water", "Palm bay", "Cliffs", "Pier"};
const char *const BOARD_NAME[3] = {"Classic", "Chevron", "Checker"};

/* ramps with room either side, so an index needs no clamp */
enum { PAD = 40 };
static u32 face_pad[9][24 + 2 * PAD], falls_pad[9][12 + 2 * PAD], foam_pad[12 + 2 * PAD], foam8_pad[12 + 2 * PAD];
static u32 deep_pad[9][24 + 2 * PAD], sea_pad[2][14 + 2 * PAD];
static int32_t glass_face[256], glass_deep[256], level_a[256], level_b[256]; /* by texture byte */
static int32_t bay16[16];           /* dither, 16.16 */

static void pad(u32 *o, const u32 *in, int n, int lo, int hi) {
    for (int i = 0; i < n + 2 * PAD; i++) o[i] = in[clampi(i - PAD, lo, hi)];
}
#define Q(v) ((int32_t)((v) * 65536))
void scene_init(void) {
    for (int g = 0; g < 9; g++) {
        pad(face_pad[g], FACES[g], 24, 0, 23);
        pad(deep_pad[g], FACES[g], 24, 13, 23);
        pad(falls_pad[g], FALLS[g], 12, 0, 11);
    }
    pad(foam_pad, FOAM, 12, 0, 11), pad(foam8_pad, FOAM, 12, 0, 8);
    pad(sea_pad[0], SEA, 14, 0, 13), pad(sea_pad[1], SEAD, 14, 0, 13);
    for (int i = 0; i < 16; i++) bay16[i] = Q(BAY[i]);
    for (int i = 0; i < 256; i++) {
        int v = (int8_t)i, hi = v == 127, lo = v == -127;
        double g = v / 64.0;
        glass_face[i] = Q(-(hi ? 1 : lo ? -.9 : g) * 2.7);
        glass_deep[i] = Q(-(lo ? -1.4 : g) * 2.6);
        level_a[i] = Q((hi ? 2 : lo ? -2 : g) * .75);
        level_b[i] = Q((hi ? 1 : lo ? -1 : g) * .6);
    }
}
#define DITHER(x, y) bay16[((y) & 3) << 2 | ((x) & 3)]

/* ---- the sea behind the rider ---- */
static int top_[W];                 /* where the wave starts in each column: nothing behind it is drawn */

static void draw_sky(int off) {
    const uint8_t *sky = art_bin + SKY0_AT + spot * W * SH;
    u32 above = spot == PIER ? DUSK[25] : SKY[25];
    int hz = HZ - off;
    for (int x = 0; x < W; x++) {
        int end = top_[x] < hz ? top_[x] : hz, y = 0;
        u32 *p = &PIX(x, 0);
        const uint8_t *s = sky + x * SH + (off > 0 ? off : 0);
        for (; y < -off && y < end; y++) *p-- = above;
        for (; y < end; y++) *p-- = SKYPAL[*s++];
    }
}
static void sea_row(int y, int hz, float t) {
    int dd = y - hz, sea_n = spot == PIER;
    float d = (float)dd, ga = smoothf_(1, 15, d), k = d / 9, gs = 125 / (d + 12), gx = 2000 + t * 5 + sinf(t * .5f + d * .05f) * 3;
    const uint8_t *streak = TEX(STREAK_ROWS) + (((dd * 5 + (int)(t * 9)) & 255) << 8);
    const uint8_t *l0 = TEX(LEVEL_ROWS) + (((int)(4300 / (d + 12) + t * 4) & 255) << 8);
    const uint8_t *l1 = TEX(LEVEL_ROWS) + (((int)(10500 / (d + 12) - t * 6 + 90) & 255) << 8);
    const u32 *ramp = sea_pad[sea_n] + PAD;
    int sx = y * 37 + (int)(t * 4);
    uint32_t u0 = (uint32_t)(int64_t)((gx - 187 * gs) * 65536), du0 = (uint32_t)Q(gs);
    uint32_t u1 = (uint32_t)(int64_t)((-gx * 1.7f - 187 * gs * 1.6f) * 65536), du1 = (uint32_t)Q(gs * 1.6f);
    /* sun when |x - SX| < wd * (.6 + n) and g * ga + (n - .5) * (2.4 - ga) + b * .4 > .12 */
    float wd = 12 + d * .55f;
    int32_t w0 = Q(wd * .6f), w1 = Q(wd / 255);
    int32_t ga8 = (int32_t)(ga * 256), sn = Q((2.4f - ga) / 255), gc = (int32_t)(3.6f * ga * 256), nc = Q((6 - 5 * ga) / 255);
    int32_t K = Q(k) + 32768;
    int folds = ga > .35f;
    u32 crest = ramp[clampi(1 + (int)(k * .3f), 0, 13)], crest_hi = ramp[0], hollow = ramp[clampi((int)(k + 4.5f), 0, 13)];
    const int32_t *bay = &bay16[(y & 3) << 2];
    for (int x = 0; x < W; x++, u0 += du0, u1 += du1) {
        if (y >= top_[x]) continue;
        int n = streak[((x >> 1) + sx) & 255], a = l0[u0 >> 16 & 255], b = l1[u1 >> 16 & 255];
        int ax = x < SX ? SX - x : x - SX, sun = (ax << 16) < w0 + n * w1;
        if (folds) {
            if (a == 127 || (b == 127 && (int8_t)a > -13)) { PIX(x, y) = sun ? SUN : n > 158 ? crest_hi : crest; continue; }
            if (a == 129 || (b == 129 && (int8_t)a < 20)) { PIX(x, y) = hollow; continue; }
        }
        int32_t g = (level_a[a] + level_b[b]) >> 8; /* 8.8 */
        if (sun && g * ga8 + (n - 128) * sn + bay[x & 3] * 2 / 5 > Q(.12)) { PIX(x, y) = SUN; continue; }
        PIX(x, y) = ramp[(K - g * gc + (n - 128) * nc + bay[x & 3]) >> 16];
    }
}
/* small waves rolling in from the horizon, in broken level lines */
static void rollers(int hz, float t) {
    const u32 *ramp = sea_pad[spot == PIER] + PAD;
    const uint8_t *lump = TEX(LUMP);
    for (int i = 0; i < 6; i++) {
        float q = fmodf(t * .03f + (float)i / 6, 1), d = 5 + q * sqrtf(q) * 105, fade = smoothf_(0, .12f, q);
        float sunw = 12 + d * .4f, s = sinf((float)i * 2), c = cosf((float)i * 2), ds = sinf(.03f), dc = cosf(.03f);
        int32_t u = (int32_t)(((float)(i * 67) + t * 2) * 65536), du = Q(.75f - .45f * q);
        for (int x = 0; x < W; x++, u += du) {
            float wob = s, m;
            s = wob * dc + c * ds, c = c * dc - wob * ds;
            int n = lump[(u >> 16 & 255) << 8 | (i * 41 & 255)];
            if (n <= 102) continue;
            m = smoothf_(.4f, .68f, (float)n / 255) * fade;
            if (m < .12f) continue;
            float h = 1 + d * .085f * m;
            int y = (int)floorf((float)hz + d + wob * d * .02f - h * .6f + .5f), hj = (int)(h + 1), sun = fabsf((float)(x - SX)) < sunw;
            int32_t v = Q(d / 9 + 3.6f) + 32768, dv = Q(2.6f / h);
            for (int j = 0; j <= hj; j++, y++, v -= dv) {
                if (y <= hz || y >= top_[x]) continue;
                PIX(x, y) = j ? ramp[(v + DITHER(x, y)) >> 16] : m > .75f && d > 28 ? FOAM[DITHER(x, y) > 0 ? 0 : 1] : ramp[sun ? 0 : 1];
            }
        }
    }
}
/* legs and shorelines that stand in the water */
static void shore(int hz) {
    const uint8_t *sky = art_bin + SKY0_AT + spot * W * SH;
    for (int x = 0; x < W; x++)
        for (int j = 0; j < 14; j++) {
            int c = sky[x * SH + HZ + j];
            if (c) px(x, hz + j, SKYPAL[c]);
        }
}
/* The pier's ferris wheel lights up for two seconds when you score. Only the seats do; the frame stays as drawn. */
static void wheel_lights(int hz, float k, float t) {
    static const u32 bulb[6] = {RGB(0xff4fa0), RGB(0xffd42e), RGB(0x5cf0d0), RGB(0xff8a2c), RGB(0xb07aff), RGB(0xfff8e4)};
    int turn = (int)(t * 2.5f);
    for (int i = 0; i < 28; i++) {
        if (BAY[(i & 3) << 2 | (i >> 2 & 3)] + .5f > k) continue;
        float q = (float)i / 28 * (float)TAU;
        int x = roundi(WX + cosf(q) * (WR + 3) - 1.5f), y = roundi((float)(hz - WY) + sinf(q) * (WR + 3) - 1);
        box(x - 1, y - 1, 7, 7, INK), box(x, y, 5, 5, bulb[(i + turn) % 6]), px(x + 1, y + 1, SUN);
    }
    for (int y = 3; y < 62; y += 2)
        for (int i = -6; i <= 6; i++) {
            float n = (float)TEX(STREAK)[((i * 23) & 255) << 8 | ((int)((float)(y * 9) + t * 30) & 255)] / 255;
            if (n > .5f && (1 - (float)y / 62) * k > BAY[(y & 3) << 2 | (i & 3)] + .4f)
                box((int)((float)(WX + i * 6) + (n - .5f) * 14), hz + y, 5, 1, bulb[(i + 6 + turn) % 6]);
        }
}

/* ---- gulls ---- */
static struct { float x, y, d, p; } gull[12];
static int gulls;
static double gull_t = 3;
void scene_new_gulls(double t) { gull_t = t, gulls = 0; }
static void draw_gulls(float dt, float cam) {
    if ((gull_t -= dt) < 0) {
        gull_t = 9 + rnd() * 12;
        float y = (float)(45 + rnd() * 45);
        int n = 1 + (int)(rnd() * 3);
        float d = rnd() < .5 ? 1 : -1;
        for (int i = 0; i < n && gulls < 12; i++, gulls++)
            gull[gulls].x = d > 0 ? (float)(-10 - i * 17) : (float)(W + 10 + i * 17), gull[gulls].y = y + (float)(i % 2 * 9), gull[gulls].d = d, gull[gulls].p = (float)i * 1.3f;
    }
    for (int i = gulls; i--;) {
        float x = gull[i].x += gull[i].d * 26 * dt, p = gull[i].p += dt * 5, y = gull[i].y + cam * .4f + sinf(p * .4f) * 3, w = sinf(p) * 3.4f;
        for (float q = -1; q < 2; q += 2) {
            pt tip = {x + q * 5, y - 3 - w * .6f};
            seg((pt){x, y}, tip, .9f, INK), seg(tip, (pt){x + q * 11, y - 1 - w * 1.3f}, .6f, INK);
        }
        seg((pt){x - 3, y}, (pt){x + 3, y}, 1.1f, WHITE);
        px((int)(x + gull[i].d * 5), (int)y, GOLD);
        if (x < -70 || x > W + 70) gull[i] = gull[--gulls];
    }
}

/* ---- the wave ---- */
typedef struct {
    int base, cx, scroll, tf, tq, gold;
    float t, tw, sx, py, pa, pt;    /* psychedelic rings: centre, strength, phase */
} view;
static inline u32 psy(const view *v, int depth, int x, int y, int n) {
    float dx = (float)x - v->sx, dy = (float)y - v->py;
    return PSY[depth][(int)(sqrtf(dx * dx + dy * dy) * .42f + (float)n * (14.f / 255) - v->pt) & 63];
}
/* white water, behind the curl */
static void white_water(const view *v, int x, float g, float lip, float h) {
    int wx = x + v->scroll, y0;
    float top = lip + h * (.05f + .27f / 255 * (float)TEX(LUMP)[(wx >> 1 & 255) << 8 | (v->tq >> 2 & 255)]) * smoothf_(0, -34, g) + fminf(26, -g * .12f);
    y0 = top < 0 ? 0 : (int)top;
    const uint8_t *lump = TEX(LUMP) + ((wx * 2 & 255) << 8);
    float s = 5 / ((float)v->base - top);
    int32_t a = Q(((float)y0 - top) * s) + 32768 - Q(.42f * 15), da = Q(s);
    u32 *p = &PIX(x, y0);
    for (int y = y0; y < H; y++, a += da)
        *p-- = foam_pad[PAD + ((a + lump[(y * 2 - v->tq) & 255] * Q(15.f / 255) + DITHER(x, y) * 3 / 2) >> 16)];
}
static inline __attribute__((always_inline)) void column(const view *v, int x, float g, float lip, float h, float f, int foamy, int party, int shine) {
    int wx = x + v->scroll, y = lip < 0 ? 0 : (int)lip, tq = v->tq;
    float in_t = clampf(1 - g / v->tw, 0, 1), dv = 1 / h, v0 = ((float)y - lip) * dv;
    const uint8_t *lump = TEX(LUMP) + ((wx * 2 & 255) << 8), *streak = TEX(STREAK), *glass = TEX(GLASS), *fall = TEX(FALL);
    const u32 *face = face_pad[v->gold] + PAD, *falls = falls_pad[v->gold] + PAD, *deep = deep_pad[v->gold] + PAD;
    float hump = g < v->tw * .55f ? (1 - g / (v->tw * .55f)) * (.13f + .1f / 255 * (float)lump[tq & 255]) : 0;
    const int32_t *bay = bay16; /* indexed [(y & 3) << 2 | (x & 3)] */
    int bx = x & 3, foam_at = foamy ? (int)((.22f + g * .022f) * 255) : 255, glint = x < SX ? SX - x : x - SX;
    int32_t foam_a = Q(g * .05f) + 32768, V = Q(v0), dV = Q(dv), pa = Q(v->pa - .5f);
    u32 *p = &PIX(x, y);
/* the churning edge right under the curl covers everything else */
#define CHURN if (foamy && lump[(y * 2 - tq) & 255] > foam_at) { *p = foam8_pad[PAD + ((V * 4 + foam_a + b * 2) >> 16)]; continue; }
#define EACH(end) for (int e_ = (end) < H ? (end) : H; y < e_; y++, p--, V += dV)

    /* the falling curtain */
    int32_t F = Q(f);
    if (f > 0) EACH((int)ceilf(lip + f * h)) {
        int32_t b = bay[(y & 3) << 2 | bx];
        CHURN
        int n = fall[((wx + (V * 18 >> 16)) & 255) << 8 | ((y * 2 - tq * 2) & 255)];
        if (F - V < Q(.035f) + n * Q(.03f / 255)) *p = FOAM[b > 0 ? 0 : 1];
        else if (party && pa > b) *p = psy(v, 0, x, y, n);
        else *p = falls[(V * 7 + (n - 128) * Q(8.f / 255) + b + Q(1.5f)) >> 16];
    }
    /* the face, down to the foam at its foot */
    int low = (int)ceilf(lip + (1 - hump) * h), foot = (int)ceilf(lip + h);
    int32_t A = Q(1.5f + in_t * 6), sl = Q(20 - in_t * 6 * .3f) >> 8;
    int gu = (int)((float)wx * .62f * 256), gv = (int)(((float)y * 1.25f + (float)v->tf * .9f + (float)wx * .3f) * 256);
    int shine_at = Q(.77f + (float)glint * .002f);
    EACH(clampi((int)ceilf(lip + .022f * h), 0, hump > 0 ? low : foot)) { /* the bright lip */
        int32_t b = bay[(y & 3) << 2 | bx];
        gv += 320;
        CHURN
        *p = WHITE;
    }
    EACH(hump > 0 ? low : foot) {
        int32_t b = bay[(y & 3) << 2 | bx], vv = (V >> 4) * (V >> 4) >> 8; /* v squared, 16.16 */
        int gr = gv & 0xffff;
        gv += 320;
        CHURN
        int n = streak[((wx + (vv * 70 >> 16)) & 255) << 8 | ((y * 2 + v->tf * 2 + wx) & 255)];
        int gg = glass[((gu + (vv * 52 >> 8)) >> 8 & 255) << 8 | gr >> 8], hi = gg == 127;
        if (shine && V < Q(.8f) && (hi || n * 257 + (b >> 3) > shine_at)) { *p = hi ? SKY[0] : SKY[2]; continue; }
        int32_t i = A + (V >> 8) * sl + (n - 128) * Q(3.2f / 255) + glass_face[gg] + b + (b >> 2);
        if (hi && V > Q(.06f)) i -= Q(5.5f) + 2 * V;
        if (party && pa > b) { i >>= 16; *p = psy(v, i < 9 ? 0 : i < 16 ? 1 : 2, x, y, n); }
        else *p = face[i >> 16];
    }
    if (hump > 0) EACH((int)ceilf(lip + (1.01f + hump * 1.5f) * h)) {
        int32_t b = bay[(y & 3) << 2 | bx];
        CHURN
        *p = foam8_pad[PAD + ((lump[(y * 2 - tq) & 255] * Q(13.f / 255) - Q(.35f * 13 - .5f) + b) >> 16)];
    }
    /* the water in front */
    const uint8_t *gd = glass + (((int)((float)wx * .7f) & 255) << 8);
    int gy = (int)(((float)y * 3.2f + v->t * 9) * 256);
    EACH(H) {
        int32_t b = bay[(y & 3) << 2 | bx];
        int gg = gd[gy >> 8 & 255];
        gy += 819;
        CHURN
        *p = gg == 127 ? face[9] : deep[(Q(19.5f) + glass_deep[gg] + b) >> 16];
    }
#undef CHURN
#undef EACH
}

#define ZOOM 1.5f                   /* surfer size */
static u32 paint_board(int design, float u, float k, float w) {
    if (design == 0) return fabsf(k) < .7f ? CORAL : u > 12 ? ORANGE : k > w - 1.1f ? FOAM[2] : WHITE;
    if (design == 1) return fmodf(u + fabsf(k) * 1.1f + 40, 9) < 3.4f ? GOLD : k > w - 1.1f ? RGB(0x3f2a9e) : RGB(0x6a48e0);
    return u > 13 || u < -15 ? RGB(0xff5fb0) : ((int)floorf((u + 40) / 3.2f) + (k > 0)) & 1 ? INK : WHITE;
}
void board(float x, float y, float th, int glow, int design) {
    float c = cosf(th), s = -sinf(th) * .88f, ws[119];
    for (int i = 0; i < 119; i++) {
        float u = -19 + (float)i * .33f, q = u < 0 ? u / 21 : u / 20.5f;
        ws[i] = 4.4f * sqrtf(fmaxf(0, 1 - (u < 0 ? q * q * q * q : q * q)));
    }
    for (int i = 0; i < 119; i += i < 6 || i > 110 ? 1 : 2) { /* the ends are where the outline shows its steps */
        float u = -19 + (float)i * .33f;
        disc(x + c * u * ZOOM, y + s * u * ZOOM, ws[i] * .92f * ZOOM + (glow ? 2.4f : 1.3f), glow ? GOLD : INK);
    }
    for (int i = 0; i < 119; i++) {
        float u = -19 + (float)i * .33f, w = ws[i];
        for (float k = -w; k <= w; k += .33f)
            px((int)floorf(x + (c * u - s * k) * ZOOM + .5f), (int)floorf(y + (s * u + c * k * .8f) * ZOOM + .5f), paint_board(design, u, k, w));
    }
}

#define SKIN RGB(0xc9794a)
#define SKIN2 RGB(0xe39a63)
#define HAIR RGB(0x5a2a24)
#define HAIRG RGB(0x8a3a1c)
#define HAIRL RGB(0xb85a28)
typedef struct { pt a, b; float r; u32 c; } limb;
static void limbs(const limb *l, int n) {
    for (int i = 0; i < n; i++) seg(l[i].a, l[i].b, l[i].r * ZOOM + 1, INK);
    for (int i = 0; i < n; i++) seg(l[i].a, l[i].b, l[i].r * ZOOM, l[i].c);
}
static pt mix(pt a, pt b, float t) { return (pt){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }
#define ADD(...) l[n++] = (limb){__VA_ARGS__}

static void tumble(const run *r, float x, float y, float bx, float by, look k) {
    limb l[10];
    int n = 0;
    board(bx, by, (float)r->fall.bth, 0, k.board);
    if (r->end_t > 1.1) return;
    float a = (float)r->fall.rot;
#define T(d, t) (pt){x + cosf(a + (t)) * (d) * ZOOM, y - 14 + sinf(a + (t)) * (d) * ZOOM}
    ADD(T(0, 0), T(9, .5f), 1.8f, SKIN);
    ADD(T(0, 0), T(9, -.7f), 1.8f, SKIN);
    ADD(T(7, 3.1f), T(13, 2.2f), 1.4f, SKIN2);
    ADD(T(7, 3.1f), T(13, 4.1f), 1.4f, SKIN);
    ADD(T(0, 0), T(8, 3.1f), 2.6f, SKIN2);
    ADD(T(0, 0), k.girl ? T(1, 0) : T(4.5f, 0), 2.8f, k.wear);
    if (k.girl) ADD(T(6.2f, 3.4f), T(6.2f, 2.8f), 1.6f, k.wear), ADD(T(13, 3.1f), T(17, 2.9f), 1.4f, HAIRG);
    ADD(T(12, 3.1f), T(12, 3.1f), 3.2f, k.girl ? HAIRG : HAIR);
    limbs(l, n);
#undef T
}
static void surfer(const run *r, float x, float y, look k) {
    float th = (float)r->th, t = (float)clock_t_, cr = (float)r->crouch;
    const air *A = r->air.on ? &r->air : 0;
    board(x, y, th, A && A->ok, k.board);
    float c = cosf(th), s = -sinf(th) * .88f, fl = c >= 0 ? 1 : -1, lean = A ? 0 : clampf((float)(r->want - r->th) * -6, -5, 5);
    /* u along the board, w toward the rail, n up off the deck */
#define P(u, w, n) (pt){x + (c * (u) - s * (w) + lean * (n) / 22) * ZOOM, y + (s * (u) + c * (w) * .5f - (n) * .98f) * ZOOM}
    float hip = 11.5f - 4 * cr, sh = hip + 9 - 1.5f * cr, hd = sh + 6, b = fl * 2, fl2 = sinf(t * 7) * 1.3f;
    pt a1[3] = {P(8, 0, 1), P(6, b * 1.6f, hip * .55f + 1), P(1, -b, hip)}, a2[3] = {P(-8, 0, 1), P(-5.5f, b * 1.6f, hip * .55f + 1), P(-1, -b, hip)};
    pt S = P(1.5f + cr * 1.5f, b * .6f, sh), D = P(3 + cr * 2, b * .8f, hd), h1, h2, w0 = P(0, -b, hip + .4f), w1 = P(0, -b * .8f, hip + 3);
    if (A && A->grab) h1 = P(3, b * 2.4f, 0), h2 = P(-9, -b, sh + 9);
    else if (A) h1 = P(9, b, sh - 4), h2 = P(-8, -b, sh - 3);
    else h1 = P(13, b, sh - 1 + fl2), h2 = P(-11, -b, sh + 1 - fl2);
    limb l[16];
    int n = 0;
    float leg = k.girl ? 1.8f : 2.2f;
    ADD(a2[0], a2[1], 1.4f, SKIN);
    ADD(k.girl ? a2[1] : mix(a2[1], a2[2], .15f), a2[2], leg, k.girl ? SKIN : k.wear);
    ADD(a1[0], a1[1], 1.4f, SKIN2);
    ADD(k.girl ? a1[1] : mix(a1[1], a1[2], .15f), a1[2], leg, k.girl ? SKIN2 : k.wear);
    ADD(S, h2, 1.2f, SKIN);
    ADD(w1, S, k.girl ? 2.2f : 2.6f, SKIN2);
    ADD(w0, k.girl ? w0 : P(0, -b, hip + 1.5f), k.girl ? 2.6f : 2.9f, k.wear);
    if (k.girl) {
        pt m = mix(w1, S, .72f);
        ADD({m.x - 1.4f * ZOOM, m.y}, {m.x + 1.4f * ZOOM, m.y}, 1.3f, k.wear);
    }
    ADD(S, h1, 1.2f, SKIN2);
    if (k.girl) { /* ponytail */
        float sw = sinf(t * 6) * 1.5f;
        pt t0 = {D.x - fl * 3.2f * ZOOM, D.y - 1.2f * ZOOM}, t1 = {D.x - fl * 7 * ZOOM, D.y + (.5f + sw * .5f) * ZOOM}, t2 = {D.x - fl * 10 * ZOOM, D.y + (3.5f + sw) * ZOOM};
        ADD(t0, t1, 1.7f, HAIRG);
        ADD(t1, t2, 1.1f, HAIRL);
    }
    ADD(D, D, 3.2f, SKIN2);
    limbs(l, n);
    u32 hair = k.girl ? HAIRG : HAIR;
    disc(D.x - fl * ZOOM, D.y - 1.3f * ZOOM, 2.8f * ZOOM, hair), disc(D.x - fl * 2.6f * ZOOM, D.y + .5f * ZOOM, 1.7f * ZOOM, hair);
    if (k.girl) seg((pt){D.x - fl * 2.4f * ZOOM, D.y - 2.6f * ZOOM}, (pt){D.x + fl * .4f * ZOOM, D.y - 3.1f * ZOOM}, .7f, HAIRL);
    box((int)(D.x + fl * 2 * ZOOM - .5f), (int)D.y, 2, 2, INK);
#undef P
}
#undef ADD

void draw_scene(run *r, double dt, look l, int party_on) {
    clock_t_ += dt;
    float t = (float)clock_t_;
    /* follow the surfer up, but keep the lip in view to land on, as far as the score display allows */
    double cam_want = fmax(0, fmax(fmin(r->y - 165, wave_h(r, r->gap) - 10), r->y - 235));
    r->cam += (cam_want - r->cam) * fmin(1, dt * 20);
    int shx = r->shake > 0 ? roundi((rnd() - .5) * 10 * r->shake) : 0, shy = r->shake > 0 ? roundi((rnd() - .5) * 10 * r->shake) : 0;
    int base = roundi(294 + r->cam) + shy, sx = roundi(92 + clampd(r->gap, -40, 290) * .5) + shx, cx = roundi(sx - r->gap);
    int off = roundi(HZ - 122 - r->cam * .55), hz = HZ - off;
    float party = party_on ? .8f : (float)r->psy;
    view v = {base, cx, roundi(r->curl) - cx, (int)(t * 26), (int)(t * 95), roundi(r->gold * 8), t, (float)r->h * .62f,
              (float)sx, (float)(base - r->y - 16), party * (.68f + .32f * sinf(t * 5)), t * 30};
    static float lip[W], hh[W];
    int low = 0;                    /* the lowest the open sea shows */
    for (int x = 0; x < W; x++) {
        hh[x] = (float)wave_h(r, x - cx), lip[x] = (float)base - hh[x];
        /* white water stands lower than the lip, by a ragged amount */
        top_[x] = x < cx ? (int)(lip[x] + hh[x] * .33f + 28) : (int)lip[x];
        top_[x] = clampi(top_[x], 0, H);
        if (top_[x] > low) low = top_[x];
    }
    draw_sky(off);
    for (int y = hz < 0 ? 0 : hz; y < low; y++) sea_row(y, hz, t);
    rollers(hz, t);
    shore(hz);
    if (spot == PIER && r->lit > 0) wheel_lights(hz, fminf(1, fminf((float)r->lit / .7f, (2 - (float)r->lit) * 8 + .3f)), t);
    draw_gulls((float)dt, (float)r->cam);
    for (int x = 0; x < W; x++) {
        float g = (float)(x - cx), f;
        if (top_[x] >= H || lip[x] >= H) continue;
        if (g < 0) { white_water(&v, x, g, lip[x], hh[x]); continue; }
        f = g >= v.tw ? 0 : g < 1 ? 1 : powf(1 - g / v.tw, 1.7f);
        int shine = g >= v.tw && x > SX - 46 && x < SX + 46; /* the sun on the face */
        if (v.pa > .01f) column(&v, x, g, lip[x], hh[x], f, g < 30, 1, shine);
        else if (g < 30) column(&v, x, g, lip[x], hh[x], f, 1, 0, 0);
        else if (shine) column(&v, x, g, lip[x], hh[x], f, 0, 0, 1);
        else column(&v, x, g, lip[x], hh[x], f, 0, 0, 0);
        int wx = x + v.scroll;
        if (f == 0 && (wx * 7 & 15) < 3) { /* spray along the lip */
            px(x, (int)(lip[x] - 1), WHITE);
            if ((wx * 3 & 31) < 4) px(x, (int)(lip[x] - 2), FOAM[1]);
        }
    }
    /* wake, spray and the golden wave's sparks */
    for (int i = 0; i < r->trails; i++) {
        const wake *p = &r->trail[i];
        if (p->rainbow) { /* a boost: six stripes, narrowing with age */
            const wake *q = i && p[-1].rainbow ? p - 1 : p;
            for (int k = 0; k < 6; k++) {
                float o = ((float)k - 2.5f) * (.6f + p->l * 1.6f);
                seg((pt){(float)cx + q->g, (float)base - q->y + o}, (pt){(float)cx + p->g, (float)base - p->y + o}, p->l > .5f ? 1.3f : .8f, PSY[0][(k * 10 + (int)(t * 40)) & 63]);
            }
            continue;
        }
        float w = (1.1f - p->l) * 3 + 1;
        for (int k = 0; k < 3; k++)
            if (p->l > .25f + (float)k * .2f) px((int)((float)cx + p->g) + (int)(p->g * 13 + (float)(k * 7)) % 3, (int)((float)base - p->y + (float)(k - 1) * w), FOAM[p->l > .7f ? 0 : 2]);
    }
    for (int i = 0; i < r->parts; i++) {
        const part *p = &r->part[i];
        if (p->y < 0) continue;
        int a = (int)((float)cx + p->g), b = (int)((float)base - p->y);
        px(a, b, p->c);
        if (p->l > .25f) px(a + 1, b, p->c), px(a, b + 1, p->c), px(a + 1, b + 1, p->c);
    }
    if (r->gold > .3)
        for (int i = 0; i < 34; i++) {
            float q = fmodf((float)i * .618f + t * (.25f + (float)(i % 5) * .05f), 1), g = fmodf((float)(i * 97) - (float)r->curl * .6f, W);
            if (g < 0) g += W;
            int a = (int)g, y = (int)((float)base - (float)wave_h(r, a - cx) * q * 1.15f);
            if ((float)(a - cx) > v.tw && (i + (int)(t * 8)) % 3)
                px(a, y, SUN), px(a + 1, y, GOLD), px(a - 1, y, GOLD), px(a, y - 1, GOLD), px(a, y + 1, GOLD);
        }
    r->sx = (float)(cx + r->gap), r->sy = (float)(base - r->y);
    if (r->state == WIPE) tumble(r, r->sx, r->sy - 2, (float)(cx + r->fall.bg), (float)(base - r->fall.by), l);
    else surfer(r, r->sx, r->sy - 2, l);
}

/* ---- pictures of tricks: one slot each for the best so far, this air and this barrel ---- */
static u32 shot[3][PW * PH];
static int free_slot(const run *r) {
    for (int i = 0; i < 3; i++)
        if (i != r->photo && i != r->tube_shot && !(r->air.on && i == r->air.shot)) return i;
    return 0;
}
static int snap(const run *r) {
    int s = free_slot(r), x = clampi(roundi(r->sx - PW / 2), 0, W - PW), y = clampi(roundi(r->sy - PH * .62f), 0, H - PH);
    for (int i = 0; i < PW; i++) memcpy(shot[s] + i * PH, &PIX(x + i, y + PH - 1), PH * 4);
    return s;
}
void take_photos(run *r) {
    air *A = &r->air;
    if (A->on && ((A->shot < 0 && r->vy < 40) || (A->grab && !A->pose))) A->shot = -1, A->shot = snap(r), A->pose = A->grab;
    if (r->tube_t > .45 && r->tube_shot < 0) r->tube_shot = snap(r);
    if (r->need && r->state == RIDE) r->photo = -1, r->photo = snap(r), r->need = 0;
}
void draw_photo(const run *r, int x, int y) {
    for (int i = 0; i < PW; i++) memcpy(&PIX(x + i, y + PH - 1), shot[r->photo] + i * PH, PH * 4);
}
/* the surfer drawn small, then enlarged */
void portrait(look l, int x0, int y0, int k) {
    enum { w = 80, h = 68 };
    static u32 keep[w * H], p[w * h];
    run f;
    memset(&f, 0, sizeof f);
    f.th = f.want = .1, f.crouch = .3;
    memcpy(keep, buf, sizeof keep);
    rect(0, 0, w, H, PLUM);
    surfer(&f, 40, 53, l);
    for (int x = 0; x < w; x++)
        for (int y = 0; y < h; y++) p[x * h + y] = PIX(x, y);
    memcpy(buf, keep, sizeof keep);
    for (int x = 0; x < w; x++)
        for (int y = 0; y < h; y++)
            if (p[x * h + y] != PLUM) box(x0 + x * k, y0 + y * k, k, k, p[x * h + y]);
}
