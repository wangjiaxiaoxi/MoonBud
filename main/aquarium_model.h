#pragma once
#include <stdint.h>
#include <stdbool.h>
enum {
    MB_AQ_STEP_MS=100, MB_AQ_FOOD_TICKS=21, MB_AQ_COOLDOWN_TICKS=10,
    MB_AQ_RIPPLE_TICKS=6, MB_AQ_DOUBLE_US=300000
};
typedef struct {
    uint32_t row[20];
    uint8_t color;
    bool marked;
} mb_sketch_t;
typedef struct {
    mb_sketch_t draft;
    bool drawing,pen;
    int8_t px,py;
    uint8_t dart;
    uint32_t frame;
    uint16_t ripple_x,ripple_y;
    uint8_t ripple,food,cooldown;
    bool calm,paused;
} mb_aq_t;
