#include "game.h"

// The game has no access to Wi-Fi, the microphone, NVS or the active lesson.
// Its only output besides the UI state is a local clip number or STOP.
typedef struct {
    const char *glyph,*clue;
    uint8_t ask,hint,answer;
} riddle_t;
static const riddle_t riddles[MB_RIDDLE_COUNT]={
    {"月","星",GAME_CLIP_MOON_ASK,GAME_CLIP_MOON_HINT,GAME_CLIP_MOON_SHOW},
    {"鱼","水",GAME_CLIP_FISH_ASK,GAME_CLIP_FISH_HINT,GAME_CLIP_FISH_SHOW},
    {"雨","伞",GAME_CLIP_RAIN_ASK,GAME_CLIP_RAIN_HINT,GAME_CLIP_RAIN_SHOW}
};
bool mb_game_valid(const mb_game_t *g)
{
    return g && g->scene<=ROOM_RESUME && g->round<MB_RIDDLE_COUNT &&
           ((g->scene>=ROOM_RIDDLE && g->scene<=ROOM_REVEAL) || !g->round);
}
int mb_game_glyph(const mb_game_t *g)
{
    if(!mb_game_valid(g))return -1;
    if(g->scene==ROOM_BOAT || g->scene==ROOM_TRAIL)return mb_index("月");
    return g->scene==ROOM_REVEAL?mb_index(riddles[g->round].glyph):-1;
}
int mb_game_clue(const mb_game_t *g)
{
    return mb_game_valid(g) && g->scene==ROOM_CLUE?mb_index(riddles[g->round].clue):-1;
}
static int narration(const mb_game_t *g)
{
    switch(g->scene){
        case ROOM_MENU:return GAME_CLIP_LOBBY;
        case ROOM_FORK:return GAME_CLIP_FORK;
        case ROOM_BOAT:return GAME_CLIP_BOAT;
        case ROOM_TRAIL:return GAME_CLIP_TRAIL;
        case ROOM_RIDDLE:return riddles[g->round].ask;
        case ROOM_CLUE:return riddles[g->round].hint;
        case ROOM_REVEAL:return riddles[g->round].answer;
        default:return GAME_STOP;
    }
}
int mb_game_action(mb_view_t *v,mb_action_t a)
{
    if(!v || v->binding[0])return GAME_NOOP;
    mb_game_t *g=&v->game;
    if(a==ACT_GAMES && v->page==HOME && v->status!=ST_LISTENING && v->status!=ST_THINKING){
        *g=(mb_game_t){0};v->page=PLAYROOM;return narration(g);
    }
    if(v->page!=PLAYROOM)return GAME_NOOP;
    if(a==ACT_BACK || a==ACT_GAME_EXIT || !mb_game_valid(g)){
        if(g->scene==ROOM_MENU || a==ACT_GAME_EXIT || !mb_game_valid(g))v->page=DESKTOP;
        *g=(mb_game_t){0};return GAME_STOP;
    }
    if(a==ACT_GAME_STOP)return GAME_STOP;
    if(g->scene==ROOM_RESUME){
        if(a!=ACT_BOOK_RESTART && a!=ACT_BOOK_CONTINUE)return GAME_NOOP;
        g->scene=ROOM_FORK;
        if(a==ACT_BOOK_CONTINUE && mb_book_has(&v->bookmark)){
            if(v->bookmark.point==BOOK_BOAT)g->scene=ROOM_BOAT;
            if(v->bookmark.point==BOOK_TRAIL)g->scene=ROOM_TRAIL;
        }
        return narration(g);
    }
    if(a==ACT_AGAIN)return narration(g);
    if(a==ACT_STORY && g->scene==ROOM_MENU && mb_book_has(&v->bookmark)){
        g->scene=ROOM_RESUME;
        return GAME_STOP; // Choose before any previous story is replayed.
    }
    if(a==ACT_STORY && g->scene<=ROOM_TRAIL)g->scene=ROOM_FORK;
    else if(a==ACT_RIDDLES && g->scene==ROOM_MENU)g->scene=ROOM_RIDDLE;
    else if(a==ACT_BOAT && g->scene==ROOM_FORK)g->scene=ROOM_BOAT;
    else if(a==ACT_TRAIL && g->scene==ROOM_FORK)g->scene=ROOM_TRAIL;
    else if(a==ACT_CLUE && g->scene==ROOM_RIDDLE)g->scene=ROOM_CLUE;
    else if(a==ACT_QUESTION && g->scene==ROOM_CLUE)g->scene=ROOM_RIDDLE;
    else if(a==ACT_REVEAL && (g->scene==ROOM_RIDDLE || g->scene==ROOM_CLUE))g->scene=ROOM_REVEAL;
    else if(a==ACT_QNEXT && g->scene==ROOM_REVEAL){
        if(g->round+1==MB_RIDDLE_COUNT){*g=(mb_game_t){0};return GAME_STOP;}
        g->round++;g->scene=ROOM_RIDDLE;
    }else return GAME_NOOP;
    return narration(g);
}
mb_action_t mb_game_hit(const mb_view_t *v,int x,int y)
{
    if(!v || v->page!=PLAYROOM || (unsigned)x>=MB_W || (unsigned)y>=MB_H)return ACT_NONE;
    const mb_game_t *g=&v->game;
    if(y<77)return x>330?ACT_GAME_STOP:ACT_NONE;
    if(!mb_game_valid(g))return ACT_NONE;
    if(g->scene==ROOM_RESUME){
        if(y>=183 && y<366){
            if(x>=27 && x<=229)return ACT_BOOK_CONTINUE;
            if(x>=251 && x<=453)return ACT_BOOK_RESTART;
        }
        return y>=389 && y<462 && x>=157 && x<=323?ACT_GAME_EXIT:ACT_NONE;
    }
    if((g->scene==ROOM_MENU || g->scene==ROOM_FORK) && y>=137 && y<369){
        if(x>=27 && x<=229)return g->scene==ROOM_MENU?ACT_STORY:ACT_BOAT;
        if(x>=251 && x<=453)return g->scene==ROOM_MENU?ACT_RIDDLES:ACT_TRAIL;
    }
    if(y<387)return ACT_NONE;
    if(g->scene==ROOM_MENU || g->scene==ROOM_FORK){
        if(x>=50 && x<210)return ACT_GAME_EXIT;
        return x>270 && x<=430?ACT_AGAIN:ACT_NONE;
    }
    if(x<150)return ACT_AGAIN;
    if(g->scene==ROOM_RIDDLE || g->scene==ROOM_CLUE){
        if(x<325)return g->scene==ROOM_RIDDLE?ACT_CLUE:ACT_QUESTION;
        return ACT_REVEAL;
    }
    if(x<325)return ACT_GAME_EXIT;
    return g->scene==ROOM_REVEAL?ACT_QNEXT:ACT_STORY;
}
