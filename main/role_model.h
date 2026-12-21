#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "vl_emotion.h"
enum { MB_ROLE_ANIMALS=6, MB_ROLE_FACE=6, MB_ROLE_COUNT=7, MB_ROLE_FPS_MS=100,
       MB_MASK_CONTROLS_US=6000000, MB_MASK_READY_US=120000,
       MB_MASK_YAWN_MS=80000, MB_MASK_DROWSY_MS=82000, MB_MASK_SLEEP_MS=120000 };
typedef enum { ROLE_IDLE,ROLE_HEAR,ROLE_THINK,ROLE_SPEAK,ROLE_HELLO,ROLE_PLAY,ROLE_CHEER } mb_role_motion_t;
typedef enum { MASK_CALM,MASK_BLINK,MASK_HEAR,MASK_THINK,MASK_TALK,MASK_CURIOUS,
    MASK_SMILE,MASK_SURPRISE,MASK_QUIET,MASK_YAWN,
    MASK_WINK_LEFT,MASK_WINK_RIGHT,MASK_HEART,MASK_DROWSY,MASK_SLEEP,MASK_COUNT } mb_mask_pose_t;
typedef struct {
    uint8_t selected,motion,mask_pose,bond,input_level;
    int64_t next_feed;
    bool bond_error,full,feeding,asking,greeting;
    bool wake_enabled,wake_active,wake_error;
    vl_emotion_t emotion;
    uint16_t ms;
    bool reduced,save_error,enabled,lesson,mouthing,controls,preparing;
} mb_role_t;
