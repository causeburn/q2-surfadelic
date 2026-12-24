/* The sound output, on its own thread. Q2 Pod hands an audio=1 game the output as its first argument.
 * How the device is opened, muted and retried follows q2-groovebox and q2-flappybird (GPL-3.0). */
#include "game.h"
#include "platform.h"
#include "synth.h"
#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

enum { PERIOD = 480, PERIODS = 4 };
#define DAC_PCM 0xc0044d1bu
#define DAC_MUTE 0xc0044d1fu
static snd_pcm_t *pcm;
static pthread_t worker;
static int started, running, jack;
static char device[32], music_path[512];
static int fired, restart, state_mode = SND_OFF, state_music; /* shared with the thread, by atomics */
static float state_sea, soft = 1;
#define GET(v) __atomic_load_n(&(v), __ATOMIC_ACQUIRE)
#define SET(v, x) __atomic_store_n(&(v), x, __ATOMIC_RELEASE)

static void dac_set(unsigned long request, int v) {
    int fd = open("/dev/shanling_dac", O_RDWR | O_CLOEXEC);
    if (fd >= 0) ioctl(fd, request, &v), close(fd);
}
static void usb_pcm(char *name, size_t n) {
    char data[1024];
    int fd = open("/proc/asound/cards", O_RDONLY | O_CLOEXEC), got = fd >= 0 ? (int)read(fd, data, sizeof data - 1) : -1;
    if (fd >= 0) close(fd);
    data[got > 0 ? got : 0] = 0;
    char *p = strstr(data, ": USB-Audio - ");
    while (p && p > data && p[-1] != '\n') p--;
    snprintf(name, n, "plughw:%d,0", p ? atoi(p) : 1);
}
static const volatile int *flag(const char *file) {
    int fd = open(file, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    void *p = mmap(0, sizeof(int), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    return p == MAP_FAILED ? 0 : p;
}
/* Bluetooth and USB volume is ours to apply: "NN", or "hNN" when the device does it. Q2 Pod's own curve. */
void audio_soft_volume(const char *v) {
    float g = 1;
    if (*v >= '0' && *v <= '9') {
        int n = clampi(atoi(v), 0, 100);
        g = (float)(n < 50 ? 2 * n : 18 * n - 800) / 1000;
    }
    __atomic_store(&soft, &g, __ATOMIC_RELEASE);
}
static int open_pcm(void) {
    int err = -1;
    /* the player lets go of the output a moment after it stops */
    for (int i = 0; i < (jack ? 20 : 50) && GET(running); i++, usleep(100000))
        if (!(err = snd_pcm_open(&pcm, device, SND_PCM_STREAM_PLAYBACK, 0))) break;
    if (err) { pcm = 0; return 0; }
    for (int i = 0; i < 50 && GET(running); i++, usleep(100000)) {
        err = snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, SYNTH_RATE, 1, PERIOD * PERIODS * 1000000ll / SYNTH_RATE);
        if (err != -EBUSY || jack) break;
    }
    if (err) { snd_pcm_close(pcm), pcm = 0; return 0; }
    if (jack) dac_set(DAC_PCM, 0), dac_set(DAC_MUTE, 0);
    return 1;
}
static void *work(void *unused) {
    static int16_t out[PERIOD * 2];
    const volatile int *mono = flag("/tmp/q2mono"), *swap = flag("/tmp/q2swap");
    (void)unused;
    if (!synth_init(music_path)) fprintf(stderr, "surfadelic: no music at %s\n", music_path);
    if (!open_pcm()) { fprintf(stderr, "surfadelic: no sound output (%s)\n", device); return 0; }
    while (GET(running)) {
        int hits = __atomic_exchange_n(&fired, 0, __ATOMIC_ACQ_REL);
        float sea, gain;
        __atomic_load(&state_sea, &sea, __ATOMIC_ACQUIRE), __atomic_load(&soft, &gain, __ATOMIC_ACQUIRE);
        if (__atomic_exchange_n(&restart, 0, __ATOMIC_ACQ_REL)) synth_restart_music();
        for (int i = 0; i < S_COUNT; i++) if (hits >> i & 1) synth_sfx(i);
        synth_mix(out, PERIOD, GET(state_mode), GET(state_music), sea, gain);
        int m = mono && *mono > 0, s = swap && *swap > 0;
        for (int i = 0; (m || s) && i < PERIOD; i++) {
            int l = out[2 * i], r = out[2 * i + 1];
            if (m) l = r = (l + r) / 2;
            out[2 * i] = (int16_t)(s ? r : l), out[2 * i + 1] = (int16_t)(s ? l : r);
        }
        snd_pcm_sframes_t n = snd_pcm_writei(pcm, out, PERIOD);
        if (n < 0 && snd_pcm_recover(pcm, (int)n, 1) < 0) { /* unplugged: try to have it back */
            snd_pcm_close(pcm), pcm = 0;
            if (!open_pcm()) break;
        }
    }
    if (pcm) snd_pcm_drop(pcm), snd_pcm_close(pcm), pcm = 0;
    return 0;
}
void audio_start(const char *dev, const char *vol, const char *music) {
    if (!dev || !*dev) dev = "plughw:0,0";
    if (!strcmp(dev, "usb")) usb_pcm(device, sizeof device);
    else snprintf(device, sizeof device, "%s", dev);
    snprintf(music_path, sizeof music_path, "%s", music);
    jack = !strcmp(device, "plughw:0,0");
    if (vol) audio_soft_volume(vol);
    setenv("LIBASOUND_THREAD_SAFE", "0", 1);
    running = 1;
    started = !pthread_create(&worker, 0, work, 0);
}
void audio_stop(void) {
    if (!started) return;
    SET(running, 0);
    pthread_join(worker, 0);
    if (jack) dac_set(DAC_MUTE, 1);
    started = 0;
}
void audio_sfx(int id) { __atomic_fetch_or(&fired, 1 << id, __ATOMIC_ACQ_REL); }
void audio_restart_music(void) { SET(restart, 1); }
void audio_state(int mode, int music, float sea) {
    SET(state_mode, mode), SET(state_music, music);
    __atomic_store(&state_sea, &sea, __ATOMIC_RELEASE);
}
