/* Loaded into the real Q2 program under qemu: a pretend panel that refreshes at 60 Hz, and paced sound.
 * SHIM_FB is the file behind the panel. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static int fb = -1, flips;
static double start;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static void until(double t) { double d = t - now(); if (d > 0) usleep((unsigned)(d * 1e6)); }
int open(const char *p, int fl, ...) {
    static int (*real)(const char *, int, ...);
    va_list a;
    va_start(a, fl);
    int mode = va_arg(a, int);
    va_end(a);
    if (!real) real = dlsym(RTLD_NEXT, "open");
    if (strcmp(p, "/dev/fb0")) return real(p, fl, mode);
    start = now();
    return fb = real(getenv("SHIM_FB"), O_RDWR | O_CLOEXEC);
}
int ioctl(int fd, unsigned long req, ...) {
    static int (*real)(int, unsigned long, ...);
    static struct fb_var_screeninfo v = {.xres = 320, .yres = 375, .xres_virtual = 320, .yres_virtual = 750, .bits_per_pixel = 32, .red = {16, 8, 0}, .green = {8, 8, 0}};
    va_list a;
    va_start(a, req);
    void *p = va_arg(a, void *);
    va_end(a);
    if (!real) real = dlsym(RTLD_NEXT, "ioctl");
    if (fd != fb || fb < 0) return real(fd, req, p);
    if (req == FBIOGET_VSCREENINFO) memcpy(p, &v, sizeof v);
    else if (req == FBIOGET_FSCREENINFO) { struct fb_fix_screeninfo f = {.smem_len = 320 * 750 * 4, .line_length = 1280}; memcpy(p, &f, sizeof f); }
    else if (req == FBIOPAN_DISPLAY) {
        v.yoffset = ((struct fb_var_screeninfo *)p)->yoffset;
        until(start + (double)((long)((now() - start) * 60) + 1) / 60);
        if (++flips % 300 == 0) fprintf(stderr, "shim: %d flips in %.1f s\n", flips, now() - start);
        char at[8], page[512];
        snprintf(page, sizeof page, "%s.page", getenv("SHIM_FB"));
        int n = snprintf(at, sizeof at, "%d\n", v.yoffset ? 375 : 0), w = open(page, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (w >= 0) { if (write(w, at, (size_t)n) < 0) {} close(w); }
    } else return -1;
    return 0;
}
long snd_pcm_writei(void *pcm, const void *b, unsigned long n) {
    static long (*real)(void *, const void *, unsigned long);
    static double due;
    if (!real) real = dlsym(RTLD_NEXT, "snd_pcm_writei");
    if (due < now() - .1) due = now();
    until((due += (double)n / 48000) - .04);
    return real(pcm, b, n);
}
