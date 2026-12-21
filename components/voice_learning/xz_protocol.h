#pragma once
#include "vl_core.h"
#include "include/vl_emotion.h"
#include "cJSON.h"

#define XZ_DEFAULT_OTA "https://api.tenclass.net/xiaozhi/ota/"
#define XZ_BOARD "esp32-s3-touch-amoled-2.16"
#define XZ_MAX_JSON 8192
#define XZ_SAMPLES 960
#define XZ_MAX_OPUS 1500
#define XZ_MAX_BINDING 12

typedef struct {
    char ssid[33], password[64], ota[257], url[385], token[1025];
    int version;
} xz_config_t;
typedef enum { XZ_INVALID, XZ_BOUND, XZ_PENDING } xz_step_t;

cJSON *xz_json(const char *text, size_t length);
const char *xz_str(const cJSON *obj, const char *field);
bool xz_official_wss(const char *url);
bool xz_load(xz_config_t *cfg, const char *text, size_t length);
xz_step_t xz_ota(xz_config_t *cfg, const char *text, size_t length, char code[XZ_MAX_BINDING+1], bool *poll);
char *xz_handle_tool(const cJSON *envelope,const char *session, int *card);
char *xz_mcp(const cJSON *payload, const char *session, int *card);
bool xz_emotion(const cJSON *doc, const char *session, vl_emotion_t *out);
bool xz_valid_session(const char *session);
size_t xz_header(int version, uint8_t out[16], size_t payload_bytes);
bool xz_unframe(int version, uint8_t **data, size_t *length);
