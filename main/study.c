#include "study.h"
#include "nvs.h"

#define KEY "study_v1"
enum { VERSION=1, RECORD=5 };

/* Independent opt-in store: version, consent, catalog epoch, LE card+1.
 * A zero card field means no bookmark; no time, completion, prompt or identifier. */
static bool unpack(mb_study_t *s,const uint8_t b[RECORD])
{
    unsigned one=b[3] | ((unsigned)b[4]<<8);
    if(b[0]!=VERSION || b[1]>1 || b[2]!=MB_STUDY_EPOCH ||
       one>MB_STUDY_TOTAL || (one && !b[1]))return false;
    s->enabled=b[1];
    s->has_saved=one!=0;
    s->saved=one?one-1:0;
    return true;
}

void mb_study_load(mb_study_t *s,bool ready)
{
    *s=(mb_study_t){0};
    if(!ready){s->failed=true;return;}
    nvs_handle_t h;
    esp_err_t rc=nvs_open("moonbud",NVS_READONLY,&h);
    if(rc!=ESP_OK){s->failed=rc!=ESP_ERR_NVS_NOT_FOUND;return;}
    uint8_t b[RECORD]={0};
    size_t n=sizeof(b);
    rc=nvs_get_blob(h,KEY,b,&n);
    nvs_close(h);
    if(rc==ESP_ERR_NVS_NOT_FOUND)return;
    s->failed=rc!=ESP_OK || n!=RECORD || !unpack(s,b);
}

static bool save(mb_study_t *s,bool enable,bool valid,unsigned id,bool ready)
{
    bool ok=false;
    if(ready && (!valid || (enable && id<MB_STUDY_TOTAL))){
        unsigned one=valid?id+1:0;
        uint8_t b[RECORD]={VERSION,enable,MB_STUDY_EPOCH,one&255,one>>8};
        nvs_handle_t h;
        if(nvs_open("moonbud",NVS_READWRITE,&h)==ESP_OK){
            ok=nvs_set_blob(h,KEY,b,sizeof(b))==ESP_OK && nvs_commit(h)==ESP_OK;
            nvs_close(h);
        }
    }
    /* A failed change cannot create consent. Do not offer an unverified old
     * bookmark this session; an error remains visible. A later boot may still
     * see the last committed record until the parent retries a failed clear. */
    s->enabled=ok?enable:(enable && s->enabled);
    s->has_saved=ok && valid;
    s->saved=s->has_saved?id:0;
    s->failed=!ok;
    s->dirty=false;
    return ok;
}

void mb_study_flush(mb_study_t *s,bool ready)
{
    if(s->dirty)save(s,s->enabled,s->has_saved,s->saved,ready);
}

void mb_study_show(mb_view_t *v,unsigned id)
{
    if(id>=MB_STUDY_TOTAL)return;
    mb_study_t *s=&v->study;
    s->card=id;s->hint=false;
    s->band=mb_study_band_for(id);
    s->grid=(id-mb_study_band_start(s->band))/MB_STUDY_PAGE;
    if(s->enabled && (!s->has_saved || s->saved!=id)){
        s->has_saved=true;s->saved=id;s->dirty=true;
    }
    v->page=STUDY_CARD;
}

bool mb_study_valid(const mb_study_t *s)
{
    return s->card<MB_STUDY_TOTAL && s->band<MB_STUDY_BANDS &&
           s->grid<mb_study_pages(s->band) && (!s->hint || s->card<MB_STUDY_RICH) &&
           (!s->has_saved || (s->enabled && s->saved<MB_STUDY_TOTAL));
}

/* Only the local player consumes these effects. The study state machine
 * does not include a microphone, network or online course interface. */
bool mb_study_action(mb_view_t *v,mb_action_t a,bool ready,mb_study_effect_t *effect)
{
    *effect=STUDY_NO_EFFECT;
    if(!mb_study_page(v->page))return false;
    mb_study_t *s=&v->study;
    switch(v->page){
    case STUDY_MENU:
        if(a==ACT_BACK){v->page=DESKTOP;*effect=STUDY_SILENCE;}
        else if(a==ACT_STUDY_CONTINUE){mb_study_show(v,s->has_saved?s->saved:0);*effect=STUDY_SILENCE;}
        else if(a==ACT_STUDY_RANGE)v->page=STUDY_RANGES;
        else if(a==ACT_STUDY_SETTINGS)v->page=STUDY_SETTINGS;
        else if(a==ACT_CHOOSE){
            int ignored;
            if(mb_navigate(v,a,&ignored)){v->choose_study=true;*effect=STUDY_SILENCE;}
        }
        break;
    case STUDY_CARD:
        if(a==ACT_BACK || a==ACT_STUDY_STOP || a==ACT_STUDY_RANGE){
            v->page=a==ACT_STUDY_RANGE?STUDY_INDEX:STUDY_MENU;
            s->hint=false;*effect=STUDY_SILENCE;
        }else if((a==ACT_STUDY_NEXT && s->card+1<MB_STUDY_TOTAL) || (a==ACT_STUDY_PREV && s->card>0)){
            mb_study_show(v,a==ACT_STUDY_PREV?s->card-1:s->card+1);*effect=STUDY_SILENCE;
        }else if(a==ACT_STUDY_HINT && s->card<MB_STUDY_RICH){
            s->hint=!s->hint;*effect=STUDY_SILENCE;
        }
        break;
    case STUDY_RANGES:
        if(a==ACT_BACK)v->page=STUDY_MENU;
        else if(a>=ACT_STUDY_BAND_0 && a<=ACT_STUDY_BAND_9){
            s->band=a-ACT_STUDY_BAND_0;s->grid=0;v->page=STUDY_INDEX;
        }
        break;
    case STUDY_INDEX:
        if(a==ACT_BACK)v->page=STUDY_RANGES;
        else if(a>=ACT_STUDY_PAGE_0 && a<=ACT_STUDY_PAGE_5){
            unsigned p=a-ACT_STUDY_PAGE_0;
            if(p<mb_study_pages(s->band))s->grid=p;
        }else if(a>=ACT_STUDY_CELL_0 && a<=ACT_STUDY_CELL_19){
            unsigned id=mb_study_slot(s->band,s->grid,a-ACT_STUDY_CELL_0);
            if(id<MB_STUDY_TOTAL){mb_study_show(v,id);*effect=STUDY_SILENCE;}
        }
        break;
    case STUDY_SETTINGS:
        if(a==ACT_BACK)v->page=STUDY_MENU;
        else if(a==ACT_STUDY_TOGGLE)save(s,!s->enabled,false,0,ready);
        else if(a==ACT_STUDY_CLEAR && (s->has_saved || s->failed))save(s,s->enabled,false,0,ready);
        break;
    default:break;
    }
    return true;
}

mb_action_t mb_study_hit(const mb_view_t *v,int x,int y)
{
    if(!v || (unsigned)x>=MB_W || (unsigned)y>=MB_H || !mb_study_valid(&v->study))return ACT_NONE;
    const mb_study_t *s=&v->study;
    if(y>=15 && y<69 && x>=341 && x<453 && (v->page==STUDY_RANGES ||
       v->page==STUDY_INDEX || v->page==STUDY_SETTINGS))return ACT_BACK;
    switch(v->page){
    case STUDY_MENU:
        if(y>=15 && y<69 && x>=321 && x<456)return ACT_CHOOSE;
        if(x>=43 && x<437){
            if(y>=201 && y<276)return ACT_STUDY_CONTINUE;
            if(y>=292 && y<365)return ACT_STUDY_RANGE;
            if(y>=395 && y<452)return ACT_STUDY_SETTINGS;
        }
        break;
    case STUDY_CARD:
        if(y>=98 && y<383 && x>=30 && x<450 && s->card<MB_STUDY_RICH)return ACT_STUDY_HINT;
        if(y>=15 && y<69 && x>=341 && x<454)return ACT_STUDY_STOP;
        if(y>=397 && y<458){
            if(x>=27 && x<157 && s->card<MB_STUDY_RICH)return ACT_STUDY_HINT;
            if(x>=175 && x<305)return ACT_STUDY_RANGE;
            if(x>=323 && x<453 && s->card+1<MB_STUDY_TOTAL)return ACT_STUDY_NEXT;
        }
        break;
    case STUDY_RANGES:
        for(int i=0;i<MB_STUDY_BANDS;i++){
            int cx=131+(i%2)*218,cy=112+(i/2)*74;
            if(x>=cx-95 && x<cx+95 && y>=cy-29 && y<cy+29)
                return (mb_action_t)(ACT_STUDY_BAND_0+i);
        }
        break;
    case STUDY_INDEX:
        for(int i=0;i<MB_STUDY_PAGE;i++){
            int cx=72+(i%5)*84,cy=109+(i/5)*77;
            if(x>=cx-36 && x<cx+36 && y>=cy-33 && y<cy+33 &&
               mb_study_slot(s->band,s->grid,i)<MB_STUDY_TOTAL)
                return (mb_action_t)(ACT_STUDY_CELL_0+i);
        }
        for(unsigned p=0;p<mb_study_pages(s->band);p++){
            int cx=77+(int)p*65;
            if(x>=cx-26 && x<cx+26 && y>=395 && y<453)
                return (mb_action_t)(ACT_STUDY_PAGE_0+p);
        }
        break;
    case STUDY_SETTINGS:
        if(y>=251 && y<311 && x>=120 && x<360)return ACT_STUDY_TOGGLE;
        if(y>=394 && y<454 && x>=135 && x<345 && (s->has_saved || s->failed))return ACT_STUDY_CLEAR;
        break;
    default:break;
    }
    return ACT_NONE;
}
