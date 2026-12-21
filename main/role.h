#pragma once
#include "view.h"
typedef struct {
    int64_t since,local_since,next_gesture,controls_until,guard_ready;
    mb_role_motion_t local;
    uint8_t reaction,touch_pose,strokes;
    int64_t last_stroke;
    unsigned idle_seed;
    bool feeding,greeting;
    bool active,guard_armed,guard_drawn,guard_sent;
} mb_actor_t;
unsigned mb_role_duration(unsigned selected);
void mb_bond_load(mb_role_t *r,bool ready);
bool mb_bond_save(mb_role_t *r,bool ready);
bool mb_pet_wake_allowed(const mb_view_t *v,bool busy);
void mb_pet_greet(mb_actor_t *a,mb_view_t *v,int64_t now);
bool mb_pet_feed(mb_actor_t *a,mb_view_t *v,int64_t now);
void mb_role_load(mb_role_t *v,bool ready);
bool mb_role_save(mb_role_t *v,bool ready);
void mb_role_enter(mb_actor_t *a,mb_view_t *v,int64_t now);
void mb_role_request(mb_actor_t *a,mb_view_t *v,mb_action_t action,int64_t now);
void mb_role_tick(mb_actor_t *a,mb_view_t *v,int64_t now,unsigned mouth_level,bool teaching,bool hidden);
bool mb_role_visible(const mb_view_t *v);
bool mb_role_can_play(const mb_view_t *v);
void mb_role_pick_action(mb_view_t *v,mb_action_t action,bool ready);
mb_action_t mb_role_pick_hit(int x,int y);
bool mb_mask_visible(const mb_view_t *v);
void mb_mask_reveal(mb_actor_t *a,mb_view_t *v,int64_t now,bool play);
void mb_mask_touch(mb_actor_t *a,mb_view_t *v,int x,int y,int64_t now);
void mb_mask_play(mb_actor_t *a,mb_view_t *v,int64_t now);
void mb_mask_keep(mb_actor_t *a,mb_view_t *v,int64_t now);
void mb_mask_cancel(mb_actor_t *a,mb_view_t *v);
bool mb_mask_arm(mb_actor_t *a,mb_view_t *v,int64_t now);
void mb_mask_presented(mb_actor_t *a,const mb_view_t *v,int64_t now);
bool mb_mask_take(mb_actor_t *a,mb_view_t *v,int64_t now,bool still_held,bool dark);
