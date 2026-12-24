/* Screens, the score display, names, top 10s and the save file. */
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#define ART_TABLES
#include "art.h"

#define ART(name) (const u32 *)(const void *)(art_bin + name##_AT), name##_W, name##_H
int scr = WHO, sound_mode = SND_ALL, quit, volume = -1;

typedef struct { const char *name; u32 c; } swatch;
static const struct { const char *name, *wear; swatch c[3]; } LOOK[2] = {
    {"Babe", "Bikini", {{"Pink", RGB(0xff5fb0)}, {"White", RGB(0xfff8e4)}, {"Violet", RGB(0x8a4fe0)}}},
    {"Dude", "Shorts", {{"Coral", RGB(0xff4f5e)}, {"Lemon", RGB(0xffd42e)}, {"Blue", RGB(0x2f6fe0)}}}};
static const char *const SOUND[3] = {"Sound: all", "Sound: effects", "Sound: off"};
static const char LET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
enum { LETS = sizeof LET - 1, ROWS = 10 };

/* everything that is kept between plays */
typedef struct { char n[6]; int v; } row;
static struct {
    char name[6];
    int who, colour[2], board, seen;
    row table[2][ROWS];
    int best[2];
} S = {"KAI", 0, {0, 0}, 0, 0,
       {{{"MAKO", 62000}, {"LANI", 51500}, {"REEF", 43200}, {"JUNO", 34600}, {"FINN", 27800}, {"SKYE", 20500}, {"OTIS", 14600}, {"CORA", 9400}, {"BODHI", 5800}, {"PIP", 2500}},
        {{"LANI", 5200}, {"REEF", 4600}, {"MAKO", 4050}, {"SKYE", 3500}, {"CORA", 2900}, {"OTIS", 2200}, {"JUNO", 1600}, {"PIP", 1000}, {"FINN", 600}, {"BODHI", 250}}},
       {0, 0}};
static char save_path[512];
static int dirty;

static int sel, mine = -1, tab, qualify, event_, back_to_surfer;
static double acc, pend;
static struct { char l[6]; int i, table; } edit;
static double fps_, ms_;
void perf(double fps, double ms) { fps_ = fps, ms_ = ms; }

/* ---- the save: one "key value" line each, so newer versions can read older saves ---- */
static int good_name(const char *s) {
    if (!*s || strlen(s) > 5) return 0;
    for (; *s; s++) if (!strchr(LET, *s)) return 0;
    return 1;
}
static void under(char *d, const char *s, char from, char to) { /* spaces travel as underscores */
    for (; (*d = *s == from ? to : *s); d++, s++) {}
}
static void load(void) {
    FILE *f = fopen(save_path, "r");
    char line[80], n[16], m[16];
    int a, b, c, d, rows[2] = {0, 0};
    row t[2][ROWS];
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "name %15s", n) == 1) { under(m, n, '_', ' '); if (good_name(m)) strcpy(S.name, m); }
        else if (sscanf(line, "look %d %d %d %d", &a, &b, &c, &d) == 4) S.who = clampi(a, 0, 1), S.colour[0] = clampi(b, 0, 2), S.colour[1] = clampi(c, 0, 2), S.board = clampi(d, 0, 2), S.seen = 1;
        else if (sscanf(line, "sound %d", &a) == 1) sound_mode = clampi(a, 0, 2);
        else if (sscanf(line, "best %d %d", &a, &b) == 2) S.best[0] = a > 0 ? a : 0, S.best[1] = b > 0 ? b : 0;
        else if (sscanf(line, "row %d %15s %d", &a, n, &b) == 3 && (a == 0 || a == 1) && rows[a] < ROWS && b > 0) {
            under(m, n, '_', ' ');
            if (good_name(m)) strcpy(t[a][rows[a]].n, m), t[a][rows[a]++].v = b;
        }
    }
    fclose(f);
    for (int e = 0; e < 2; e++) {
        int ok = rows[e] == ROWS;
        for (int i = 1; ok && i < ROWS; i++) ok = t[e][i].v <= t[e][i - 1].v;
        if (ok) memcpy(S.table[e], t[e], sizeof t[e]);
    }
}
void save_now(void) {
    char tmp[520], n[16];
    if (!dirty || !*save_path) return;
    snprintf(tmp, sizeof tmp, "%s.new", save_path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    under(n, S.name, ' ', '_');
    fprintf(f, "name %s\n", n);
    if (S.seen) fprintf(f, "look %d %d %d %d\n", S.who, S.colour[0], S.colour[1], S.board);
    fprintf(f, "sound %d\nbest %d %d\n", sound_mode, S.best[0], S.best[1]);
    for (int e = 0; e < 2; e++)
        for (int i = 0; i < ROWS; i++) under(n, S.table[e][i].n, ' ', '_'), fprintf(f, "row %d %s %d\n", e, n, S.table[e][i].v);
    int ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (ok && !rename(tmp, save_path)) dirty = 0;
    else remove(tmp);
}
void ui_init(const char *path) {
    snprintf(save_path, sizeof save_path, "%s", path);
    load();
    scr = S.seen ? MENU : WHO;
    new_run(&R, SCORE, 180, 1);
}

/* ---- moving about ---- */
static look look_of(int who, int c) { return (look){who == 0, S.board, LOOK[who].c[c].c}; }
static look mine_(void) { return look_of(S.who, S.colour[S.who]); }
static void to_menu(void) {
    scr = MENU, acc = 0;
    if (!R.demo) new_run(&R, SCORE, 180, 1);
}
static void start(int mode) {
    new_run(&R, mode, 180, 0);
    R.goal = first_goal(mode, 180), R.pb = S.best[mode], R.intro = 2.6;
    scr = RUN, pend = 0;
    audio_restart_music();
}
static void finish(void) {
    int v = (int)floor(R.mode == SCORE ? R.score : R.dist);
    scr = RESULT, R.val = v, tab = R.mode;
    if (v > S.best[R.mode]) S.best[R.mode] = v, dirty = 1, save_now();
    qualify = v > S.table[tab][ROWS - 1].v;
}
static void open_name(int table) {
    snprintf(edit.l, sizeof edit.l, "%-5s", S.name);
    edit.i = table ? 5 : 0, edit.table = table, acc = 0, scr = NAME;
}
static void save_name(void) {
    char o[6];
    int n = 0;
    for (int i = 0; i < 5; i++) /* no spaces at the start, none doubled */
        if (edit.l[i] != ' ' || (n && o[n - 1] != ' ')) o[n++] = edit.l[i];
    while (n && o[n - 1] == ' ') n--;
    o[n] = 0;
    strcpy(S.name, n ? o : "KAI");
    dirty = 1;
    if (edit.table) {
        row *t = S.table[R.mode];
        int i = ROWS - 1;
        for (; i > 0 && t[i - 1].v < R.val; i--) t[i] = t[i - 1];
        strcpy(t[i].n, S.name), t[i].v = R.val;
        mine = i, scr = TABLE;
    } else scr = SURFER, sel = 0;
    save_now();
}
static void next_sound(void) { sound_mode = (sound_mode + 1) % 3, dirty = 1, save_now(); }
static void pick(int *v, int k, int max) { *v = clampi(*v + (k == K_NEXT) - (k == K_PREV), 0, max); }

void key(int k) {
    int ok = k == K_CENTRE, back = k == K_RETURN;
    if (scr == RUN) {
        if (ok) boost(&R); /* its sound comes with the next step */
        if ((back || k == K_PLAY) && R.state == RIDE) scr = PAUSE, sel = 0, acc = 0, audio_sfx(S_OK), volume_ask(-1);
        return;
    }
    audio_sfx(S_OK);
    switch (scr) {
    case PAUSE:
        if (back || k == K_PLAY || (ok && sel == 0)) scr = RUN, pend = 0;
        else if (ok && sel == 1) next_sound();
        else if (ok) sel = 0, to_menu();
        else if (volume >= 0) volume = clampi(volume + (k == K_NEXT ? 4 : -4), 0, 100), volume_ask(volume);
        return;
    case MENU:
        if (back) quit = 1;
        if (!ok) return;
        if (sel < 2) event_ = sel, scr = SPOT;
        else if (sel == 2) scr = SURFER, sel = 0;
        else if (sel == 3) scr = TABLE, mine = -1;
        else next_sound();
        break;
    case SURFER:
        if (back || (ok && sel == 2)) sel = 2, to_menu();
        else if (ok && sel == 0) open_name(0);
        else if (ok) back_to_surfer = 1, scr = WHO;
        break;
    case WHO:
        if (ok) scr = COLOUR;
        else if (back && back_to_surfer) scr = SURFER;
        else if (back) quit = 1;
        else pick(&S.who, k, 1);
        break;
    case COLOUR:
        if (ok) scr = BOARD;
        else if (back) scr = WHO;
        else pick(&S.colour[S.who], k, 2);
        break;
    case BOARD:
        if (ok) {
            S.seen = dirty = 1, save_now();
            if (back_to_surfer) scr = SURFER;
            else sel = 0, to_menu();
        } else if (back) scr = COLOUR;
        else pick(&S.board, k, 2);
        break;
    case SPOT:
        if (ok) start(event_);
        else if (back) to_menu();
        else if (k != K_PLAY) spot = (spot + (k == K_NEXT ? 1 : 3)) % 4;
        break;
    case TABLE:
        if (k == K_PREV || k == K_NEXT) tab = !tab, mine = -1;
        else sel = R.demo ? 3 : R.mode, to_menu();
        return;
    case RESULT:
        if (!ok && !back) return;
        if (qualify) open_name(1);
        else sel = R.mode, to_menu();
        return;
    case NAME:
        if (k == K_PREV) edit.i = clampi(edit.i - 1, 0, 5);
        else if (k == K_NEXT) edit.i = clampi(edit.i + 1, 0, 5);
        else if (back && edit.i) edit.i--;
        else if (back || (ok && edit.i == 5)) save_name();
        else if (ok) edit.i++;
    }
    acc = 0;
}
void turn(double u) {
    if (scr == RUN) { pend += u; return; }
    double det = scr == NAME ? 8 : 14;
    if (acc * u < 0) acc = 0;
    acc += u;
    while (fabs(acc) >= det) {
        int d = acc > 0 ? 1 : -1;
        acc -= d * det;
        audio_sfx(S_TICK);
        switch (scr) {
        case MENU: sel = clampi(sel + d, 0, 4); break;
        case PAUSE: case SURFER: sel = clampi(sel + d, 0, 2); break;
        case WHO: S.who = clampi(S.who + d, 0, 1); break;
        case COLOUR: S.colour[S.who] = clampi(S.colour[S.who] + d, 0, 2); break;
        case BOARD: S.board = clampi(S.board + d, 0, 2); break;
        case SPOT: spot = (spot + d + 4) % 4; break;
        case TABLE: tab = d > 0, mine = -1; break;
        case NAME:
            if (edit.i < 5) edit.l[edit.i] = LET[(int)(strchr(LET, edit.l[edit.i]) - LET + d + LETS) % LETS];
        }
    }
}
void tick(void) {
    double u = 0;
    if (scr == PAUSE) return;
    if (R.demo) {
        u = bot(&R, 1);
        if (R.state != RIDE && R.end_t > 1.5) new_run(&R, SCORE, 180, 1);
    } else if (scr == RUN) {
        u = fabs(pend) < .2 ? pend : pend * .6, pend -= u;
        if (R.intro > 0) R.intro -= DT, R.remain += R.intro > 1.6 ? DT : 0;
    } else return;
    step(&R, u);
    for (int i = 0; !R.demo && i < S_COUNT; i++) if (R.ev >> i & 1) audio_sfx(i);
    R.ev = 0;
    if (scr == RUN && R.state != RIDE && R.end_t > 2.2) finish();
}

/* ---- what is drawn over the scene ---- */
/* The Q2's glass has rounded corners, 80 px in radius by Q2 Pod's own measure, that hide what is under them.
 * This is how far in from either side something on rows y to y + h must stay, with 4 px to spare. */
int glass(int y, int h) {
    int a = 80 - y, b = y + h - (H - 80), d = clampi(a > b ? a : b, 0, 80);
    return 80 - (int)sqrtf((float)(6400 - d * d)) + 4;
}
static u32 rainbow(int i) { return PSY[0][i & 63]; }
static void list(const char *const *item, int n, int x, int y, int gap) {
    for (int i = 0; i < n; i++, y += gap) {
        int on = i == sel;
        if (on) box(x - 10, y - 6, text_w(item[i], 2) + 20, 26, INK), box(x - 10, y - 6, 4, 26, CORAL);
        text(item[i], (float)(x + (on ? 2 : 0)), (float)y, 2, on ? GOLD : WHITE, LEFT);
    }
}
static void title(const char *s, int y) { text(s, W / 2.f, (float)y, 3, GOLD, MID); }
static void hint(const char *s) { text(s, W / 2.f, 288, 2, WHITE, MID); } /* 24 letters at most */

static void bubble(void) {
    static const char *const LINE[4][2] = {{"Pitted,", "so pitted"}, {"So gnarly", 0}, {"Dude!", 0}, {"Hang loose", 0}};
    if (R.bub < 0 || R.bub_t < 0 || R.state != RIDE) return;
    const char *const *l = LINE[R.bub];
    int two = l[1] != 0, w = text_w(l[two], 2) + 18, h = (1 + two) * 18 + 11, right = R.sx < W - w - 34, full = R.bub_t >= .08;
    float hx = R.sx + (right ? 12.f : -12.f), hy = R.sy - 38;
    int y = roundi(clampf(hy - (float)h - 2, 94, (float)(H - h - 30))), in = glass(y - 2, h + 14);
    int x = roundi(clampf(right ? hx + 10 : hx - 10 - (float)w, (float)in, (float)(W - w - in)));
    int bw = full ? w : w * 3 / 5, bh = full ? h : h * 3 / 5, x0 = right ? x : x + w - bw, y0 = y + h - bh, tx = right ? x0 + 10 : x0 + bw - 10;
    for (int o = 2; o >= 0; o -= 2) {
        u32 c = o ? INK : WHITE;
        box(x0 + 3 - o, y0 - o, bw - 6 + 2 * o, bh + 2 * o, c), box(x0 - o, y0 + 3 - o, bw + 2 * o, bh - 6 + 2 * o, c);
        for (int i = 0; i < 9 + o; i++) {
            float t = 8 - (float)i * .8f;
            box((int)((float)(tx + (right ? -i : i)) - t / 2 - (float)o), y0 + bh - 1 + i, (int)(t + (float)(2 * o)), 1, c);
        }
    }
    for (int i = 0; full && i <= two; i++) text_plain(l[i], (float)x0 + (float)bw / 2, (float)(y0 + 7 + i * 18), 2, INK, MID);
}
static void hud(void) {
    char s[40];
    int score = R.mode == SCORE, t = (int)ceil(R.remain), side = glass(28, 20);
    double val = score ? R.score : R.dist;
    bubble();
    snprintf(s, sizeof s, "%s%s", num(val), score ? "" : " M"), text(s, side, 30, 2, WHITE, LEFT);
    if (R.combo > 1) snprintf(s, sizeof s, "*%d", R.combo), text(s, side, 50, 2, GOLD, LEFT);
    if (t < 0) t = 0;
    snprintf(s, sizeof s, "%d:%02d", t / 60, t % 60), text(s, W / 2.f, 7, 3, R.remain < 10 && (int)(R.remain * 3) & 1 ? CORAL : WHITE, MID);
    int ok = val >= R.goal;
    snprintf(s, sizeof s, "%s%s", ok ? "OK " : ">", num(R.goal)), text(s, W - side, 30, 2, ok ? AQUA : WHITE, RIGHT);
    box(W - side - 82, 49, 82, 6, INK), box(W - side - 81, 50, (int)(80 * clampd(val / R.goal, 0, 1)), 4, ok ? AQUA : GOLD);
    for (int i = 0; i < R.toasts && R.state != WIPE; i++) {
        const toast *q = &R.toast[i];
        float y = (float)(62 + i * 42 - fmax(0, .15 - q->t) * 80);
        if (i && q->t > 1.2) continue;
        text(q->s, W / 2.f, y, 2, q->c, MID);
        if (*q->p) text(q->p, W / 2.f, y + 19, 2, WHITE, MID);
    }
    if (R.state == RIDE) {
        int spun = R.air.on && R.air.t > .25 && fabs(R.air.rot) > 3.6;
        if (R.tube_t > .25) snprintf(s, sizeof s, "BARREL %.1f", R.tube_t), text(s, W / 2.f, 104, 3, GOLD, MID);
        if (spun) snprintf(s, sizeof s, "%d", roundi(fabs(R.air.rot) * 57.3 / 45) * 45), text(s, W - 12, 62, 3, GOLD, RIGHT);
        if (R.air.on && R.air.grab) text("Grab!", W - 12, spun ? 88 : 62, 2, AQUA, RIGHT);
        if (R.gold > .5) text("Gold *2", side, 70, 2, (int)(clock_t_ * 4) & 1 ? GOLD : SUN, LEFT);
    }
    if (R.state == RIDE) { /* the stoke meter; full, it runs with colour until Centre spends it */
        int full = R.stoke >= 1, on = full || R.boost > 0, n = (int)(116 * (R.boost > 0 ? R.boost / 2 : R.stoke));
        box(W / 2 - 60, 299, 120, 10, INK);
        for (int i = 0; i < n; i++) box(W / 2 - 58 + i, 301, 1, 6, on ? rainbow(i / 2 + (int)(clock_t_ * 40)) : AQUA);
        if (full) text("Centre: boost!", W / 2.f, 281, 2, (int)(clock_t_ * 4) & 1 ? GOLD : WHITE, MID);
    }
    if (R.intro > 0) {
        text(score ? "Score attack" : "Distance", W / 2.f, 120, 3, GOLD, MID);
        snprintf(s, sizeof s, "Goal %s%s", num(R.goal), score ? "" : " M"), text(s, W / 2.f, 150, 2, WHITE, MID);
    }
    if (R.state == WIPE && R.end_t > .25) { /* the lettering slams in, then settles */
        double q = clampd((R.end_t - .25) / .16, 0, 1), u = R.end_t - .41;
        image(ART(WIPEOUT), W / 2.f, (float)(132 + (q == 1 ? sin(u * 26) * 7 * exp(-u * 6) : 0)), (float)(1 + .7 * sq(1 - q)));
    }
    if (R.state == DONE) text("Time!", W / 2.f, 110, 4, GOLD, MID);
}

static void result(void) {
    char s[40], a[32] = "", b[32] = "";
    int score = R.mode == SCORE;
    title(R.beat > 0 ? "New best!" : R.end, 20);
    snprintf(s, sizeof s, "%s%s", num(R.val), score ? "" : " M"), text(s, W / 2.f, 48, 4, WHITE, MID);
    box(14, 85, 174, 184, INK), box(11, 82, 174, 184, WHITE);
    if (R.photo >= 0) draw_photo(&R, 19, 90);
    else box(19, 90, PW, PH, PLUM), text("No tricks", 98, 140, 2, foam[3], MID);
    /* the trick's name under the picture, on one line or two */
    snprintf(s, sizeof s, "%s", R.best ? R.best_name : "Next time!");
    for (char *w = strtok(s, " "); w; w = strtok(0, " ")) {
        char *to = *b || strlen(a) + strlen(w) >= 14 ? b : a;
        if (*to) strcat(to, " ");
        strcat(to, w);
    }
    text_plain(a, 98, *b ? 218 : 227, 2, INK, MID), text_plain(b, 98, 237, 2, INK, MID);
    const char *label[5] = {"Best", "Airs", "Barrel", score ? "Metres" : "Score", "Extra"};
    char v[5][16];
    snprintf(v[0], 16, "%s", num(R.best)), snprintf(v[1], 16, "%d", R.airs), snprintf(v[2], 16, "%.1fS", R.best_tube);
    snprintf(v[3], 16, "%s", num(score ? R.dist : R.score));
    if (R.ext) snprintf(v[4], 16, "*%d", R.ext);
    else strcpy(v[4], "-");
    for (int i = 0; i < 5; i++) text(label[i], 200, (float)(92 + i * 36), 2, foam[2], LEFT), text(v[i], W - 8, (float)(92 + i * 36), 2, GOLD, RIGHT);
    snprintf(s, sizeof s, "Goal was %s", num(R.goal));
    hint(qualify ? "Top 10! OK for name" : R.val < R.goal ? s : "OK to continue");
}
static void name_entry(void) {
    char s[24];
    title(edit.table ? "Top 10!" : "Your name", 22);
    if (edit.table) snprintf(s, sizeof s, "%s%s", num(R.val), R.mode == DIST ? " M" : ""), text(s, W / 2.f, 56, 2, WHITE, MID);
    for (int k = 0; k < 5; k++) {
        int x = 38 + k * 50, on = k == edit.i, p = (int)(strchr(LET, edit.l[k]) - LET);
        char c[3][2] = {{edit.l[k], 0}, {LET[(p + LETS - 1) % LETS], 0}, {LET[(p + 1) % LETS], 0}};
        for (int i = 0; i < 3; i++) if (c[i][0] == ' ') c[i][0] = '_';
        box(x - 3, 122, 40, 54, on ? CORAL : INK);
        if (on) text(c[1], (float)(x + 10), 96, 3, foam[3], LEFT), text(c[2], (float)(x + 10), 184, 3, foam[3], LEFT);
        (on ? text : text_plain)(c[0], (float)(x + 5), 132, 5, on ? WHITE : GOLD, LEFT);
    }
    box(292, 122, 64, 54, edit.i == 5 ? CORAL : INK), text("Done", 324, 142, 2, WHITE, MID);
    hint(edit.i == 5 ? "OK to save, Prev to edit" : "Turn for letter, then OK");
}
void draw_screens(void) {
    char s[40];
    if (scr == RUN) { hud(); return; }
    if (scr == MENU) {
        const char *item[5] = {"Score attack", "Distance", "Surfer", "Top 10", SOUND[sound_mode]};
        int e = sel == 1;
        image(ART(LOGO_BIG), 30 + LOGO_BIG_W / 2.f, 8 + LOGO_BIG_H / 2.f, 1);
        list(item, 5, 26, 146, 28);
        snprintf(s, sizeof s, "Best %s%s", num(S.table[e][0].v), e ? " M" : ""), text(s, W - glass(286, 18), 286, 2, WHITE, RIGHT);
        return;
    }
    if (scr == SPOT) {
        shade(0, 0, W, 46, .7f), shade(0, 262, W, 58, .7f);
        title(SPOT_NAME[spot], 12), text("<", 46, 14, 3, WHITE, LEFT), text(">", W - 46, 14, 3, WHITE, RIGHT);
        for (int i = 0; i < 4; i++) box(W / 2 - 31 + i * 17, 271, 10, 5, i == spot ? GOLD : foam[4]);
        hint("Turn to pick, OK to surf");
        return;
    }
    if (scr == PAUSE) {
        const char *item[3] = {"Resume", SOUND[sound_mode], "Quit run"};
        hud(), shade(70, 84, 235, 164, .8f), title("Paused", 100), list(item, 3, 104, 138, 28);
        if (volume >= 0 && sound_mode != SND_OFF) snprintf(s, sizeof s, "< Volume %d >", volume), text(s, W / 2.f, 224, 2, foam[2], MID);
        snprintf(s, sizeof s, "%.0f FPS  %.1f MS", fps_, ms_), text(s, W / 2.f, 306, 1, foam[3], MID);
        return;
    }
    shade(0, 0, W, H, .72f);
    if (scr == WHO) {
        image(ART(LOGO_SMALL), 95 + LOGO_SMALL_W / 2.f, LOGO_SMALL_H / 2.f, 1);
        text("Pick your surfer", W / 2.f, 62, 2, WHITE, MID);
        for (int i = 0; i < 2; i++) {
            int on = i == S.who, x = 14 + i * 179;
            if (on) box(x - 3, 81, 174, 190, GOLD);
            box(x, 84, 168, 184, on ? PLUM : INK), portrait(look_of(i, S.colour[i]), x + 4, 98, 2);
            text(LOOK[i].name, (float)(x + 84), 240, 3, on ? GOLD : foam[3], MID);
        }
        hint("Turn to pick, then OK");
    } else if (scr == COLOUR) {
        int n = S.colour[S.who];
        title("Pick a colour", 16), portrait(mine_(), 4, 62, 3);
        for (int i = 0; i < 3; i++) {
            int y = 74 + i * 68;
            if (i == n) box(292, y - 5, 60, 60, GOLD);
            box(297, y, 50, 50, INK), box(300, y + 3, 44, 44, LOOK[S.who].c[i].c);
        }
        snprintf(s, sizeof s, "%s %s", LOOK[S.who].c[n].name, LOOK[S.who].wear), text(s, 130, 264, 2, GOLD, MID);
        hint("OK, or Return for back");
    } else if (scr == BOARD) {
        title("Pick a board", 16), portrait(mine_(), 4, 62, 3);
        for (int i = 0; i < 3; i++) {
            int y = 72 + i * 68, on = i == S.board;
            box(254, y - 4, 114, 58, on ? GOLD : INK), box(257, y - 1, 108, 52, on ? PLUM : INK), board(311, (float)(y + 25), .2f, 0, i);
        }
        text(BOARD_NAME[S.board], 126, 264, 2, GOLD, MID), hint("OK, or Return for back");
    } else if (scr == SURFER) {
        const char *item[3] = {"Name", "Look", "Done"};
        title("Surfer", 16), portrait(mine_(), 6, 66, 3), text(S.name, 126, 262, 2, WHITE, MID), list(item, 3, 272, 110, 36), hint("OK to change");
    } else if (scr == NAME) name_entry();
    else if (scr == TABLE) {
        title(tab ? "Distance" : "Score attack", 12);
        for (int i = 0; i < ROWS; i++) {
            int y = 44 + i * 24, on = i == mine;
            if (on) box(36, y - 5, 303, 23, CORAL);
            snprintf(s, sizeof s, "%d", i + 1), text(s, 70, (float)y, 2, on ? WHITE : foam[3], RIGHT);
            text(S.table[tab][i].n, 90, (float)y, 2, on ? WHITE : GOLD, LEFT);
            snprintf(s, sizeof s, "%s%s", num(S.table[tab][i].v), tab ? " M" : ""), text(s, 328, (float)y, 2, WHITE, RIGHT);
        }
        hint("Turn for other event");
    } else result();
}

void paint(double dt) {
    draw_scene(&R, scr == PAUSE ? 0 : dt, mine_(), scr == RESULT && R.beat > 0);
    if (scr == RUN) take_photos(&R);
    draw_screens();
    float near_ = 1 - smoothf_(20, 260, (float)R.gap); /* the surf is louder close to the curl */
    audio_state(sound_mode, !R.demo && scr != PAUSE, scr == PAUSE ? 0 : (.34f + .4f * near_) * (.78f + .22f * sinf((float)clock_t_ * .8f)) * .2f);
}
