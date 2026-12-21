#pragma once
#include "view.h"
#include "speech_meter.h"
#include <stdatomic.h>
int mb_tv_write(const int16_t *mono,size_t count,const atomic_bool *stop);
void mb_tv_audio_fence(void);
typedef enum { MB_WAKE_IDLE, MB_WAKE_HIT, MB_WAKE_FAILED } mb_wake_result_t;
bool mb_wake_start(void);
void mb_wake_stop(void);
mb_wake_result_t mb_wake_result(void);
bool mb_sound_start(unsigned volume);
void mb_volume(unsigned value);
int mb_say(const int16_t *mono,size_t count);
int mb_listen(int16_t *mono,size_t count);
int mb_listen_guarded(int16_t *mono,size_t count,bool (*allow)(void *),void *context);
int mb_say_guarded(const int16_t *mono,size_t count,bool (*allow)(void *),void *context,
                   mb_speech_slice_t *slice);
void mb_mic_close(void);
bool mb_mount(void);
void mb_song(int change);
void mb_toggle(void);
void mb_pause(void);
void mb_read_player(mb_view_t *ui);
