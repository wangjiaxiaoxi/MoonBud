#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "xm_library.h"
#include "recent.h"
#include "ota_model.h"
#include "bookmark.h"
#include "chat_caption.h"
#include "ne_model.h"
#include "study_model.h"
#include "role_model.h"
#include "aquarium_model.h"
#include "vl_network.h"
#include "wifi_touch_model.h"
#include "mb_tv_model.h"
enum { MB_W = 480, MB_H = 480, MB_VOLUME_MAX = 100, MB_BRIGHT_MIN = 10, MB_BRIGHT_MAX = 100, MB_LEVEL_STEP = 5 };
typedef enum { HOME, PLAYER, CALIBRATE, CHOOSER, PLAYROOM, PRISM, STORY_SETTINGS, PRISM_SETUP,
    STUDY_MENU, STUDY_CARD, STUDY_RANGES, STUDY_INDEX, STUDY_SETTINGS, DESKTOP, PINYIN_MENU, PINYIN_CARD, ROLE_PICKER, AQUARIUM, AQ_SETUP, AQ_PRISM, LIVE_TV,
    NET_SETUP, XZ_SETUP, NET_CONFIRM, SYSTEM_HELP, NET_SCAN, NET_PASSWORD, NET_JOIN, NETEASE, PET_MENU, RADIO, PODCAST } mb_page_t;
static inline bool mb_study_page(mb_page_t page) { return page>=STUDY_MENU && page<=STUDY_SETTINGS; }
typedef enum { FACE_NONE,FACE_IDLE,FACE_LISTEN,FACE_THINK,FACE_SPEAK } mb_face_t;
typedef enum { ST_READY, ST_LISTENING, ST_THINKING, ST_SPEAKING, ST_OFFLINE, ST_ERROR, ST_CONNECTING } mb_status_t;
typedef enum {
  ACT_NONE, ACT_PLAY, ACT_PREVIOUS, ACT_NEXT, ACT_SONG_BACK, ACT_SONG_NEXT,
  ACT_PTT, ACT_PTT_STOP, ACT_REPEAT, ACT_SETTINGS, ACT_MUSIC, ACT_BACK, ACT_PRISM,
  ACT_VOL_DN, ACT_VOL_UP, ACT_LIGHT_DN, ACT_LIGHT_UP,
  ACT_MORE, ACT_LESS, ACT_MIRROR, ACT_ROTATE, ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT, ACT_CENTER,
  ACT_PICTURES, ACT_FACE, ACT_CHOOSE, ACT_GROUP_PREV, ACT_GROUP_NEXT,
  ACT_SLOT_0, ACT_SLOT_11=ACT_SLOT_0+11,
  ACT_GAMES, ACT_STORY, ACT_RIDDLES, ACT_BOAT, ACT_TRAIL, ACT_CLUE, ACT_REVEAL,
  ACT_AGAIN, ACT_QNEXT, ACT_QUESTION, ACT_GAME_STOP, ACT_GAME_EXIT,
  ACT_BOOK_SETTINGS, ACT_BOOK_TOGGLE, ACT_BOOK_CLEAR, ACT_BOOK_CONTINUE, ACT_BOOK_RESTART, ACT_PRISM_SETUP, ACT_MUTE,
  ACT_STUDY, ACT_STUDY_CONTINUE, ACT_STUDY_RANGE, ACT_STUDY_HINT, ACT_STUDY_NEXT, ACT_STUDY_STOP,
  ACT_STUDY_SETTINGS, ACT_STUDY_TOGGLE, ACT_STUDY_CLEAR,
  ACT_STUDY_BAND_0, ACT_STUDY_BAND_9=ACT_STUDY_BAND_0+9,
  ACT_STUDY_PAGE_0, ACT_STUDY_PAGE_5=ACT_STUDY_PAGE_0+5,
  ACT_STUDY_CELL_0, ACT_STUDY_CELL_19=ACT_STUDY_CELL_0+19,
  ACT_DESKTOP, ACT_DESK_FIRST, ACT_DESK_SECOND, ACT_APP_AI, ACT_APP_PINYIN,
  ACT_PIN_FINAL_0, ACT_PIN_FINAL_5=ACT_PIN_FINAL_0+5,
  ACT_PIN_TONE_0, ACT_PIN_TONE_3=ACT_PIN_TONE_0+3,
  ACT_ROLE_PICK, ACT_ROLE_RETURN, ACT_ROLE_HELLO, ACT_ROLE_PLAY, ACT_ROLE_CHEER, ACT_ROLE_REDUCE,
  ACT_ROLE_SLOT_0, ACT_ROLE_SLOT_5=ACT_ROLE_SLOT_0+5, ACT_ROLE_SLOT_6=ACT_ROLE_SLOT_0+6,
  ACT_PET_MENU, ACT_PET_FEED, ACT_PET_WAKE,
  ACT_MASK_REVEAL, ACT_MASK_PLAY, ACT_MASK_TOUCH,
  ACT_APP_AQUARIUM, ACT_AQ_RIPPLE, ACT_AQ_FEED, ACT_AQ_PAUSE, ACT_AQ_CALM, ACT_AQ_SETUP, ACT_AQ_PRISM,
  ACT_RADIO_LAST,ACT_RADIO_TIMER,ACT_AQ_BETTA,ACT_AQ_SCENE,
  ACT_AQ_DRAW, ACT_AQ_INK, ACT_AQ_LIFT, ACT_AQ_CLEAR, ACT_AQ_COLOR, ACT_AQ_RELEASE,
  ACT_APP_TV, ACT_TV_PREV, ACT_TV_PLAY, ACT_TV_NEXT,
  ACT_NETEASE, ACT_NET_PODCASTS, ACT_NE_LOGOUT, ACT_NE_RETRY,
  ACT_RADIO,ACT_PODCAST,ACT_JUMP_START,ACT_JUMP_HOLD,ACT_JUMP_RELEASE,ACT_MEDIA_LIST,
  ACT_POD_BACK,ACT_POD_FORWARD,ACT_POD_GROUP_PREV,ACT_POD_GROUP_NEXT,
  ACT_IMMERSE, ACT_IMMERSE_START, ACT_IMMERSE_MODE, ACT_IMMERSE_MIN=ACT_IMMERSE_MODE+3,
  ACT_IMMERSE_LAST=ACT_IMMERSE_MIN+2, ACT_IMMERSE_PICK,
  ACT_NE_MENU, ACT_NE_QUEUE, ACT_NE_MODE, ACT_NE_PREV, ACT_NE_NEXT, ACT_NE_FIND, ACT_NE_FM, ACT_NE_LOGIN, ACT_NE_SUBS, ACT_NE_TIMER, ACT_NE_BLUEY, ACT_NE_PRISM,
  ACT_NE_SOURCE_0, ACT_NE_SOURCE_7=ACT_NE_SOURCE_0+7,
  ACT_NE_ROW_0, ACT_NE_ROW_4=ACT_NE_ROW_0+4,
  ACT_XZ_SETUP, ACT_CHAT_START, ACT_CHAT_INTERRUPT, ACT_AUTO_TOGGLE, ACT_CHAT_TOGGLE, ACT_CAPTION_TOGGLE, ACT_WIFI_OPTIONS,
  ACT_NET_SETUP, ACT_NET_CONNECT, ACT_NET_DISCONNECT, ACT_NET_FORGET, ACT_NET_HOST, ACT_NET_BIND, ACT_BIND_CANCEL,
  ACT_NET_CONFIRM, ACT_SYSTEM_HELP, ACT_STUDY_PREV, ACT_POPUP_CLOSE,
  ACT_NET_SCAN, ACT_WIFI_REFRESH, ACT_WIFI_AP_PREV, ACT_WIFI_AP_NEXT,
  ACT_WIFI_AP_0, ACT_WIFI_AP_4=ACT_WIFI_AP_0+4,
  ACT_WIFI_BANK_0, ACT_WIFI_BANK_3=ACT_WIFI_BANK_0+3, ACT_WIFI_ERASE,
  ACT_WIFI_MANUAL, ACT_WIFI_NAME_OK, ACT_WIFI_JOIN, ACT_WIFI_DONE, ACT_WIFI_EYE, ACT_SHADE,
  ACT_AR_MERGE,ACT_AR_SNAKE,ACT_AR_PAIRS,ACT_AR_JUMP,ACT_AR_TTT,ACT_TTT_MODE,ACT_TTT_UNDO,
  ACT_AR_LEFT,ACT_AR_RIGHT,ACT_AR_UP,ACT_AR_DOWN,ACT_AR_BOARD,ACT_AR_RESTART,ACT_AR_PAUSE,
  ACT_AR_CARD,ACT_AR_LAST_CARD=ACT_AR_CARD+15,
  ACT_UPDATE,ACT_UPDATE_RUN,ACT_THEME,ACT_XM_MINE,ACT_XM_ADD,ACT_XM_SAVE,ACT_XM_DELETE,ACT_XM_LAST=ACT_XM_DELETE+3,
  ACT_WIFI_CHAR_0, ACT_WIFI_CHAR_94=ACT_WIFI_CHAR_0+94,
  ACT_LISTEN_LOCK, ACT_LISTEN_UNLOCK, ACT_MINI_OPEN, ACT_MINI_PREV, ACT_MINI_PLAY, ACT_MINI_NEXT, ACT_MINI_STOP, ACT_RECENT,
  ACT_RECENT_CLEAR,ACT_RECENT_PAGE,ACT_RECENT_ROW,ACT_RECENT_LAST=ACT_RECENT_ROW+3
} mb_action_t;
typedef struct {
  uint16_t span;
  int16_t dx,dy;
  uint8_t rotation,mirror,volume,brightness;
  uint8_t pictures,continuous,auto_listen,reserved;
} mb_settings_t;
#include "jump.h"
#include "arcade.h"
typedef enum { ROOM_MENU,ROOM_FORK,ROOM_BOAT,ROOM_TRAIL,ROOM_RIDDLE,ROOM_CLUE,ROOM_REVEAL,ROOM_RESUME } mb_scene_t;
typedef struct { uint8_t scene,round; } mb_game_t;
typedef struct {
  mb_game_t game;
  mb_bookmark_t bookmark;
  mb_study_t study;
  mb_role_t role;
  mb_aq_t aq;
  mb_sketch_t fish;
  bool betta;
  bool courtyard;
  int64_t volume_until;
  uint8_t aquarium_scene;
  vl_net_info_t net;
  mb_wifi_view_t wifi;
  uint8_t net_confirm,popup_card;
  uint8_t bind_seconds;
  bool bind_timeout;
  bool chat_popup,chat_active,caption_enabled,caption_visible;
  uint32_t caption_revision,voice_revision;
  vl_chat_issue_t issue;
  mb_tv_t tv;
  ne_view_t ne;
  mini_t mini;
  mb_update_t update;
  pod_session_t listening;
  xm_view_t xm;
  bool ne_desktop,ne_pod_home,desk_second,shade,clock_valid,battery_valid;
  uint16_t minutes;
  uint8_t battery;
  mb_jump_t jump;
  mb_arcade_t arcade;
  mb_page_t page;
  mb_status_t status;
  mb_face_t face;
  uint8_t pose;
  uint8_t card,track,total,group,prism_card;
  uint8_t pin_final,pin_tone;
  bool choose_study;
  bool playing,online,io_error,bad_track,prefs_error;
  mb_settings_t pref;
  char binding[13];
} mb_view_t;
static inline void mb_volume_feedback(mb_view_t *v,mb_action_t key,int64_t now)
{
    if(key==ACT_VOL_UP || key==ACT_VOL_DN)v->volume_until=now+1500000;
    else if(now>=v->volume_until)v->volume_until=0;
}
void mb_volume_overlay(uint16_t *pixels,const uint8_t *art,const mb_view_t *v);
static inline bool mb_shade_allowed(const mb_view_t *v)
{
    return v->update.state==UP_CLOSED && v->page!=PRISM && v->page!=AQ_PRISM && v->page!=NET_PASSWORD &&
           v->page!=HOME && !v->binding[0] && v->page!=PLAYROOM &&
           !(v->page==NETEASE && (v->ne.prism || v->ne.state==NE_SCAN || v->ne.state==NE_CONFIRM));
}
static inline bool mb_listen_episode(const mb_view_t *v)
{
    mb_page_t owner=v->mini.owner?v->mini.owner:v->page;
    return owner==PODCAST || (owner==NETEASE && ne_episodes(v->ne.source));
}
static inline bool mb_can_lock(const mb_view_t *v)
{
    mb_page_t owner=v->mini.owner?v->mini.owner:v->page;
    return (owner==NETEASE || owner==PODCAST || owner==RADIO) &&
           (v->ne.state==NE_PLAYING || v->ne.state==NE_PAUSED || v->ne.state==NE_BUFFER) &&
           mb_shade_allowed(v) && (v->page<NET_SCAN || v->page>NET_JOIN);
}
static inline void mb_listen_idle(mb_view_t *v,bool idle)
{
    if(!mb_can_lock(v))v->mini.locked=false;
    else if(idle){v->shade=false;v->mini.locked=true;}
}
static inline bool mb_home_gesture(const mb_view_t *v)
{
    if(v->shade)return false;
    switch(v->page){
    case PLAYER:case RADIO:case PODCAST:case CALIBRATE:case PINYIN_MENU:case PINYIN_CARD:
    case STUDY_MENU:case STUDY_CARD:case AQUARIUM:case ROLE_PICKER:return true;
    case NETEASE:return !v->ne.prism && v->ne.state!=NE_FIND && v->ne.state!=NE_SCAN && v->ne.state!=NE_CONFIRM;
    default:return false;
    }
}
static inline bool mb_auto_dialog(const mb_view_t *v)
{
    return v->page==HOME && v->role.enabled && v->pref.auto_listen && !v->io_error &&
           v->net.wifi==VL_WIFI_UP && v->net.host==VL_HOST_ENDPOINT && !v->net.pending &&
           !v->binding[0] && !v->chat_popup && !v->chat_active;
}
/* Only the AI page remains brighter and visible longer; active voice
 * always holds the display but cannot extend its separate mic window. */
enum { MB_AI_DIM_US=180000000, MB_AI_SLEEP_US=300000000,
       MB_OTHER_DIM_US=60000000, MB_OTHER_SLEEP_US=120000000 };
static inline bool mb_ai_awake(const mb_view_t *v)
{
    return v->page==HOME && (v->chat_active || v->role.preparing ||
           v->status==ST_LISTENING || v->status==ST_THINKING || v->status==ST_SPEAKING || v->status==ST_CONNECTING);
}
static inline int64_t mb_dim_after(const mb_view_t *v){return v->page==HOME?MB_AI_DIM_US:MB_OTHER_DIM_US;}
static inline int64_t mb_sleep_after(const mb_view_t *v){return v->page==HOME?MB_AI_SLEEP_US:MB_OTHER_SLEEP_US;}
mb_settings_t mb_defaults(void);
void mb_limit(mb_settings_t *s);
void mb_adjust(mb_settings_t *s, mb_action_t a);
bool mb_navigate(mb_view_t *v,mb_action_t action,int *selection);
int mb_index(const char *utf8);
int mb_card_step(unsigned card,bool next);
mb_action_t mb_hit(const mb_view_t *v,int x,int y);
bool mb_draw(uint16_t *pixels,const uint8_t *art,size_t size,const mb_view_t *v);
bool mb_draw_captions(uint16_t *pixels,const uint8_t *art,size_t size,
                      const mb_view_t *v,const mb_caption_lines_t *captions);
