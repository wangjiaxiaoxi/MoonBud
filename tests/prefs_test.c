#include "prefs.h"
#include "story_book.h"
#include "study.h"
#include "role.h"
#include "game.h"
#include "apps.h"
#include "nvs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { LEGACY, V2, V3, VIEW, BOOK, STUDY, ROLE, PET, CAPTION, THEME, KEYS };
typedef struct { uint8_t data[20]; size_t len; } blob;
static blob row[KEYS],pending;
static unsigned pending_key,opened,sets,commits;
static bool fail_open,fail_set,fail_commit;
static unsigned key(const char *name)
{
    if(!strcmp(name,"view_v1"))return LEGACY;
    if(!strcmp(name,"view_v2"))return V2;
    if(!strcmp(name,"view_v3"))return V3;
    if(!strcmp(name,"view_v4"))return VIEW;
    if(!strcmp(name,"story_v1"))return BOOK;
    if(!strcmp(name,"study_v1"))return STUDY;
    if(!strcmp(name,"pet_v1"))return PET;
    if(!strcmp(name,"theme_v1"))return THEME;
    if(!strcmp(name,"caption_v1"))return CAPTION;
    assert(!strcmp(name,"role_v1"));return ROLE;
}
static void reset(void)
{
    assert(!opened);
    memset(row,0,sizeof(row));pending=(blob){0};pending_key=0;
    sets=commits=0;fail_open=fail_set=fail_commit=false;
}
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h)
{
    assert(!opened && !strcmp(name,"moonbud"));
    if(fail_open)return ESP_FAIL;
    if(mode==NVS_READONLY && !row[LEGACY].len && !row[V2].len && !row[V3].len && !row[VIEW].len && !row[BOOK].len && !row[STUDY].len && !row[ROLE].len && !row[PET].len && !row[CAPTION].len && !row[THEME].len)return ESP_ERR_NVS_NOT_FOUND;
    *h=opened=mode;return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *name,void *value,size_t *n)
{
    assert(opened==h && h==NVS_READONLY);
    const blob *b=&row[key(name)];
    if(!b->len)return ESP_ERR_NVS_NOT_FOUND;
    if(*n<b->len)return ESP_FAIL;
    memcpy(value,b->data,b->len);
    *n=b->len;return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *name,const void *value,size_t n)
{
    unsigned k=key(name);
    assert(opened==h && h==NVS_READWRITE && k!=LEGACY && n==((k==PET || k==CAPTION || k==THEME)?1u:k==VIEW?14u:k==BOOK?6u:k==STUDY?5u:3u));
    ++sets;
    if(fail_set)return ESP_FAIL;
    memcpy(pending.data,value,n);pending.len=n;pending_key=k;return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h)
{
    assert(opened==h && h==NVS_READWRITE && pending.len);
    if(fail_commit)return ESP_FAIL;
    row[pending_key]=pending;
    ++commits;return ESP_OK;
}
void nvs_close(nvs_handle_t h)
{
    assert(opened==h);
    opened=0;pending=(blob){0};
}

void settings_test(void)
{
    reset();
    mb_settings_t pref,loaded;
    assert(!mb_pref_load(&pref,false) && pref.pictures && pref.volume==50 && pref.brightness==50);
    assert(mb_pref_load(&pref,true) && pref.pictures);
    pref.volume=1;pref.brightness=5;pref.rotation=3;pref.dx=40;
    memcpy(row[LEGACY].data,&pref,10);row[LEGACY].len=10;
    assert(mb_pref_load(&loaded,true) && loaded.volume==15 && loaded.brightness==60);
    memcpy(row[V2].data,&pref,12);row[V2].len=12;row[V2].data[11]=0;
    row[V2].data[10]=0;
    assert(mb_pref_load(&loaded,true) && !loaded.pictures && loaded.volume==15 && loaded.brightness==60);
    loaded.pictures=1;
    assert(mb_pref_action(&loaded,ACT_PICTURES)==MB_PREF_SAVE && !loaded.pictures);
    assert(mb_pref_action(&loaded,ACT_VOL_UP)==(MB_PREF_SAVE|MB_PREF_VOLUME) && loaded.volume==20);
    assert(mb_pref_action(&loaded,ACT_LIGHT_DN)==(MB_PREF_SAVE|MB_PREF_BRIGHTNESS) && loaded.brightness==55);
    assert(mb_pref_store(&loaded,true));
    memset(&loaded,0,sizeof(loaded));
    assert(mb_pref_load(&loaded,true) && !loaded.pictures && loaded.volume==20 && loaded.brightness==55 && loaded.dx==40);
    assert(mb_pref_action(&loaded,ACT_MUTE)==(MB_PREF_SAVE|MB_PREF_VOLUME) && loaded.volume==0);
    assert(mb_pref_store(&loaded,true));
    assert(mb_pref_load(&loaded,true) && loaded.volume==0);
    assert(mb_pref_action(&loaded,ACT_VOL_DN)==0 && loaded.volume==0);
    assert(mb_pref_action(&loaded,ACT_MUTE)==(MB_PREF_SAVE|MB_PREF_VOLUME) && loaded.volume==15);
    for(int i=0;i<22;i++){
        unsigned c=mb_pref_action(&loaded,ACT_VOL_UP);
        assert(c==(i<17?(MB_PREF_SAVE|MB_PREF_VOLUME):0));
        c=mb_pref_action(&loaded,ACT_LIGHT_UP);
        assert(c==(i<9?(MB_PREF_SAVE|MB_PREF_BRIGHTNESS):0));
    }
    assert(loaded.volume==100 && loaded.brightness==100);
    for(int i=0;i<22;i++){
        unsigned c=mb_pref_action(&loaded,ACT_LIGHT_DN);
        assert(c==(i<18?(MB_PREF_SAVE|MB_PREF_BRIGHTNESS):0));
    }
    assert(loaded.brightness==10 && mb_pref_store(&loaded,true));
    assert(mb_pref_load(&loaded,true) && loaded.brightness==10 && loaded.volume==100);
    mb_adjust(&loaded,ACT_PICTURES);
    fail_commit=true;assert(!mb_pref_store(&loaded,true));
    assert(mb_pref_load(&loaded,true) && !loaded.pictures);
    fail_commit=false;mb_adjust(&loaded,ACT_PICTURES);assert(mb_pref_store(&loaded,true));
    assert(mb_pref_load(&loaded,true) && loaded.pictures && loaded.rotation==3);
    assert(loaded.continuous && loaded.auto_listen);
    loaded.auto_listen=0;loaded.continuous=1;
    assert(mb_pref_store(&loaded,true) && mb_pref_load(&loaded,true) && loaded.continuous==1 && !loaded.auto_listen);
    row[VIEW].data[11]=2;assert(!mb_pref_load(&loaded,true));
    row[VIEW].data[11]=0;
    row[VIEW].data[10]=2;assert(!mb_pref_load(&loaded,true) && loaded.pictures);
    row[VIEW].len=4;assert(!mb_pref_load(&loaded,true) && loaded.volume==50 && loaded.brightness==50);
    row[VIEW].len=18;assert(!mb_pref_load(&loaded,true) && loaded.pictures && !opened);
    row[VIEW].len=0;
    memcpy(row[V3].data,&pref,12);row[V3].len=12;row[V3].data[11]=0;
    assert(mb_pref_load(&loaded,true) && !loaded.continuous && loaded.auto_listen);
    bool warm=true;
    assert(mb_theme_load(&warm,true) && !warm);
    assert(mb_theme_store(false,true) && mb_theme_load(&warm,true) && !warm);
    fail_commit=true;
    assert(!mb_theme_store(true,true) && mb_theme_load(&warm,true) && !warm);
    fail_commit=false;
    assert(mb_theme_store(true,true) && mb_theme_load(&warm,true) && warm);
    bool subtitles=true;
    assert(mb_caption_pref_load(&subtitles,true) && !subtitles);
    const blob unchanged=row[V3];
    assert(mb_caption_pref_store(true,true) && mb_caption_pref_load(&subtitles,true) && subtitles);
    assert(row[CAPTION].len==1 && row[CAPTION].data[0]==1 && !memcmp(&unchanged,&row[V3],sizeof(blob)));
    fail_commit=true;
    assert(!mb_caption_pref_store(false,true) && mb_caption_pref_load(&subtitles,true) && subtitles);
    fail_commit=false;
    row[CAPTION].data[0]=2;
    assert(!mb_caption_pref_load(&subtitles,true) && !subtitles);
    assert(mb_caption_pref_store(false,true) && mb_caption_pref_load(&subtitles,true) && !subtitles);
    puts("PASS settings migration, mute and brightness, caption toggle only (one byte), rollback and failures");
}

static void record(bool enable,unsigned scene,unsigned branch)
{
    uint8_t expected[]={1,enable,scene?1:0,scene?1:0,scene,branch};
    assert(row[BOOK].len==sizeof expected && !memcmp(row[BOOK].data,expected,sizeof expected));
}
static mb_view_t reboot(void)
{
    mb_view_t v={.page=HOME,.status=ST_OFFLINE};
    (void)mb_pref_load(&v.pref,true);
    mb_book_load(&v.bookmark,true);
    return v;
}
static void open_settings(mb_view_t *v)
{
    v->page=CALIBRATE;
    assert(mb_book_settings(v,ACT_BOOK_SETTINGS,true));
    assert(v->page==STORY_SETTINGS);
}
static int play_story(mb_view_t *v)
{
    if(v->page==DESKTOP)v->page=HOME; // shared offline story controller
    assert(v->page==HOME);
    assert(mb_book_game(v,ACT_GAMES,true)==GAME_CLIP_LOBBY);
    return mb_book_game(v,ACT_STORY,true);
}
static void enter_riddles(mb_view_t *v)
{
    assert(mb_book_game(v,ACT_GAMES,true)==GAME_CLIP_LOBBY);
    assert(mb_book_game(v,ACT_RIDDLES,true)==GAME_CLIP_MOON_ASK);
    assert(mb_book_game(v,ACT_REVEAL,true)==GAME_CLIP_MOON_SHOW);
    assert(mb_book_game(v,ACT_QNEXT,true)==GAME_CLIP_FISH_ASK);
    assert(mb_book_game(v,ACT_GAME_EXIT,true)==GAME_STOP && v->page==DESKTOP);
}
void bookmark_test(void)
{
    reset();
    mb_view_t v=reboot();
    assert(!v.bookmark.failed && !v.bookmark.enabled && !mb_book_has(&v.bookmark) && !sets);
    assert(!mb_book_settings(&v,ACT_BOOK_TOGGLE,true));
    assert(play_story(&v)==GAME_CLIP_FORK && mb_book_game(&v,ACT_BOAT,true)==GAME_CLIP_BOAT);
    assert(!sets && !row[BOOK].len);
    v=reboot();assert(play_story(&v)==GAME_CLIP_FORK);
    assert(mb_book_game(&v,ACT_GAME_EXIT,true)==GAME_STOP && !sets);
    // Existing settings are orthogonal: old app data cannot turn bookmarks on.
    v.pref.volume=5;v.pref.brightness=2;v.pref.pictures=0;
    memcpy(row[LEGACY].data,&v.pref,10);row[LEGACY].len=10;
    v=reboot();
    assert(!v.bookmark.enabled && v.pref.volume==85 && v.pref.brightness==25 && v.pref.pictures);
    v.pref.pictures=0;
    assert(mb_pref_store(&v.pref,true));
    blob prefs=row[VIEW];
    v=reboot();assert(!v.pref.pictures && v.pref.volume==85 && !v.bookmark.enabled);
    open_settings(&v);
    unsigned old=sets;
    assert(mb_book_settings(&v,ACT_BOOK_CLEAR,true) && sets==old);
    assert(mb_book_settings(&v,ACT_PTT,true) && sets==old); // local page only
    assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true) && v.bookmark.enabled);
    record(true,0,0);
    assert(mb_book_settings(&v,ACT_BACK,true) && v.page==CALIBRATE);
    v=reboot();old=sets;enter_riddles(&v);assert(sets==old);record(true,0,0);
    assert(play_story(&v)==GAME_CLIP_FORK && v.bookmark.point==BOOK_FORK);record(true,1,0);
    assert(mb_book_game(&v,ACT_AGAIN,true)==GAME_CLIP_FORK && sets==old+1);
    assert(mb_book_game(&v,ACT_BOAT,true)==GAME_CLIP_BOAT && v.bookmark.point==BOOK_BOAT);record(true,2,1);
    assert(!memcmp(&prefs,&row[VIEW],sizeof prefs));
    v=reboot();
    assert(mb_book_has(&v.bookmark) && v.bookmark.point==BOOK_BOAT);
    old=sets;
    assert(play_story(&v)==GAME_STOP && v.game.scene==ROOM_RESUME && sets==old);
    assert(mb_book_game(&v,ACT_BOOK_CONTINUE,true)==GAME_CLIP_BOAT && v.game.scene==ROOM_BOAT && sets==old);
    assert(mb_game_glyph(&v.game)==mb_index("月"));
    assert(mb_book_game(&v,ACT_BACK,true)==GAME_STOP && v.game.scene==ROOM_MENU);
    assert(mb_book_game(&v,ACT_STORY,true)==GAME_STOP && v.game.scene==ROOM_RESUME);
    assert(mb_book_game(&v,ACT_BOOK_RESTART,true)==GAME_CLIP_FORK && v.game.scene==ROOM_FORK);
    record(true,1,0);assert(sets==old+1);
    v=reboot();
    assert(play_story(&v)==GAME_STOP && mb_book_game(&v,ACT_BOOK_CONTINUE,true)==GAME_CLIP_FORK);
    assert(mb_book_game(&v,ACT_TRAIL,true)==GAME_CLIP_TRAIL);record(true,2,2);
    v=reboot();assert(play_story(&v)==GAME_STOP && mb_book_game(&v,ACT_BOOK_CONTINUE,true)==GAME_CLIP_TRAIL);
    v=reboot();open_settings(&v);
    assert(mb_book_settings(&v,ACT_BOOK_CLEAR,true) && v.bookmark.enabled && !mb_book_has(&v.bookmark));
    record(true,0,0);v=reboot();assert(play_story(&v)==GAME_CLIP_FORK);
    assert(mb_book_game(&v,ACT_BOAT,true)==GAME_CLIP_BOAT);
    v=reboot();open_settings(&v);assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true) && !v.bookmark.enabled);
    record(false,0,0);v=reboot();assert(!v.bookmark.enabled && !mb_book_has(&v.bookmark));
    open_settings(&v);assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true));record(true,0,0);
    v=reboot();assert(play_story(&v)==GAME_CLIP_FORK);
    assert(!memcmp(&prefs,&row[VIEW],sizeof prefs));
    puts("PASS bookmark: default off, existing v1/v2 unaffected, riddles never write, both branches & fork after simulated reboot, restart/clear/disable/re-enable");
}
void bookmark_failure_test(void)
{
    reset();
    mb_view_t v=reboot();
    open_settings(&v);
    fail_set=true;
    assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true) && v.bookmark.failed && !v.bookmark.enabled && !commits);
    fail_set=false;
    assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true) && v.bookmark.enabled && !v.bookmark.failed);
    v=reboot();assert(play_story(&v)==GAME_CLIP_FORK);record(true,1,0);
    fail_commit=true;
    assert(mb_book_game(&v,ACT_TRAIL,true)==GAME_CLIP_TRAIL && v.bookmark.enabled && v.bookmark.failed && !mb_book_has(&v.bookmark));
    record(true,1,0); // Error never claims good write; the previous data might remain.
    v=reboot();open_settings(&v);
    assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true) && !v.bookmark.enabled && v.bookmark.failed);
    record(true,1,0);
    fail_commit=false;
    assert(mb_book_settings(&v,ACT_BOOK_CLEAR,true) && !v.bookmark.failed && !v.bookmark.enabled);
    record(false,0,0);v=reboot();assert(!v.bookmark.enabled);
    const uint8_t invalid[][6]={
        {2,1,1,1,2,2},{1,2,1,1,2,2},{1,1,8,1,2,2},{1,1,1,7,2,2},
        {1,1,1,1,1,2},{1,1,1,1,2,0},{1,1,1,1,2,9},{1,0,1,1,2,2},{1,1,0,0,0,1}
    };
    unsigned n=sets;
    for(size_t i=0;i<sizeof invalid/sizeof invalid[0];i++){
        memcpy(row[BOOK].data,invalid[i],6);row[BOOK].len=6;
        v=reboot();
        assert(v.bookmark.failed && !v.bookmark.enabled && !mb_book_has(&v.bookmark));
        assert(play_story(&v)==GAME_CLIP_FORK && sets==n);
    }
    row[BOOK].len=3;v=reboot();assert(v.bookmark.failed && !v.bookmark.enabled);
    row[BOOK].len=18;v=reboot();assert(v.bookmark.failed && !v.bookmark.enabled && !opened);
    fail_open=true;mb_book_load(&v.bookmark,true);assert(v.bookmark.failed && !v.bookmark.enabled);
    fail_open=false;mb_book_load(&v.bookmark,false);assert(v.bookmark.failed && !v.bookmark.enabled);
    assert(sets==n);
    puts("PASS bookmark failures: NVS unavailable/open/set/commit, clear retry, stale schema/story/edition and unapproved combinations fail closed");
}

static void enter_study(mb_view_t *v)
{
    mb_study_effect_t out;
    assert(!mb_study_action(v,ACT_STUDY,true,&out) && out==STUDY_NO_EFFECT);
    assert(mb_apps_action(v,ACT_DESKTOP));
    assert(mb_apps_action(v,ACT_STUDY) && v->page==STUDY_MENU);
}
static mb_study_effect_t study(mb_view_t *v,mb_action_t a)
{
    mb_study_effect_t out;
    assert(mb_study_action(v,a,true,&out));
    return out;
}
static void checkpoint(const mb_study_t *v,bool on,unsigned one)
{
    assert(v->enabled==on && v->has_saved==(one!=0) && !v->dirty);
    if(one)assert(v->saved==one-1);
}
void role_storage_test(void)
{
    reset();
    mb_role_t r;
    mb_role_load(&r,true);assert(r.selected==MB_ROLE_FACE && !r.reduced && !r.save_error && !sets);
    r.selected=5;r.reduced=true;
    assert(mb_role_save(&r,true) && commits==1 && !r.save_error);
    assert(row[ROLE].len==3 && row[ROLE].data[0]==1 && row[ROLE].data[1]==5 && row[ROLE].data[2]==1);
    mb_role_load(&r,true);assert(r.selected==5 && r.reduced && !r.save_error);
    r.selected=3;r.reduced=false;fail_commit=true;
    assert(!mb_role_save(&r,true) && r.save_error);
    mb_role_load(&r,true);assert(r.selected==5 && r.reduced && !r.save_error);
    fail_commit=false;r.selected=MB_ROLE_FACE;r.reduced=false;
    assert(mb_role_save(&r,true) && commits==2);
    mb_role_load(&r,true);assert(r.selected==MB_ROLE_FACE && !r.reduced && !r.save_error);
    const uint8_t bad[][3]={{2,5,1},{1,7,1},{1,2,3}};
    for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);i++){
        memcpy(row[ROLE].data,bad[i],3);
        mb_role_load(&r,true);assert(r.selected==MB_ROLE_FACE && !r.reduced && r.save_error);
    }
    row[ROLE].len=2;mb_role_load(&r,true);assert(r.save_error && r.selected==MB_ROLE_FACE);
    mb_role_load(&r,false);assert(r.save_error && r.selected==MB_ROLE_FACE);
    assert(!row[BOOK].len && !row[STUDY].len && !row[VIEW].len && commits==2);
    reset();
    mb_bond_load(&r,true);
    assert(!r.bond && !r.bond_error && !sets);
    r.bond=67;r.wake_enabled=true;
    assert(mb_bond_save(&r,true) && row[PET].len==1 && commits==1);
    mb_role_load(&r,true);
    mb_bond_load(&r,true);
    assert(r.bond==67 && !r.wake_enabled && !r.bond_error);
    r.bond=92;fail_commit=true;
    assert(!mb_bond_save(&r,true) && r.bond_error);
    mb_bond_load(&r,true);assert(r.bond==67);
    row[PET].data[0]=101;mb_bond_load(&r,true);
    assert(!r.bond && r.bond_error);
    reset();
    mb_view_t picker={.page=ROLE_PICKER};
    mb_role_load(&picker.role,true);
    mb_role_pick_action(&picker,ACT_ROLE_REDUCE,true);
    assert(picker.page==ROLE_PICKER && picker.role.reduced);
    fail_commit=true;
    mb_role_pick_action(&picker,ACT_ROLE_SLOT_0,true);
    assert(picker.page==ROLE_PICKER && picker.role.save_error);
    fail_commit=false;
    mb_role_pick_action(&picker,ACT_ROLE_SLOT_0,true);
    assert(picker.page==XZ_SETUP && !picker.role.save_error);
    mb_role_load(&picker.role,true);
    assert(picker.role.selected==0 && picker.role.reduced && !picker.role.enabled);
    puts("PASS pet bond: independent one-byte record, default mic off, failed save and corrupt value");
    puts("PASS character preferences default robot face, separate local NVS record, reboot, bad record and failed write fallback");
}
void study_storage_test(void)
{
    reset();
    mb_view_t v=reboot();
    mb_study_load(&v.study,true);checkpoint(&v.study,false,0);
    enter_study(&v);
    assert(study(&v,ACT_STUDY_CONTINUE)==STUDY_SILENCE && v.study.card==0);
    study(&v,ACT_STUDY_NEXT);mb_study_flush(&v.study,true);
    assert(!sets && !v.study.has_saved && !v.study.dirty);
    // Preserve a genuine already-committed story checkpoint and old preferences.
    v.page=HOME;
    assert(mb_pref_store(&v.pref,true));
    open_settings(&v);
    assert(mb_book_settings(&v,ACT_BOOK_TOGGLE,true) && v.bookmark.enabled);
    assert(mb_book_settings(&v,ACT_BACK,true));v.page=HOME;
    assert(play_story(&v)==GAME_CLIP_FORK && mb_book_game(&v,ACT_BOAT,true)==GAME_CLIP_BOAT);
    const blob keep_story=row[BOOK],keep_view=row[VIEW];
    v=reboot();assert(v.bookmark.point==BOOK_BOAT);
    mb_study_load(&v.study,true);checkpoint(&v.study,false,0);
    enter_study(&v);study(&v,ACT_STUDY_SETTINGS);
    fail_set=true;
    study(&v,ACT_STUDY_TOGGLE);
    assert(v.study.failed && !v.study.enabled && !row[STUDY].len);
    fail_set=false;
    study(&v,ACT_STUDY_TOGGLE);checkpoint(&v.study,true,0);
    assert(row[STUDY].len==5);
    unsigned old=commits;
    study(&v,ACT_BACK);
    study(&v,ACT_STUDY_RANGE);
    study(&v,ACT_STUDY_BAND_9);
    study(&v,(mb_action_t)(ACT_STUDY_PAGE_0+2));
    study(&v,(mb_action_t)(ACT_STUDY_CELL_0+17));
    assert(v.study.card==997 && v.study.dirty && commits==old);
    study(&v,ACT_STUDY_NEXT);
    assert(v.study.card==998 && v.study.dirty && commits==old);
    mb_study_t before_save;
    mb_study_load(&before_save,true);checkpoint(&before_save,true,0);
    mb_study_flush(&v.study,true);checkpoint(&v.study,true,999);
    assert(commits==old+1);
    const uint8_t expected[]={1,1,MB_STUDY_EPOCH,999&255,999>>8};
    assert(!memcmp(row[STUDY].data,expected,sizeof expected));
    v=reboot();mb_study_load(&v.study,true);checkpoint(&v.study,true,999);
    /* The stored number is a card ID, not a row in the user's current
       filter; changing browser navigation does not write NVS. */
    enter_study(&v);study(&v,ACT_STUDY_RANGE);study(&v,ACT_STUDY_BAND_0);
    study(&v,ACT_STUDY_PAGE_5);study(&v,ACT_BACK);study(&v,ACT_BACK);
    assert(study(&v,ACT_STUDY_CONTINUE)==STUDY_SILENCE && v.study.card==998 &&
           !v.study.hint && !v.study.dirty && commits==old+1);
    assert(study(&v,ACT_STUDY_STOP)==STUDY_SILENCE);
    study(&v,ACT_STUDY_SETTINGS);
    fail_commit=true;
    study(&v,ACT_STUDY_CLEAR);
    assert(v.study.failed && !v.study.has_saved && !v.study.dirty);
    mb_study_load(&before_save,true);checkpoint(&before_save,true,999);
    fail_commit=false;
    study(&v,ACT_STUDY_CLEAR);checkpoint(&v.study,true,0);
    assert(!v.study.failed && memcmp(row[STUDY].data,expected,sizeof expected));
    v=reboot();mb_study_load(&v.study,true);checkpoint(&v.study,true,0);
    enter_study(&v);study(&v,ACT_STUDY_CONTINUE);
    mb_study_flush(&v.study,true);checkpoint(&v.study,true,1);
    study(&v,ACT_STUDY_STOP);study(&v,ACT_STUDY_SETTINGS);study(&v,ACT_STUDY_TOGGLE);
    v=reboot();mb_study_load(&v.study,true);checkpoint(&v.study,false,0);
    enter_study(&v);study(&v,ACT_STUDY_SETTINGS);study(&v,ACT_STUDY_TOGGLE);
    v=reboot();mb_study_load(&v.study,true);checkpoint(&v.study,true,0);
    const uint8_t invalid[][5]={{2,1,1,1,0},{1,2,1,1,0},{1,1,2,1,0},
        {1,0,1,1,0},{1,1,1,0xE9,3},{1,1,1,0xFF,0xFF}};
    old=commits;
    for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++){
        memcpy(row[STUDY].data,invalid[i],5);row[STUDY].len=5;
        v=reboot();mb_study_load(&v.study,true);checkpoint(&v.study,false,0);assert(v.study.failed);
        enter_study(&v);study(&v,ACT_STUDY_CONTINUE);
        assert(v.study.card==0 && !v.study.dirty && commits==old);
    }
    row[STUDY].len=3;mb_study_load(&before_save,true);assert(before_save.failed && !before_save.enabled);
    row[STUDY].len=19;mb_study_load(&before_save,true);assert(before_save.failed && !before_save.enabled);
    fail_open=true;mb_study_load(&before_save,true);assert(before_save.failed && !before_save.enabled);
    mb_study_load(&before_save,false);assert(before_save.failed && !before_save.enabled);
    assert(!memcmp(&row[BOOK],&keep_story,sizeof keep_story) && !memcmp(&row[VIEW],&keep_view,sizeof keep_view));
    puts("PASS independent study resume: default off, opt-in, coalescing, exact high ID and newly selected range, reboot, clear, opt-out, corrupt/missing/old ID and NVS errors; story/settings unchanged");
}
