#pragma once
#include "vl_core.h"

void vl_bridge_start(void);
bool vl_bridge_ready(void);
bool vl_bridge_exchange(const int16_t *pcm, size_t samples, vl_lesson_t lesson,
                        vl_reply_t *reply, bool (*still_active)(void));
