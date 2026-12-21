#pragma once
#include <stddef.h>
#include "vl_net_model.h"
typedef struct {char ssid[33],password[64];} vl_profile_t;
void vl_secret_clear(void *p,size_t n);
bool vl_profile_parse(vl_profile_t *out,const char *buffer,size_t length);
vl_sta_start_t vl_profile_load(vl_profile_t *out);
