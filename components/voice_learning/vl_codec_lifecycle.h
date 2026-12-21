#pragma once
#include <stdbool.h>
/* No codec headers needed by the general worker or its input-only fixture. */
bool vl_codec_begin(void);
bool vl_codec_margin(void);
void vl_codec_end(void);
