#pragma once
#include "view.h"

typedef enum { STUDY_NO_EFFECT, STUDY_SILENCE, STUDY_HINT_AUDIO } mb_study_effect_t;

void mb_study_load(mb_study_t *state,bool ready);
void mb_study_flush(mb_study_t *state,bool ready);
bool mb_study_action(mb_view_t *v,mb_action_t a,bool ready,mb_study_effect_t *effect);
mb_action_t mb_study_hit(const mb_view_t *v,int x,int y);
void mb_study_show(mb_view_t *v,unsigned id);
bool mb_study_valid(const mb_study_t *state);
