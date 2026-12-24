/* Q2 Pod card game: draws on the panel's framebuffer and reads the player's input datagrams. */
#include "game.h"
#include "platform.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define INPUT "/tmp/q2-surfadelic.input.sock"
#define VOLUME "/tmp/q2-surfadelic.volume"
static volatile sig_atomic_t stopping;
static void on_term(int s) { (void)s; stopping = 1; }
static double now(void) { /* ms */
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
static void sleep_until(double t) {
    double d = t - now();
    if (d > 0) usleep((useconds_t)(d * 1000));
}

/* the folder we live in: Q2_APP_DIR, or on older firmware the program's own */
static char dir[400] = ".";
static const char *in_dir(const char *name) {
    static char ring[4][512];
    static int at;
    char *o = ring[at++ & 3];
    snprintf(o, sizeof ring[0], "%s/%s", dir, name);
    return o;
}
static void find_dir(void) {
    const char *e = getenv("Q2_APP_DIR");
    if (e && *e && strlen(e) < sizeof dir) { strcpy(dir, e); return; }
    ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 1);
    char *slash = n > 0 ? (dir[n] = 0, strrchr(dir, '/')) : 0;
    if (slash && slash > dir) *slash = 0;
    else strcpy(dir, "/mnt/mmc/.surfadelic");
}

/* ---- the Q2's volume: ask in a file, hear back as "v LEVEL [soft]" ---- */
void volume_ask(int level) {
    FILE *f = fopen(VOLUME ".new", "w");
    if (!f) return;
    if (level < 0) fputs("?\n", f);
    else fprintf(f, "%d\n", level);
    if (!fclose(f)) rename(VOLUME ".new", VOLUME);
}

/* ---- input ---- */
static int input = -1;
static int open_input(void) {
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = INPUT};
    input = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    unlink(INPUT);
    return input >= 0 && !bind(input, (struct sockaddr *)&a, sizeof a);
}
static void message(const char *m) {
    static const int code[] = {218, 170, 171, 222, 223}; /* Centre, Return, Play/Pause, Previous, Next */
    static double down[5] = {-1e9, -1e9, -1e9, -1e9, -1e9};
    int n, level, used = 0;
    char way;
    if (sscanf(m, "w %d", &n) == 1) turn(-n); /* the firmware counts anticlockwise */
    else if (sscanf(m, "k %c %d", &way, &n) == 2) {
        for (int i = 0; i < 5; i++)
            if (n == code[i]) {
                double t = now();
                if (way == 'd' && t - down[i] > 700) key(i); /* a held key repeats */
                down[i] = way == 'd' ? t : -1e9;
            }
    } else if (sscanf(m, "v %d%n", &level, &used) == 1) {
        volume = clampi(level, 0, 100);
        while (m[used] == ' ') used++;
        if (m[used]) audio_soft_volume(m + used);
    }
}
static int read_input(int wait) { /* 1 when something came */
    struct pollfd p = {input, POLLIN, 0};
    int any = 0;
    if (wait && poll(&p, 1, wait) <= 0) return 0;
    for (char m[64]; ;) {
        ssize_t n = recv(input, m, sizeof m - 1, 0);
        if (n <= 0) return any;
        m[n] = 0, any = 1, message(m);
    }
}

int main(int argc, char **argv) {
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    struct sigaction act = {.sa_handler = on_term};
    sigaction(SIGTERM, &act, 0), sigaction(SIGINT, &act, 0);
    find_dir();
    int fb = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fb < 0 || ioctl(fb, FBIOGET_VSCREENINFO, &var) || ioctl(fb, FBIOGET_FSCREENINFO, &fix)) { perror("surfadelic: /dev/fb0"); return 1; }
    /* the Q2's panel only: 320 x 375 on its side, 32 bits, red at 16 */
    u32 stride = fix.line_length / 4, rows = fix.line_length ? fix.smem_len / fix.line_length : 0, front = var.yoffset;
    if (rows > var.yres_virtual) rows = var.yres_virtual;
    if (var.xres != H || var.yres != W || var.bits_per_pixel != 32 || var.red.offset != 16 || stride < H || rows < W || front > rows - W) {
        fprintf(stderr, "surfadelic: not the Q2's screen\n");
        return 1;
    }
    u32 *panel = mmap(0, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    if (panel == MAP_FAILED || !open_input()) { perror("surfadelic: start"); return 1; }
    unlink(VOLUME);
    mkdir(in_dir("userdata"), 0755);
    scene_init();
    rnd_seed((u32)time(0));
    ui_init(in_dir("userdata/save.txt"));
    audio_start(argc > 1 ? argv[1] : "", argc > 2 ? argv[2] : 0, in_dir("music.mp3"));
    volume_ask(-1);

    /* Two pages: draw the hidden one, then the pan waits for the panel's next refresh. The game steps once a refresh,
     * so motion is even. If drawing can't keep up it shows every second refresh with two steps instead. */
    int flip = rows >= 2 * W && (front == 0 || front == W), half = 0, steps = 1, slow = 0, fast = 0;
    u32 page = front;
    const double tick_ms = 1000 / 60.;
    double last = now(), owed = 0, mean = tick_ms, work = 0;
    while (!quit && !stopping) {
        int still = scr == PAUSE; /* nothing moves: draw only after a key, so the battery rests */
        double t0 = now();
        if (still) steps = 0, owed = 0;
        read_input(0);
        for (int i = 0; i < steps; i++) tick();
        paint(steps / 60.);
        u32 to = flip ? (page ? 0 : W) : page, *d = panel + to * stride;
        if (stride == H) memcpy(d, buf, sizeof buf);
        else for (int x = 0; x < W; x++) memcpy(d + (u32)x * stride, buf + x * H, H * 4);
        double drawn = now();
        work += (drawn - t0 - work) * .1;
        if (half && !still) sleep_until(last + tick_ms * 1.4);
        if (flip) {
            var.yoffset = to;
            if (ioctl(fb, FBIOPAN_DISPLAY, &var)) flip = 0;
            else page = to;
        }
        double t = now(), gone = t - last;
        if (gone < tick_ms * .6 && !still) /* the pan didn't wait */
            sleep_until(last + tick_ms * (half ? 2 : 1)), t = now(), gone = t - last;
        last = t;
        if (still) {
            while (!read_input(1000) && !stopping) {}
            last = now();
            steps = 1;
            continue;
        }
        mean += (gone - mean) * .05;
        perf(1000 / mean, work);
        /* refreshes passed; "owed" catches a panel that isn't quite 60 Hz */
        owed += gone / tick_ms;
        steps = clampi(roundi(gone / tick_ms), 1, 6);
        if (fabs(owed - steps) > 1.5) steps = clampi(roundi(owed), 1, 6);
        owed = clampd(owed - steps, -3, 3);
        slow = drawn - t0 > tick_ms * .92 ? slow + 1 : slow > 0 ? slow - 1 : 0;
        fast = work < tick_ms * .72 ? fast + 1 : 0;
        if (!half && slow > 12) half = 1, fast = 0;
        else if (half && fast > 240) half = slow = 0;
    }
    save_now();
    audio_stop();
    if (page != front) var.yoffset = front, ioctl(fb, FBIOPAN_DISPLAY, &var);
    close(input), unlink(INPUT), unlink(VOLUME);
    munmap(panel, fix.smem_len), close(fb);
    return 0;
}
