#pragma once
#include "view.h"

// Detached from mb_view_t so timestamps never trigger a display invalidation.
typedef struct {
    mb_status_t previous;
    bool manual,turn;
    int64_t started,idle_until;
} mb_expression_t;
void mb_expression_action(mb_expression_t *e,const mb_view_t *v,mb_action_t action);
void mb_expression_step(mb_expression_t *e,mb_view_t *v,int64_t now,
                        int64_t last_audio,bool card_event,bool dimmed);
