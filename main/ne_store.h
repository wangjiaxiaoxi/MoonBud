#pragma once
#include "ne_protocol.h"
// Only the media worker may access the store.
bool ne_store_read(ne_session_t *auth);
bool ne_store_save(const ne_session_t *auth);
bool ne_store_remove(void);
