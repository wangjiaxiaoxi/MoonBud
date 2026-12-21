#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "assets/voicebank.h"

enum {
    VL_HZ = 16000, VL_MIN_SAMPLES = VL_HZ / 5, VL_MAX_SAMPLES = VL_HZ * 6,
    VL_DIALOG_SAMPLES = VL_HZ * 20,
    VL_FRAME = 256, VL_REQUEST_SIZE = 10, VL_REPLY_SIZE = 6
};
typedef enum {
    VL_TEACH, VL_IDENTIFIED, VL_AGAIN, VL_REST, VL_ASK, VL_HELLO, VL_ENCOURAGE,
    VL_REPLAY, VL_SHOW_ANSWER, VL_ACTIONS
} vl_action_t;
typedef struct { uint8_t action, card; } vl_reply_t;
typedef struct { uint8_t card; bool quiz; } vl_lesson_t;
typedef struct { uint8_t ids[2]; unsigned count; } vl_sequence_t;
typedef struct { int predictor, index; } vl_ima_t;

static inline int16_t vl_decode_sample(vl_ima_t *s, unsigned code)
{
    const int step = vl_ima_steps[s->index];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    s->predictor += (code & 8) ? -delta : delta;
    if (s->predictor > 32767) s->predictor = 32767;
    if (s->predictor < -32768) s->predictor = -32768;
    s->index += vl_ima_offsets[code & 7];
    if (s->index < 0) s->index = 0;
    if (s->index > 88) s->index = 88;
    return (int16_t)s->predictor;
}

static inline bool vl_make_request(uint8_t *req, size_t samples, vl_lesson_t lesson)
{
    if (samples < VL_MIN_SAMPLES || samples > VL_MAX_SAMPLES || lesson.card >= VL_CARD_COUNT)
        return false;
    uint32_t bytes = (uint32_t)(samples * sizeof(int16_t));
    memcpy(req, "MBQ1", 4);
    for (unsigned i = 0; i < 4; ++i) req[4+i] = (uint8_t)(bytes >> ((3-i)*8));
    req[8] = lesson.card;
    req[9] = lesson.quiz ? 1 : 0;
    return true;
}

/* The only network input accepted is an action and a catalog index.
   Neither free-form text nor arbitrary audio can reach the child. */
static inline bool vl_parse_reply(const uint8_t *p, size_t n, vl_reply_t *out)
{
    if (n != VL_REPLY_SIZE || memcmp(p, "MBR1", 4) ||
        p[4] >= VL_ACTIONS || p[5] >= VL_CARD_COUNT) return false;
    *out = (vl_reply_t){.action=p[4], .card=p[5]};
    return true;
}

static inline vl_sequence_t vl_lesson_turn(vl_lesson_t *s, vl_reply_t r)
{
    vl_sequence_t clips = {.ids={CLIP_REPEAT,0}, .count=1};
    if (r.card >= VL_CARD_COUNT) return clips;
    bool was_quiz = s->quiz;
    s->quiz = false;
    switch (r.action) {
    case VL_TEACH:
        s->card = r.card;
        clips.ids[0] = s->card;
        break;
    case VL_IDENTIFIED:
        if (!was_quiz || r.card != s->card) break;
        clips.ids[0] = CLIP_PRAISE;
        clips.ids[1] = s->card;
        clips.count = 2;
        break;
    case VL_REST: clips.ids[0] = CLIP_PAUSE; break;
    case VL_ASK:
        s->card = r.card;
        s->quiz = true;
        clips.ids[0] = CLIP_QUIZ;
        break;
    case VL_HELLO: clips.ids[0] = CLIP_GREET; break;
    case VL_ENCOURAGE: clips.ids[0] = CLIP_CHEER; break;
    case VL_REPLAY: clips.ids[0] = s->card; break;
    case VL_SHOW_ANSWER:
        clips.ids[0] = CLIP_EXPLORE;
        clips.ids[1] = s->card;
        clips.count = 2;
        break;
    default:
        s->quiz = was_quiz;
        break;
    }
    return clips;
}
