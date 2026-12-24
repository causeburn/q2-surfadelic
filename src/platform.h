#ifndef PLATFORM_H
#define PLATFORM_H
void audio_start(const char *device, const char *volume, const char *music_path);
void audio_stop(void);
void audio_soft_volume(const char *v);
#endif
