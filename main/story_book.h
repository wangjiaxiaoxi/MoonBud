#pragma once
#include "view.h"

void mb_book_load(mb_bookmark_t *out,bool ready);
bool mb_book_settings(mb_view_t *view,mb_action_t a,bool ready);
int mb_book_game(mb_view_t *view,mb_action_t a,bool ready);
