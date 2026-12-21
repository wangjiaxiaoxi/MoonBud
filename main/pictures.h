#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { MB_PIC=160 };
/* Compose the selected vector drawing within a 160 x 160 RGB565 tile. */
bool mb_picture(uint16_t *dst,unsigned stride,unsigned card);
