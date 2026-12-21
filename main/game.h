#pragma once
#include "view.h"
#include "game_audio.h"
enum { GAME_NOOP=-2, GAME_STOP=-1, MB_RIDDLE_COUNT=3 };
bool mb_game_valid(const mb_game_t *g);
int mb_game_glyph(const mb_game_t *g);
int mb_game_clue(const mb_game_t *g);
int mb_game_action(mb_view_t *v,mb_action_t a);
mb_action_t mb_game_hit(const mb_view_t *v,int x,int y);
