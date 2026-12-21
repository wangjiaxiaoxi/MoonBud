#pragma once
#include "view.h"

void ne_open(mb_view_t *ui);
void ne_resume(mb_view_t *ui);
void ne_close(mb_view_t *ui,bool logout);
#ifdef ESP_PLATFORM
void ne_picture_tick(const mb_view_t *ui);
#endif
void ne_tick(mb_view_t *ui);
void ne_control(mb_view_t *ui,mb_action_t action);
void media_control(mb_view_t *ui,mb_action_t action);
void media_close(mb_view_t *ui);
void mb_history_init(mb_view_t *ui);
void mb_history_sync(mb_view_t *ui,int64_t now,bool flush);
bool mb_mini_action(mb_view_t *ui,mb_action_t action);
void mb_media_transition(mb_view_t *ui,mb_page_t prior);
