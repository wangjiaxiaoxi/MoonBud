#pragma once
#include <stdbool.h>
/* Narrow network lease. None of these functions starts voice or pairing. */
bool mb_tv_lan_begin(const char *ssid,const char *password);
bool mb_tv_lan_ready(void);
/* Link loss only; never initiates association. */
bool mb_tv_lan_up(void);
void mb_tv_lan_end(void);
