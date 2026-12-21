#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "vl_network.h"
#include "vl_emotion.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    VL_READY, VL_LISTENING, VL_THINKING, VL_SPEAKING, VL_OFFLINE, VL_ERROR, VL_CONNECTING
} vl_status_t;

typedef enum { VL_SCOPE_QUIET, VL_SCOPE_AI, VL_SCOPE_GAME, VL_SCOPE_STUDY, VL_SCOPE_SYSTEM } vl_scope_t;

typedef struct {
    /* 16 kHz, mono signed PCM16. Return number of samples or <= 0 on error.
       Bound each I/O call to a short timeout so cancel can release the codec. */
    int (*mic_read)(int16_t *samples, size_t count);
    int (*speaker_write)(const int16_t *samples, size_t count);
    /* Called from the worker task. Strings are static. Marshal UI access to LVGL.
       A missing audio device may be represented by a NULL callback. */
    void (*show_card)(const char *glyph, const char *pinyin);
    void (*status)(vl_status_t status);
    /* Optional, temporary local-only pairing display. Copy before returning;
       never log, persist, or include codes in feedback. Empty clears. */
    void (*binding_code)(const char *digits);
    bool (*ensure_card)(void);
    void (*emotion)(vl_emotion_t emotion);
    void (*issue)(vl_chat_issue_t problem);
    /* Automatic first utterance or follow-up after playback. Return PCM count, zero to end or
       negative on failure. Check active between reads and close mic on exit. */
    int (*followup)(int16_t *pcm,size_t capacity,bool (*active)(void *),void *context,bool first);
    /* Optional on-screen-only transcript. Input is transient, never pass it to
       logging or persistence. May be absent for any particular reply. */
    void (*caption)(bool user,const char *text);
    int (*hosted_write)(const int16_t *samples,size_t count);
    void (*hosted_drain)(void); /* Optional bounded, cancellable UI/audio tail. */
    void (*hosted_status)(vl_status_t status); /* Late events may not replace a new local view. */
} vl_io_t;

/* Initialize once after the board. No microphone reads or speech on startup. */
esp_err_t vl_init(const vl_io_t *io);
/* All events are nonblocking. Send BOTH button edges; recording is bounded. */
void vl_ptt(bool pressed);
void vl_dialog(void);
void vl_next(void);
void vl_repeat(void);
void vl_select(size_t index);
void vl_cancel(void);
/* Index into include/game_audio.h. Plays fixed local clips, never a PTT edge.
 * Invalid IDs are ignored. vl_cancel() stops current and pending playback. */
void vl_game_clip(unsigned id);
/* Start silent. A scope change invalidates stale commands and held PTT.
 * Only AI scope can prepare Wi-Fi, pair or capture; local apps do none. */
void vl_set_scope(vl_scope_t scope);
/* A touch-requested local example in study scope only. */
void vl_study_clip(unsigned card);
bool vl_busy(void);
/* Read-only guards for display/audio callbacks and late session data. */
bool vl_ai_current(void);
bool vl_ptt_active(void);
/* Capture progress for the streaming dialog path (samples ready to encode). */
void vl_capture_progress(size_t samples);
size_t vl_card_count(void);
bool vl_get_card(size_t index, const char **glyph, const char **pinyin);

#ifdef __cplusplus
}
#endif
