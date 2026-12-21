#pragma once
#include "view.h"
// Returns false if storage is unavailable or malformed; defaults still work.
bool mb_pref_load(mb_settings_t *out,bool ready);
bool mb_pref_store(const mb_settings_t *in,bool ready);
/* A separate one-byte toggle keeps the existing records rollback-compatible. */
bool mb_theme_load(bool *warm,bool ready);
bool mb_theme_store(bool warm,bool ready);
bool mb_caption_pref_load(bool *on,bool ready);
bool mb_caption_pref_store(bool on,bool ready);
enum { MB_PREF_SAVE=1, MB_PREF_VOLUME=2, MB_PREF_BRIGHTNESS=4 };
unsigned mb_pref_action(mb_settings_t *in,mb_action_t a);
