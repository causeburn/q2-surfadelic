/* The surfing itself: wave, board, tricks and scoring. A fixed 1/60 s step. */
#include "game.h"
#include <stdio.h>
#define ART_TABLES
#include "art.h"

run R;
static u32 seed_ = 1;
void rnd_seed(u32 s) { seed_ = s % 2147483647u ? s % 2147483647u : 1; }
double rnd(void) {
    seed_ = (u32)((uint64_t)seed_ * 16807 % 2147483647u);
    return seed_ / 2147483647.0;
}

/* tuned numbers */
#define CURL 80
#define GRAV 235
#define CLEAN .75
#define SLOPPY 1.45
#define PUSH 155
#define DOWN 340
#define UP 150
#define DRAG .42
#define TOP 370                     /* top speed */
#define BOOST 2                     /* seconds */
#define BOOST_TOP 60                /* how much faster a boost can go */
#define SPIN_K 2.2                  /* the board spins faster than the thumb */
#define SET 38                      /* a set grows for 30 s, its last wave is golden, then a lull */

static double set_t(double t) { return fmod(t + 4, SET); }
static int is_gold(double t) { return set_t(t) >= 21 && set_t(t) < 32; }
double wave_base(double t) {
    double c = set_t(t);
    return 106 + 68 * (c < 32 ? smooth(0, 27, c) : 1 - smooth(32, 37, c));
}
double wave_h(const run *r, double g) {
    return r->h * (1 - .3 * smooth(170, 460, g)) + sin((g + r->curl) * .035) * 1.5;
}
double curtain(const run *r, double g) {
    double w = r->h * .62;
    return g >= w ? 0 : g <= 0 ? 1 : pow(1 - g / w, 1.7);
}

static const int GOAL[2][2] = {{28000, 5000}, {3700, 700}};
int first_goal(int m, double len) { return roundi(GOAL[m][0] * (len / 180) / 50) * 50; }

void new_run(run *r, int mode, double len, int demo) {
    memset(r, 0, sizeof *r);
    r->mode = mode, r->demo = demo, r->len = r->remain = len;
    r->gap = 170, r->y = 90, r->th = r->want = -.6, r->s = 210, r->h = wave_base(0);
    r->ext_len = 30, r->combo = 1, r->crouch = .4, r->bub = -1, r->bd = -1;
    r->photo = r->tube_shot = -1, r->air.shot = -1;
    strcpy(r->best_name, "-");
}

static void say(run *r, const char *s, const char *p, u32 c) {
    r->toast[1] = r->toast[0];
    snprintf(r->toast[0].s, sizeof r->toast[0].s, "%s", s);
    snprintf(r->toast[0].p, sizeof r->toast[0].p, "%s", p);
    r->toast[0].c = c, r->toast[0].t = 0;
    if (r->toasts < 2) r->toasts++;
}
/* clean tricks, combos and time in the barrel fill the meter; it waits while a boost runs */
static void stoke(run *r, double by) {
    if (r->demo || r->boost > 0 || r->stoke >= 1) return;
    if ((r->stoke += by) < 1) return;
    r->stoke = 1;
    r->ev |= 1u << S_FULL;
}
int boost(run *r) {
    if (r->state != RIDE || r->stoke < 1) return 0;
    r->stoke = 0, r->boost = BOOST;
    if (r->tube_t > 0) { /* the slingshot: the longer in the barrel, the harder it throws you out */
        double kick = fmin(110, 40 + r->tube_t * 30);
        r->over = BOOST_TOP, r->s = fmin(TOP + BOOST_TOP, r->s + kick);
        say(r, "Slingshot!", "", GOLD);
    }
    r->ev |= 1u << S_BOOST;
    return 1;
}
static void award(run *r, const char *name, double pts, u32 c, int shot) {
    char p[20] = "";
    int same = !strcmp(r->last, name);
    stoke(r, clampd(pts / 5000, .05, .28) * (same ? .6 : 1) * (1 + .1 * (r->combo - 1)));
    if (r->golden) pts *= 2, c = GOLD;
    int won = roundi((same ? pts * .6 : pts) * r->combo / 10) * 10;
    if (!same && r->combo < 5) r->combo++;
    snprintf(r->last, sizeof r->last, "%s", name);
    r->combo_t = 5, r->lit = 2, r->score += won;
    if (won > r->best) {
        r->best = won;
        snprintf(r->best_name, sizeof r->best_name, "%s", name);
        r->photo = shot, r->need = shot < 0;
    }
    if (r->mode == SCORE) snprintf(p, sizeof p, "+%s", num(won));
    say(r, name, p, c);
    r->ev |= 1u << S_PTS;
}
static void add_part(run *r, part p) { if (r->parts < PARTS) r->part[r->parts++] = p; }
static void splash(run *r, int n, double p) {
    for (int i = 0; i < n; i++) {
        part q;
        q.g = (float)(r->gap + (rnd() - .5) * 14);
        q.y = (float)(r->y + rnd() * 4);
        q.vx = (float)(r->vx * .35 + (rnd() - .5) * 110 * p);
        q.vy = (float)(30 + rnd() * 130 * p);
        q.l = (float)(.4 + rnd() * .5);
        q.c = FOAM[(int)(rnd() * 5)];
        add_part(r, q);
    }
}
/* one bubble at a time, 8 s apart; a barrel always gets its line */
static void speak(run *r, int k) {
    if (k != SAY_PITTED && r->el < r->talk_at) return;
    r->bub = k, r->bub_t = -.25, r->talk_at = r->el + 8;
}
static void wipe(run *r, const char *why) {
    if (r->state != RIDE) return;
    r->state = WIPE, r->end = why, r->end_t = 0, r->shake = .5;
    r->fall.vx = r->vx * .5, r->fall.vy = fmax(60, -r->vy * .4), r->fall.rot = 0;
    r->fall.bg = r->gap, r->fall.by = r->y, r->fall.bvx = r->vx * .6 + 40, r->fall.bvy = 170, r->fall.bth = r->th;
    splash(r, 46, 1.4);
    r->ev |= 1u << S_WIPE;
}

/* the turn a board makes by itself between take-off and landing, the short way round */
static double natural(double dir, double a, double vx) {
    double nat = wrap(dir - a);
    if (vx >= 0 && nat > 0) nat -= TAU;
    if (vx < 0 && nat < 0) nat += TAU;
    return nat;
}

static void land(run *r, double hh) {
    air *A = &r->air;
    r->y = hh - 1;
    double dir = atan2(r->vy, r->vx), off = fabs(wrap(r->th - dir));
    int tiny = A->t < .5 && fabs(A->rot) < 4;
    if (off > SLOPPY && !tiny) { wipe(r, "Bad landing"); return; }
    int clean = off < CLEAN;
    r->s = clampd(hypot(r->vx, r->vy) * (clean ? 1 : .6), 90, TOP + r->over);
    if (tiny && off > 1) r->s = 95;
    r->th = wrap(r->th);
    if (tiny && off > SLOPPY) r->th = dir;
    r->want = r->th, r->spin = 0, r->crouch = 1;
    splash(r, clean ? 16 : 28, 1);
    r->ev |= 1u << S_LAND;
    if (!tiny) {
        int n = roundi((A->rot - natural(dir, A->a, r->vx)) / TAU), k = n < 0 ? -n : n;
        int grab = A->held > .3, rev = r->vx >= 0 ? n > 0 : n < 0;
        char nm[32];
        if (k) snprintf(nm, sizeof nm, "%s%s%d%s", clean ? "" : "Sloppy ", rev ? "Reverse " : "", k * 360, grab ? " grab" : " air");
        else snprintf(nm, sizeof nm, "%s%s%s%s", clean ? "" : "Sloppy ", rev ? "Reverse " : "", A->top > 70 ? "Big " : "", grab ? "grab" : "air");
        double p = (200 + A->top * 4 + 550 * pow(k, 1.35) + (grab ? 300 * pow(A->held, 1.15) : 0)) *
                   (rev ? 1.25 : 1) * (A->g < 130 ? 1.5 : 1) * (clean ? 1.2 : .5);
        r->airs++;
        award(r, nm, p, clean ? (k ? GOLD : AQUA) : WHITE, A->shot);
        if (!clean) speak(r, SAY_DUDE);
        else if (k >= 2 || (rev && k)) speak(r, SAY_GNARLY);
        else if (A->held >= .8) speak(r, SAY_LOOSE);
        r->s = fmin(TOP + r->over, r->s + (clean ? 20 + k * 25 : 0));
    }
    A->on = 0;
}

static void fly(run *r, double units, double d, double dC, double metre) {
    air *A = &r->air;
    A->t += DT;
    A->still = fabs(units) < .08 ? A->still + DT : 0;
    A->grab = A->still > .18 && A->t > .25;
    if (A->grab) A->held += DT;
    r->spin += d * SPIN_K;
    double m = r->spin * fmin(1, DT * 22), hh = wave_h(r, r->gap);
    r->spin -= m, r->th += m, A->rot += m;
    r->vy -= GRAV * DT;
    r->gap += r->vx * DT - dC;
    r->dist += hypot(r->vx, r->y > 3 ? r->vy : 0) * DT / 10 * metre;
    r->y += r->vy * DT;
    A->top = fmax(A->top, r->y - hh);
    A->ok = fabs(wrap(r->th - atan2(r->vy, r->vx))) < CLEAN;
    r->crouch += ((A->grab ? 1.05 : .6) - r->crouch) * DT * 6;
    hh = wave_h(r, r->gap);
    if (r->y <= hh && r->vy < 0) land(r, hh);
}

static void ride(run *r, double d, double dC, double metre) {
    r->want = clampd(r->want + d, r->th - 1.5, r->th + 1.5);
    double m = clampd((r->want - r->th) * fmin(1, DT * 18), -8 * DT, 8 * DT);
    r->th += m;
    double sn = sin(r->th), cs = cos(r->th), pow_ = 1.1 - .45 * smooth(200, 430, r->gap);
    r->s += (-sn * (sn < 0 ? DOWN : UP) * pow_ - DRAG * (r->s - PUSH + 55 * smooth(170, 300, r->gap))) * DT - fabs(m) * 6;
    if (r->boost > 0) r->boost -= DT, r->over = BOOST_TOP, r->s += 240 * DT; /* it waits while you're in the air */
    else r->over = fmax(0, r->over - 40 * DT);
    r->s = clampd(r->s, 40, TOP + r->over);
    r->vx = r->s * cs, r->vy = r->s * sn - fmax(0, 80 - r->s) * .9;
    r->gap += r->vx * DT - dC;
    r->dist += hypot(r->vx, r->y > 3 ? r->vy : 0) * DT / 10 * metre;
    r->y += r->vy * DT;
    r->crouch += ((fabs(m) / DT > 2 ? .9 : .35) - r->crouch) * DT * 8;
    if (r->y < 3) {
        r->y = 3;
        if (sn < 0) r->s = fmax(60, r->s + r->s * 1.7 * sn * DT);
    }
    double hh = wave_h(r, r->gap), v = r->y / hh;
    if (fabs(m) > .035 && r->s > 110)
        for (int i = 0; i < 2; i++) {
            part q;
            q.g = (float)(r->gap - cs * 14), q.y = (float)(r->y - sn * 12);
            q.vx = (float)(r->vx * .5 + (m > 0 ? sn : -sn) * 70 + (rnd() - .5) * 50);
            q.vy = (float)(r->vy * .4 + 40 + rnd() * 70);
            q.l = (float)(.3 + rnd() * .35);
            q.c = FOAM[(int)(rnd() * 4)];
            add_part(r, q);
        }
    /* lip turn and cutback */
    if (v > .76 && sn > .35) r->top = 1;
    if (r->top && v < .5) r->top = 0;
    if (r->top && sn < -.35) r->top = 0, splash(r, 14, 1), award(r, "Snap", 220, AQUA, -1);
    if (cs < -.6) r->left = 1;
    if (r->left && cs > .6) r->left = 0, award(r, "Cutback", 260, AQUA, -1);
    /* barrel */
    double f = curtain(r, r->gap), dv = 1 - v;
    if (f > .06 && r->float_t == 0 && dv >= f - .1) {
        r->tube_t += DT, stoke(r, DT * .28);
        if (r->mode == DIST) r->dist += DT * 6 * metre;
    } else if (r->tube_t > 0) {
        if (r->tube_t > .5) {
            char nm[32];
            snprintf(nm, sizeof nm, "Barrel %.1fS", r->tube_t);
            r->best_tube = fmax(r->best_tube, r->tube_t);
            award(r, nm, 500 * pow(r->tube_t, 1.3), GOLD, r->tube_shot);
            if (r->tube_t >= 1) speak(r, SAY_PITTED);
            r->s = fmin(TOP + r->over, r->s + 40);
        }
        r->tube_t = 0, r->tube_shot = -1;
    }
    if (r->y >= hh) {
        if (r->vy > 70 && f < .06) {
            memset(&r->air, 0, sizeof r->air);
            r->air.on = 1, r->air.a = r->th, r->air.g = r->gap, r->air.shot = -1;
            r->vy *= 1.12;
            if (r->over > 0) r->vy = fmin(r->vy, 340); /* higher than usual, but the wave stays in reach */
            r->top = 0, r->spin = 0;
            splash(r, 18, 1);
            r->ev |= 1u << S_LAUNCH;
        } else r->y = hh, r->float_t += DT;
    } else if (r->float_t > 0 && v < .93) {
        if (r->float_t > .45) award(r, "Floater", 420 * r->float_t, AQUA, -1);
        r->float_t = 0;
    }
}

static void clock_down(run *r) {
    int a = (int)ceil(r->remain), b = (int)ceil(r->remain -= DT);
    if (a != b && b <= 5 && b > 0) r->ev |= 1u << S_BEEP;
    if (r->remain > 0) return;
    double val = r->mode == SCORE ? r->score : r->dist;
    if (val >= r->goal) {
        char p[20];
        int more = GOAL[r->mode][1];
        r->ext++, r->remain += r->ext_len;
        snprintf(p, sizeof p, "+%d SEC", (int)r->ext_len);
        say(r, "Keep surfing!", p, GOLD);
        speak(r, SAY_LOOSE);
        r->goal = roundi((r->goal + more * (1 + (r->mode == SCORE ? .3 : .07) * r->ext) * r->ext_len / 30) / 50) * 50;
        if (val >= r->goal) r->goal = (int)ceil((val + more * .6) / 50) * 50;
        r->ext_len = fmax(9, r->ext_len - 3);
        r->ev |= 1u << S_EXT;
    } else if (!r->air.on) {
        r->remain = 0, r->state = DONE, r->end = "Time up", r->end_t = 0;
        r->ev |= 1u << S_DONE;
    } else r->remain = .001;
}

void step(run *r, double units) {
    r->el += DT;
    r->h += (wave_base(r->el) - r->h) * fmin(1, DT * 2);
    r->combo_t -= DT;
    if (r->combo_t < 0 && r->combo > 1) r->combo = 1, r->last[0] = 0;
    for (int i = 0; i < r->toasts; i++) r->toast[i].t += DT;
    while (r->toasts && r->toast[r->toasts - 1].t >= 1.9) r->toasts--;
    r->shake = fmax(0, r->shake - DT), r->lit = fmax(0, r->lit - DT);
    if (r->bub >= 0 && (r->bub_t += DT) > 1.8) r->bub = -1;
    if (!r->demo && r->pb && r->beat == 0 && r->state == RIDE && floor(r->mode == SCORE ? r->score : r->dist) > r->pb) {
        char p[20];
        r->beat = r->el;
        snprintf(p, sizeof p, "Beat %s%s", num(r->pb), r->mode == SCORE ? "" : " M");
        say(r, "New best!", p, GOLD);
        r->ev |= 1u << S_BEST;
    }
    r->psy = clampd(r->psy + (r->beat > 0 && r->el - r->beat < 8 ? DT * 2 : -DT), 0, 1);
    int was = r->golden;
    r->golden = is_gold(r->el);
    r->gold = clampd(r->gold + (r->golden ? DT : -DT) * 1.1, 0, 1);
    if (r->golden && !was && r->state == RIDE) say(r, "Golden wave!", "Everything *2", GOLD), r->ev |= 1u << S_GOLD;
    double metre = r->golden && r->mode == DIST ? 2 : 1;

    double Vc = CURL + (r->mode == DIST ? fmin(45, r->el * .25) : fmin(14, r->el * .07)) + fmax(0, r->gap - 180) * .6;
    if (r->air.on) Vc *= .7;
    Vc *= .62 + .38 * smooth(30, 130, r->gap);
    if (r->tube_t > 0 && r->boost <= 0 && r->state == RIDE) Vc += (clampd(r->vx, 45, 200) - Vc) * .7; /* the curl keeps pace, so barrels last */
    double dC = Vc * DT;
    r->curl += dC;

    int n = 0;
    for (int i = 0; i < r->parts; i++) {
        part p = r->part[i];
        p.l -= (float)DT;
        if (p.l <= 0) continue;
        p.vy -= (float)(330 * DT), p.g += (float)(p.vx * DT - dC), p.y += (float)(p.vy * DT);
        r->part[n++] = p;
    }
    r->parts = n, n = 0;
    for (int i = 0; i < r->trails; i++) {
        wake p = r->trail[i];
        p.g -= (float)dC, p.y += (float)(14 * DT), p.l -= (float)DT;
        if (p.l > 0) r->trail[n++] = p;
    }
    r->trails = n;

    if (r->state != RIDE) {
        r->end_t += DT;
        if (r->state == WIPE) {
            r->fall.vy -= 300 * DT, r->fall.bvy -= 300 * DT, r->fall.rot += 9 * DT;
            r->gap += (r->fall.vx * exp(-r->end_t * 2) - Vc * .35) * DT;
            r->y = fmax(4, r->y + r->fall.vy * DT);
            r->fall.bg += (r->fall.bvx - Vc * .4) * DT;
            r->fall.by = fmax(2, r->fall.by + r->fall.bvy * DT);
            r->fall.bth += (r->fall.by > 2 ? 11 : 0) * DT;
        } else r->gap += 60 * DT, r->y += (r->h * .3 - r->y) * DT, r->th *= 1 - DT * 3;
        return;
    }
    double d = -units * TAU / 200;
    if (r->air.on) fly(r, units, d, dC, metre);
    else ride(r, d, dC, metre);
    if (r->state != RIDE) return;
    int glow = r->boost > 0;
    if ((!r->air.on || glow) && r->trails < TRAIL)
        r->trail[r->trails++] = (wake){(float)(r->gap - cos(r->th) * 22), (float)(r->y - sin(r->th) * 19), 1.1f, glow};
    double f = curtain(r, r->gap), dv = 1 - r->y / wave_h(r, r->gap);
    if (r->gap < 5 || (f > .12 && dv < f - .2)) {
        if (r->tube_t > .5) r->best_tube = fmax(r->best_tube, r->tube_t);
        wipe(r, "Caught by the lip");
        return;
    }
    if (!r->demo) clock_down(r);
}

/* the demo surfer behind the menus; it turns the same wheel a player does */
double bot(run *r, int spins) {
    if (r->air.on) {
        air *A = &r->air;
        double hh = wave_h(r, r->gap), tl = fmax(.02, (r->vy + sqrt(fmax(0, sq(r->vy) + 2 * GRAV * (r->y - hh)))) / GRAV);
        double nat = natural(atan2(r->vy - GRAV * tl, r->vx), A->a, r->vx);
        if (!A->has_n) A->has_n = 1, A->n = A->t < .1 && r->vy > 150 ? (r->vx >= 0 ? -spins : spins) : 0;
        return clampd(-(nat + A->n * TAU - A->rot - r->spin) / fmax(.1, tl - .12) * DT * 200 / TAU / SPIN_K, -7, 7);
    }
    double v = r->y / wave_h(r, r->gap), steep = clampd((r->gap - 70) / 170, 0, 1);
    if (v < .16) r->bd = 1;
    if (v > .98 || (r->bd > 0 && sin(r->th) < -.7 && v > .6)) r->bd = -1;
    double want = r->bd > 0 ? .75 + .6 * steep : -(.45 + .45 * steep);
    if (r->gap < 95) want = r->bd > 0 ? .45 : -.3;
    return clampd(-wrap(want - r->want) * 200 / TAU * .16, -5, 5);
}
