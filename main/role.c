#include "role.h"
#include "nvs.h"

#define KEY "role_v1"
enum { VERSION=1, RECORD=3 };

void mb_role_load(mb_role_t *v,bool ready)
{
    *v=(mb_role_t){.selected=MB_ROLE_FACE};
    if(!ready){v->save_error=true;return;}
    nvs_handle_t h;
    esp_err_t rc=nvs_open("moonbud",NVS_READONLY,&h);
    if(rc!=ESP_OK){v->save_error=rc!=ESP_ERR_NVS_NOT_FOUND;return;}
    uint8_t data[RECORD]={0};
    size_t size=sizeof(data);
    rc=nvs_get_blob(h,KEY,data,&size);
    nvs_close(h);
    if(rc==ESP_ERR_NVS_NOT_FOUND)return;
    if(rc!=ESP_OK || size!=RECORD || data[0]!=VERSION || data[1]>=MB_ROLE_COUNT || data[2]>1){
        v->save_error=true;return;
    }
    v->selected=data[1];v->reduced=data[2];
}

bool mb_role_save(mb_role_t *v,bool ready)
{
    bool ok=false;
    nvs_handle_t h;
    uint8_t data[RECORD]={VERSION,v->selected,v->reduced};
    if(ready && v->selected<MB_ROLE_COUNT && nvs_open("moonbud",NVS_READWRITE,&h)==ESP_OK){
        ok=nvs_set_blob(h,KEY,data,sizeof(data))==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
    }
    v->save_error=!ok;
    return ok;
}

void mb_bond_load(mb_role_t *r,bool ready)
{
    r->bond=0;
    r->bond_error=!ready;
    if(!ready)return;
    nvs_handle_t h;
    esp_err_t rc=nvs_open("moonbud",NVS_READONLY,&h);
    uint8_t value=0;
    size_t size=sizeof(value);
    if(rc==ESP_OK){
        rc=nvs_get_blob(h,"pet_v1",&value,&size);
        nvs_close(h);
    }
    if(rc==ESP_ERR_NVS_NOT_FOUND)return;
    r->bond_error=rc!=ESP_OK || size!=1 || value>100;
    if(!r->bond_error)r->bond=value;
}

bool mb_bond_save(mb_role_t *r,bool ready)
{
    nvs_handle_t h;
    bool saved=false;
    if(ready && r->bond<=100 && nvs_open("moonbud",NVS_READWRITE,&h)==ESP_OK){
        saved=nvs_set_blob(h,"pet_v1",&r->bond,1)==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
    }
    r->bond_error=!saved;
    return saved;
}

static void bond_add(mb_role_t *r,unsigned points)
{
    unsigned total=r->bond+points;
    r->bond=total>100?100:total;
}

bool mb_role_visible(const mb_view_t *v)
{
    return v->page==HOME && v->role.enabled && !v->binding[0] && !v->chat_popup;
}

bool mb_role_can_play(const mb_view_t *v)
{
    return mb_role_visible(v) && (v->status==ST_READY || v->status==ST_OFFLINE || v->status==ST_ERROR);
}

bool mb_mask_visible(const mb_view_t *v)
{
    return v->role.selected==MB_ROLE_FACE && mb_role_visible(v);
}

bool mb_pet_wake_allowed(const mb_view_t *v,bool busy)
{
#ifdef MB_COMMUNITY
    (void)v; (void)busy;
    return false;
#else
    return v->role.wake_enabled && !busy && !v->role.preparing &&
           !v->role.greeting && mb_role_can_play(v);
#endif
}

void mb_pet_greet(mb_actor_t *a,mb_view_t *v,int64_t now)
{
    if(!mb_pet_wake_allowed(v,false))return;
    mb_role_enter(a,v,now);
    mb_role_request(a,v,ACT_ROLE_HELLO,now);
    a->greeting=true;
}

bool mb_pet_feed(mb_actor_t *a,mb_view_t *v,int64_t now)
{
    if(v->page!=PET_MENU || now<v->role.next_feed)return false;
    v->page=HOME;
    mb_role_enter(a,v,now);
    mb_role_request(a,v,ACT_ROLE_CHEER,now);
    a->feeding=true;
    v->role.next_feed=now+30000000;
    bond_add(&v->role,5);
    return true;
}

void mb_mask_cancel(mb_actor_t *a,mb_view_t *v)
{
    a->guard_armed=a->guard_drawn=a->guard_sent=false;
    a->guard_ready=0;
    v->role.preparing=false;
}

void mb_mask_reveal(mb_actor_t *a,mb_view_t *v,int64_t now,bool play)
{
    if(!mb_mask_visible(v))return;
    v->role.controls=true;
    a->controls_until=now+MB_MASK_CONTROLS_US;
    if(play)mb_role_request(a,v,ACT_ROLE_HELLO,now);
}

void mb_mask_touch(mb_actor_t *a,mb_view_t *v,int x,int y,int64_t now)
{
    if(!mb_mask_visible(v) || !mb_role_can_play(v) || v->role.preparing)return;
    mb_mask_reveal(a,v,now,false);
    if(now<a->next_gesture)return;

    uint8_t pose=MASK_SURPRISE;
    bool invited=v->role.asking;
    if(y<150){
        if(now-a->last_stroke>3000000)a->strokes=0;
        a->last_stroke=now;
        a->strokes++;
        pose=a->strokes==3?MASK_HEART:MASK_SMILE;
        if(pose==MASK_HEART)a->strokes=0;
        if(invited || pose==MASK_HEART)bond_add(&v->role,3);
    }else{
        a->strokes=0;
        if(y<255 && x>=85 && x<215)pose=MASK_WINK_LEFT;
        if(y<255 && x>=265 && x<395)pose=MASK_WINK_RIGHT;
    }
    mb_role_request(a,v,ACT_ROLE_PLAY,now);
    a->touch_pose=pose;
    a->next_gesture=now+240000;
}

void mb_mask_play(mb_actor_t *a,mb_view_t *v,int64_t now)
{
    if(!mb_mask_visible(v))return;
    mb_mask_reveal(a,v,now,false);
    if(!mb_role_can_play(v) || now<a->next_gesture)return;
    a->reaction=(a->reaction+1)%5;
    mb_role_request(a,v,ACT_ROLE_PLAY,now);
    bond_add(&v->role,1);
}

void mb_mask_keep(mb_actor_t *a,mb_view_t *v,int64_t now)
{
    if(mb_mask_visible(v) && v->role.controls && a->controls_until<now+1000000)
        a->controls_until=now+1000000;
}

bool mb_mask_arm(mb_actor_t *a,mb_view_t *v,int64_t now)
{
    if(!mb_mask_visible(v) || !v->role.controls || !v->online || a->guard_armed || a->guard_sent)
        return false;
    mb_mask_reveal(a,v,now,false);
    a->local=ROLE_IDLE;
    a->guard_armed=true;a->guard_drawn=false;a->guard_ready=0;
    v->role.preparing=true;
    return true;
}

void mb_mask_presented(mb_actor_t *a,const mb_view_t *v,int64_t now)
{
    if(a->guard_armed && !a->guard_drawn && mb_mask_visible(v) && v->role.preparing){
        a->guard_drawn=true;
        a->guard_ready=now+MB_MASK_READY_US;
    }
}

bool mb_mask_take(mb_actor_t *a,mb_view_t *v,int64_t now,bool still_held,bool dark)
{
    if(!a->guard_armed)return false;
    if(!still_held || dark || !mb_mask_visible(v) || !v->online){
        mb_mask_cancel(a,v);return false;
    }
    if(!a->guard_drawn || now<a->guard_ready)return false;
    a->guard_armed=false;a->guard_sent=true;
    return true;
}

static void mask_idle(mb_role_t *r,unsigned elapsed)
{
    r->mask_pose=MASK_CALM;
    if(r->reduced || r->preparing)return;
    if(elapsed>=MB_MASK_SLEEP_MS){
        r->mask_pose=MASK_SLEEP;
        r->ms=(elapsed-MB_MASK_SLEEP_MS)%3200/200*200;
    }else if(elapsed>=MB_MASK_DROWSY_MS){
        r->mask_pose=MASK_DROWSY;
        r->ms=(elapsed-MB_MASK_DROWSY_MS)%3000/200*200;
    }else if(elapsed>=MB_MASK_YAWN_MS){
        r->mask_pose=MASK_YAWN;
        r->ms=elapsed-MB_MASK_YAWN_MS;
    }else{
        unsigned idle=elapsed%5100;
        if(idle>=4800){
            r->mask_pose=MASK_BLINK;
            r->ms=idle-4800;
        }
        else if(idle>=1500 && idle<3300)
            r->ms=idle-1500+((elapsed/5100)%2)*1800;
    }
}

// One short spontaneous gesture and one invitation within an idle period.
// Neither changes the idle clock, wakes the screen or creates an audio event.
static void pet_idle(mb_actor_t *a,mb_role_t *r,unsigned elapsed)
{
    if(r->reduced || r->preparing)return;
    unsigned seed=a->idle_seed;
    unsigned gesture=7800+(seed%40)*100;
    unsigned invitation=16500+((seed>>8)%35)*100;
    if(r->selected==MB_ROLE_FACE && elapsed>=gesture && elapsed<gesture+1200){
        static const uint8_t poses[]={MASK_WINK_LEFT,MASK_CURIOUS,MASK_WINK_RIGHT,MASK_SMILE};
        r->mask_pose=poses[(seed>>16)%4];
        r->ms=elapsed-gesture;
    }else if(elapsed>=invitation && elapsed<invitation+3100){
        r->asking=true;
        r->mask_pose=r->bond>=60?MASK_HEART:MASK_CURIOUS;
        r->ms=elapsed-invitation;
    }
}

static void mask_pose(mb_actor_t *a,mb_view_t *v,int64_t now,unsigned elapsed)
{
    mb_role_t *r=&v->role;
    static const uint8_t plays[]={MASK_CURIOUS,MASK_SMILE,MASK_SURPRISE,MASK_QUIET,MASK_YAWN};
    if(a->guard_sent && v->status!=ST_READY && v->status!=ST_OFFLINE)r->preparing=false;
    if(r->preparing || v->status==ST_LISTENING || v->chat_active){
        r->controls=true;a->controls_until=now+MB_MASK_CONTROLS_US;
    }else r->controls=now<a->controls_until;
    if(r->motion!=ROLE_SPEAK)r->ms=0;
    switch(r->motion){
    case ROLE_HEAR:
        r->mask_pose=MASK_HEAR;
        if(!r->reduced)r->ms=elapsed%1600;
        break;
    case ROLE_THINK:
        r->mask_pose=MASK_THINK;
        if(!r->reduced)r->ms=elapsed%1800;
        break;
    case ROLE_SPEAK:
        r->mask_pose=MASK_TALK;
        if(!r->mouthing)r->ms=0;
        break;
    case ROLE_HELLO:r->mask_pose=MASK_CURIOUS;break;
    case ROLE_PLAY:r->mask_pose=a->touch_pose?a->touch_pose:plays[a->reaction%5];break;
    case ROLE_CHEER:r->mask_pose=MASK_SMILE;break;
    default:
        mask_idle(r,elapsed);
        pet_idle(a,r,elapsed);
        break;
    }
    if(!r->reduced && r->motion>=ROLE_HELLO)r->ms=elapsed;
}

void mb_role_enter(mb_actor_t *a,mb_view_t *v,int64_t now)
{
    *a=(mb_actor_t){.since=now,.active=true,.idle_seed=(unsigned)now*2654435761u};
    v->role.enabled=true;v->role.lesson=false;
    v->role.asking=v->role.feeding=v->role.greeting=false;
    v->role.motion=ROLE_IDLE;v->role.ms=0;v->role.mouthing=false;
    v->role.controls=false;v->role.preparing=false;v->role.mask_pose=MASK_CALM;
    if(mb_mask_visible(v))mb_mask_reveal(a,v,now,false);
}
void mb_role_request(mb_actor_t *a,mb_view_t *v,mb_action_t action,int64_t now)
{
    if(!mb_role_can_play(v) || now<a->next_gesture)return;
    mb_role_motion_t m=action==ACT_ROLE_HELLO?ROLE_HELLO:action==ACT_ROLE_PLAY?ROLE_PLAY:
                     action==ACT_ROLE_CHEER?ROLE_CHEER:ROLE_IDLE;
    if(m==ROLE_IDLE)return;
    a->touch_pose=0;
    a->feeding=a->greeting=false;
    if(v->role.selected!=MB_ROLE_FACE && (m==ROLE_PLAY || (m==ROLE_HELLO && v->role.asking)))
        bond_add(&v->role,m==ROLE_PLAY?1:3);
    a->local=m;a->local_since=now;
    a->next_gesture=now+850000;
}
void mb_role_tick(mb_actor_t *a,mb_view_t *v,int64_t now,unsigned mouth_level,bool teaching,bool hidden)
{
    mb_role_t *r=&v->role;
    r->asking=r->feeding=r->greeting=false;
    r->full=now<r->next_feed;
    (void)teaching; /* Legacy tool events cannot switch to local Study. */
    if(!mb_role_visible(v) || hidden){
        a->local=ROLE_IDLE;a->active=false;
        r->motion=ROLE_IDLE;r->ms=0;r->mouthing=false;r->controls=false;r->mask_pose=MASK_CALM;
        if(hidden && mb_mask_visible(v) && !r->reduced)r->mask_pose=MASK_SLEEP;
        a->strokes=0;
        mb_mask_cancel(a,v);
        if(hidden)a->controls_until=0;
        return;
    }
    mb_role_motion_t target=ROLE_IDLE;
    unsigned duration=mb_role_duration(r->selected);
    if(v->status==ST_LISTENING)target=ROLE_HEAR;
    else if(v->status==ST_THINKING || v->status==ST_CONNECTING)target=ROLE_THINK;
    else if(v->status==ST_SPEAKING)target=ROLE_SPEAK;
    else if(a->local!=ROLE_IDLE && now-a->local_since<(int64_t)duration*1000)target=a->local;
    if(target==ROLE_HEAR)a->strokes=0;
    if(target<ROLE_HELLO)a->local=ROLE_IDLE;  /* Never queue a dance through a voice turn. */
    if(!a->active || target!=r->motion){
        a->since=now;
        a->active=true;
        if(target==ROLE_IDLE)a->idle_seed=(unsigned)now*2654435761u;
    }
    r->feeding=a->feeding && target==ROLE_CHEER;
    r->greeting=a->greeting && target==ROLE_HELLO;
    r->motion=target;
    int64_t delta=now-(target>=ROLE_HELLO?a->local_since:a->since);
    unsigned elapsed=(unsigned)((delta>0?delta:0)/1000/MB_ROLE_FPS_MS*MB_ROLE_FPS_MS);
    r->mouthing=!r->reduced && target==ROLE_SPEAK && v->pref.volume && mouth_level;
    if(target==ROLE_SPEAK)r->ms=r->mouthing?(mouth_level>3?3:mouth_level)*100:0;
    if(mb_mask_visible(v)){mask_pose(a,v,now,elapsed);return;}
    if(r->reduced){r->ms=target>=ROLE_HELLO?duration*2/5:0;return;}
    switch(target){
    case ROLE_IDLE:{
        pet_idle(a,r,elapsed);
        if(r->asking && duration){
            r->ms=r->ms%duration;
            break;
        }
        unsigned t=elapsed%9000;
        r->ms=t>=2600 && t<=5900?t:0;   /* no repaint during identical still intervals */
        break;
    }
    case ROLE_THINK:r->ms=elapsed%1800;break;
    case ROLE_SPEAK:break; /* The local accepted-audio envelope supplies the pose. */
    case ROLE_HEAR:r->ms=elapsed%1600;break;
    default:r->ms=elapsed<duration?elapsed:duration;break;
    }
}
void mb_role_pick_action(mb_view_t *v,mb_action_t action,bool ready)
{
    if(v->page!=ROLE_PICKER)return;
    mb_role_t *role=&v->role;
    if(action==ACT_ROLE_REDUCE){
        role->reduced=!role->reduced;
        mb_role_save(role,ready);
        return;
    }
    if(action>=ACT_ROLE_SLOT_0 && action<=ACT_ROLE_SLOT_6){
        unsigned selected=action-ACT_ROLE_SLOT_0;
        if(selected!=role->selected || role->save_error){
            role->selected=selected;
            if(!mb_role_save(role,ready))return;
        }
    }else if(action!=ACT_BACK)return;
    v->page=XZ_SETUP;
}

mb_action_t mb_role_pick_hit(int x,int y)
{
    if(x>=336 && x<457 && y>=15 && y<69)return ACT_BACK;
    if(x>=71 && x<409 && y>=416 && y<463)return ACT_ROLE_REDUCE;
    if(x>=31 && x<449 && y>=80 && y<140)return ACT_ROLE_SLOT_6;
    for(int i=0;i<MB_ROLE_ANIMALS;i++){
        int cx=96+144*(i%3),cy=210+134*(i/3);
        if(x>=cx-61 && x<cx+61 && y>=cy-59 && y<cy+59)return (mb_action_t)(ACT_ROLE_SLOT_0+i);
    }
    return ACT_NONE;
}
