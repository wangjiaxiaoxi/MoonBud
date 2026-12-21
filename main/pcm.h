#pragma once
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
enum { MB_HZ = 16000, MB_AUDIO_FRAMES = 256 };
typedef struct {
    FILE *file;
    unsigned hz;
    uint32_t remaining, phase, cursor, buffered;
    uint8_t channels;
    int16_t prev, next;
    bool finished, failed;
    uint8_t data[2048];
} mb_pcm_t;
/* Caller owns the stream, and must close it on every result. */
bool mb_pcm_open(mb_pcm_t *p, FILE *file);
size_t mb_pcm_pull(mb_pcm_t *p, int16_t *mono, size_t frames);
size_t mb_tune_pull(uint32_t *cursor, int16_t *mono, size_t frames);
