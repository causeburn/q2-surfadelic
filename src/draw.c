/* Pixels, shapes and lettering. */
#include "game.h"
#include <stdio.h>
#define ART_TABLES
#include "art.h"

u32 buf[W * H];
#define B(v) (((v) + .5f) / 16 - .5f)
const float BAY[16] = {B(0), B(8), B(2), B(10), B(12), B(4), B(14), B(6), B(3), B(11), B(1), B(9), B(15), B(7), B(13), B(5)};

void rect(int x, int y, int x1, int y1, u32 c) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    int n = y1 - y;
    if (n <= 0) return;
    for (; x < x1; x++) {
        u32 *p = &PIX(x, y1 - 1);
        for (int i = 0; i < n; i++) p[i] = c;
    }
}
void disc(float x, float y, float r, u32 c) {
    int i0 = (int)ceilf(x - r), i1 = (int)floorf(x + r);
    if (i0 < 0) i0 = 0;
    if (i1 >= W) i1 = W - 1;
    for (int i = i0; i <= i1; i++) {
        float d = r * r - ((float)i - x) * ((float)i - x);
        if (d < 0) continue;
        d = sqrtf(d);
        int a = (int)ceilf(y - d), b = (int)floorf(y + d);
        if (a < 0) a = 0;
        if (b >= H) b = H - 1;
        for (u32 *p = &PIX(i, b), *e = p + (b - a); p <= e; p++) *p = c;
    }
}
void seg(pt a, pt b, float r, u32 c) {
    float dx = b.x - a.x, dy = b.y - a.y;
    int n = (int)ceilf(sqrtf(dx * dx + dy * dy));
    if (!n) n = 1;
    for (int i = 0; i <= n; i++) disc(a.x + dx * (float)i / (float)n, a.y + dy * (float)i / (float)n, r, c);
}
/* darken a panel toward plum so words stand out */
void shade(int x, int y, int w, int h, float k) {
    int q = (int)(k * 256), x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
    u32 rb = (u32)(0x2d0038 * q), g = (u32)(0x001200 * q);
    q = 256 - q;
    for (; x < x1; x++) {
        u32 *p = &PIX(x, y1 - 1);
        for (int n = y1 - y; n--; p++)
            *p = 0xff000000u | (((*p & 0xff00ff) * (u32)q + rb) >> 8 & 0xff00ff) | (((*p & 0xff00) * (u32)q + g) >> 8 & 0xff00);
    }
}

int text_w(const char *s, int k) { return (int)strlen(s) * 6 * k - k; }
static void glyphs(const char *s, int x, int y, int k, int grow, u32 c) {
    for (; *s; s++, x += 6 * k) {
        int ch = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;
        for (int j = 0; j < 7; j++) {
            int row = FONT[ch & 127][j];
            for (int i = 0; i < 5; i++)
                if (row >> (4 - i) & 1) {
                    int X = x + i * k, Y = y + j * k;
                    if (grow) { /* the outline: one pixel all round, heavier below */
                        rect(X - 1, Y, X + k + 1, Y + k, c);
                        rect(X, Y - 1, X + k, Y + k + 2, c);
                        rect(X + 1, Y + 1, X + k + 1, Y + k + 1, c);
                    } else rect(X, Y, X + k, Y + k, c);
                }
        }
    }
}
static int place(const char *s, float x, int k, int align) {
    return roundi(x - (align == MID ? (float)text_w(s, k) * .5f : align == RIGHT ? (float)text_w(s, k) : 0));
}
void text(const char *s, float x, float y, int k, u32 c, int align) {
    int X = place(s, x, k, align);
    glyphs(s, X, (int)y, k, 1, INK);
    glyphs(s, X, (int)y, k, 0, c);
}
void text_plain(const char *s, float x, float y, int k, u32 c, int align) {
    glyphs(s, place(s, x, k, align), (int)y, k, 0, c);
}
/* an image centred on a point, at any size; clear pixels are 0 */
void image(const u32 *d, int w, int h, float cx, float cy, float z) {
    int ww = roundi((float)w * z), hh = roundi((float)h * z), x0 = roundi(cx - (float)ww / 2), y0 = roundi(cy - (float)hh / 2);
    int st = (int)(65536 / z);
    for (int j = y0 < 0 ? -y0 : 0; j < hh && y0 + j < H; j++) {
        int sy = j * st >> 16;
        const u32 *row = d + (sy < h ? sy : h - 1) * w;
        for (int i = x0 < 0 ? -x0 : 0; i < ww && x0 + i < W; i++) {
            int sx = i * st >> 16;
            u32 c = row[sx < w ? sx : w - 1];
            if (c) PIX(x0 + i, y0 + j) = c;
        }
    }
}
const char *num(double n) {
    static char ring[8][16];
    static int at;
    char *o = ring[at++ & 7], t[16];
    int v = (int)floor(n), len = snprintf(t, sizeof t, "%d", v < 0 ? 0 : v > 999999999 ? 999999999 : v), k = 0;
    for (int i = 0; i < len; i++) {
        if (i && (len - i) % 3 == 0) o[k++] = ',';
        o[k++] = t[i];
    }
    o[k] = 0;
    return o;
}
