#pragma once
#include "ne_model.h"
#include "cJSON.h"

enum { NE_TOKEN=2048, NE_KEY=153, NE_URL=1536, NE_LINK=NE_KEY+128 };
typedef struct {
    char user[NE_TOKEN],csrf[100],visitor[160],device[33];
} ne_session_t;
void ne_cookie(ne_session_t *s,const char *line);
bool ne_login_confirmed(ne_session_t *s,const cJSON *doc);
bool ne_qr_link(char out[NE_LINK],const char *key,const char *device,int64_t ms);
bool ne_key(const cJSON *doc,char out[NE_KEY]);
int ne_code(const cJSON *doc);
size_t ne_tracks(const cJSON *doc,ne_track_t *songs);
enum { NE_ART=256 };
size_t ne_pod_items(const cJSON *doc,bool episodes,ne_track_t *out,bool *more,char art[NE_ART*NE_TILES]);
uint64_t ne_account(const cJSON *doc);
size_t ne_lists(const cJSON *doc,uint64_t uid,bool liked,ne_track_t *out);
bool ne_search_path(char path[160],const char *query);
enum { NE_LINES=180 };
typedef struct { unsigned count; struct { uint32_t ms; char text[NE_NAME]; } row[NE_LINES]; } ne_lyrics_t;
void ne_lyrics(const cJSON *doc,ne_lyrics_t *out);
bool ne_media(const cJSON *doc,uint64_t expected,char out[NE_URL]);
bool ne_cdn(const char *url);
size_t ne_mp3_frame(const uint8_t *data,size_t length);
typedef struct { unsigned phase; int64_t sum; } ne_resample_t;
size_t ne_mono(ne_resample_t *s,const int16_t *samples,size_t frames,
               unsigned channels,unsigned hz,int16_t *out);
