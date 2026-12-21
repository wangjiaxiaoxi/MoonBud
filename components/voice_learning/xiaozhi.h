#pragma once
#include "voice_learning.h"
#include "xz_protocol.h"

typedef struct {
    xz_config_t cfg;
    char address[18], client_id[37];
    const vl_io_t *io;
    vl_chat_issue_t issue;
    bool (*active)(void);
} xz_device_t;

bool xz_setup(const vl_io_t *io, bool (*active)(void));
void xz_disable(void);
bool xz_configured(void);
bool xz_bound(void);
bool xz_pair(void);
bool xz_resume_verified(void);
bool xz_turn(int16_t *pcm, size_t samples, size_t capacity);
bool xz_turn_live(int16_t *pcm, size_t capacity);
bool xz_stream(xz_device_t *dev, int16_t *pcm, size_t samples, size_t capacity);
bool xz_stream_live(xz_device_t *dev, int16_t *pcm, size_t capacity);
void xz_live_progress(size_t samples);
void vl_wifi_start(const char *ssid, const char *password);
bool vl_wifi_begin(const char *ssid,const char *password);
bool vl_wifi_end(void);
bool vl_wifi_ready(void);
