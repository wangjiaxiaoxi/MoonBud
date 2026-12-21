#pragma once
#include "vl_codec_lifecycle.h"
#include <stdint.h>
#include "esp_opus_enc.h"
#include "esp_opus_dec.h"

/* Only the general voice worker owns the lane; no pairing/probe is allowed
 * to open it. Codec callbacks may not call NVS/flash, sockets, or board I/O. */
esp_audio_err_t vl_enc_open(esp_opus_enc_config_t *cfg, void **handle);
esp_audio_err_t vl_enc_sizes(void *h,int *input,int *output);
esp_audio_err_t vl_encode(void *h,esp_audio_enc_in_frame_t *i,esp_audio_enc_out_frame_t *o);
void vl_enc_close(void *h);
esp_audio_err_t vl_dec_open(esp_opus_dec_cfg_t *cfg,void **handle);
esp_audio_err_t vl_decode(void *h,esp_audio_dec_in_raw_t *i,esp_audio_dec_out_frame_t *o,esp_audio_dec_info_t *info);
void vl_dec_close(void *h);
