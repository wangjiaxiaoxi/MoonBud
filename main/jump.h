#pragma once
/* One fixed launch pad, ballistics in elapsed time. No frame rate assumption. */
enum { JUMP_MENU,JUMP_IDLE,JUMP_HOLD,JUMP_AIR,JUMP_OVER };
typedef struct {
    int64_t since;
    uint32_t seed;
    uint16_t score,best,target,power,range,flight;
    uint8_t phase;
} mb_jump_t;
static inline void jump_target(mb_jump_t *j)
{
    j->seed=1664525u*j->seed+1013904223u;
    j->target=214+(j->seed>>16)%176;
    j->flight=j->power=j->range=0;
    j->phase=JUMP_IDLE;
}
static inline void mb_jump_tick(mb_jump_t *j,int64_t now)
{
    if(now<j->since)return;
    int64_t ms=(now-j->since)/1000;
    if(j->phase==JUMP_HOLD)j->power=ms>1100?1100:(uint16_t)ms;
    if(j->phase!=JUMP_AIR)return;
    j->flight=ms>=560?560:(uint16_t)ms;
    if(ms<560)return;
    int error=90+j->range-j->target;
    if(error<0)error=-error;
    int radius=j->score>=20?26:46-j->score;
    if(error>radius){j->phase=JUMP_OVER;return;}
    unsigned next=j->score+(error<=10?2:1);
    j->score=next>9999?9999:next;
    if(j->score>j->best)j->best=j->score;
    jump_target(j);
}
static inline void mb_jump_action(mb_jump_t *j,mb_action_t a,int64_t now)
{
    if(a==ACT_BACK){j->phase=JUMP_MENU;return;}
    if(a==ACT_JUMP_START && (j->phase==JUMP_MENU || j->phase==JUMP_OVER)){
        j->score=0;j->seed=(uint32_t)now;jump_target(j);
    }else if(a==ACT_JUMP_HOLD && j->phase==JUMP_IDLE){
        j->phase=JUMP_HOLD;j->since=now;
    }else if(a==ACT_JUMP_RELEASE && j->phase==JUMP_HOLD){
        mb_jump_tick(j,now);j->range=44+j->power*285/1100;
        j->since=now;j->phase=JUMP_AIR;
    }
}
