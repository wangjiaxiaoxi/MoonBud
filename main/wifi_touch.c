#include "wifi_touch.h"
#include "system_setup.h"
#include <string.h>

static const char *const keyboard[MB_WIFI_BANKS][MB_WIFI_ROWS]={
    {"qwertyuiop","asdfghjkl","zxcvbnm"},
    {"QWERTYUIOP","ASDFGHJKL","ZXCVBNM"},
    {"1234567890",".-_@+#*?!","=:;/,~%|}"},
    {"!\"#$%&'()*","+,-./:;<=>","?@[\\]^_\x60{"},
};
unsigned mb_wifi_char(unsigned bank,unsigned row,unsigned col)
{
    if(bank>=MB_WIFI_BANKS || row>=MB_WIFI_ROWS || col>=MB_WIFI_COLUMNS)return 0;
    const char *keys=keyboard[bank][row];
    return col<strlen(keys)?(unsigned char)keys[col]:0;
}
bool mb_wifi_valid(const mb_wifi_view_t *v)
{
    return (!v->editing_name || v->manual) && !v->name[VL_WIFI_SSID_BYTES] &&
           v->length<=VL_WIFI_PASS_BYTES && v->scan.status<=VL_SCAN_TIMEOUT && v->scan.count<=VL_SCAN_LIMIT &&
           v->selected<VL_SCAN_LIMIT && v->bank<MB_WIFI_BANKS &&
           v->list_page<((VL_SCAN_LIMIT+MB_WIFI_PAGE_SIZE-1)/MB_WIFI_PAGE_SIZE);
}
void mb_wifi_wipe(mb_wifi_keys_t *keys)
{
    volatile uint8_t *p=(void *)keys;
    for(size_t i=0;i<sizeof(*keys);i++)p[i]=0;
}
void mb_wifi_clear(mb_wifi_view_t *v,mb_wifi_keys_t *keys)
{
    mb_wifi_wipe(keys);
    memset(v,0,sizeof(*v));
}
static void clear_input(mb_wifi_view_t *v,mb_wifi_keys_t *keys)
{
    mb_wifi_wipe(keys);
    v->length=0;
    v->reveal=false;
    v->valid_input=false;
    v->bank=0;
}
void mb_wifi_visibility_tick(mb_wifi_view_t *w,mb_wifi_keys_t *keys,int64_t now)
{
    if(!w->reveal || !keys->len || (keys->hide_at && now>=keys->hide_at)){
        w->reveal=false;
        keys->hide_at=0;
    }else if(!keys->hide_at)keys->hide_at=now+8000000LL;
}
static bool scan_ready(const mb_wifi_view_t *w)
{
    return !w->denied && w->scan.status==VL_SCAN_READY && w->scan.generation;
}
static bool can_name(const mb_wifi_view_t *w)
{
    return !w->denied && w->scan.generation && w->scan.status>=VL_SCAN_READY &&
           w->scan.status<=VL_SCAN_TIMEOUT;
}
static bool can_submit(const mb_wifi_view_t *w)
{
    return w->manual?can_name(w) && w->name[0] && !w->editing_name:
                     scan_ready(w) && w->selected<w->scan.count;
}
static bool more_rows(const mb_wifi_view_t *w)
{
    return scan_ready(w) && (w->list_page+1)*MB_WIFI_PAGE_SIZE<w->scan.count;
}
static bool joining(const mb_view_t *v)
{
    return !v->wifi.denied && (v->net.pending || v->net.wifi==VL_WIFI_STARTING);
}
static bool joined(const mb_view_t *v)
{
    return !v->wifi.denied && !joining(v) && v->net.wifi==VL_WIFI_UP;
}
mb_action_t mb_wifi_hit(const mb_view_t *v,int x,int y)
{
    const mb_wifi_view_t *w=&v->wifi;
    if(x>=342 && x<455 && y>=15 && y<69)return ACT_BACK;
    if(v->page==NET_SCAN){
        if(x>=31 && x<172 && y>=72 && y<116 && mb_system_can_connect(v))return ACT_NET_CONNECT;
        if(x>=179 && x<309 && y>=72 && y<116 && can_name(w))return ACT_WIFI_MANUAL;
        if(x>=316 && x<449 && y>=72 && y<116)return ACT_WIFI_OPTIONS;
        if(x>=31 && x<450 && y>=120 && y<390 && scan_ready(w)){
            unsigned i=(y-120)/54;
            if(w->list_page*MB_WIFI_PAGE_SIZE+i<w->scan.count)
                return (mb_action_t)(ACT_WIFI_AP_0+i);
        }
        if(y>=405 && y<461){
            if(x>=27 && x<147 && w->list_page)return ACT_WIFI_AP_PREV;
            if(x>=154 && x<326 && (w->denied || w->scan.status!=VL_SCAN_WAIT))return ACT_WIFI_REFRESH;
            if(x>=334 && x<453 && more_rows(w))return ACT_WIFI_AP_NEXT;
        }
    }else if(v->page==NET_PASSWORD){
        if(w->length && x>=389 && x<450 && y>=118 && y<167)return ACT_WIFI_EYE;
        if(y>=201 && y<351 && x>=20 && x<460){
            unsigned row=(y-201)/50,col=(x-20)/44;
            if(row==2 && col==9)return ACT_WIFI_ERASE;
            unsigned c=mb_wifi_char(w->bank,row,col);
            if(c)return (mb_action_t)(ACT_WIFI_CHAR_0+c-32);
        }
        if(y>=355 && y<404 && x>=25 && x<455)
            return (mb_action_t)(ACT_WIFI_BANK_0+(x-25)/109);
        if(y>=412 && y<467){
            if(x>=26 && x<150)return ACT_BACK;
            if(x>=160 && x<319)return ACT_WIFI_CHAR_0; /* ASCII space */
            if(x>=331 && x<454){
                if(w->editing_name && w->name[0] && can_name(w))return ACT_WIFI_NAME_OK;
                if(w->valid_input && can_submit(w))return ACT_WIFI_JOIN;
            }
        }
    }else if(v->page==NET_JOIN && y>=391 && y<456 && x>=135 && x<345){
        return joined(v)?ACT_WIFI_DONE:ACT_BACK;
    }
    return ACT_NONE;
}
bool mb_wifi_action(mb_view_t *v,mb_wifi_keys_t *keys,mb_action_t tap,mb_wifi_effect_t *effect)
{
    *effect=WIFI_UI_NONE;
    mb_wifi_view_t *w=&v->wifi;
    bool quick_scan=v->page==CALIBRATE && tap==ACT_NET_SETUP &&
                    !v->net.saved && v->net.wifi==VL_WIFI_OFF && mb_system_can_connect(v);
    if(quick_scan || (v->page==NET_SETUP && tap==ACT_NET_SCAN)){
        if(mb_system_can_connect(v)){
            mb_wifi_clear(w,keys);
            w->scan.status=VL_SCAN_WAIT;v->page=NET_SCAN;*effect=WIFI_UI_START;
        }
        return true;
    }
    if(v->page==NET_SCAN){
        if(tap==ACT_NET_CONNECT && mb_system_can_connect(v)){
            mb_wifi_clear(w,keys);v->page=NET_SETUP;*effect=WIFI_UI_TF;
        }else if(tap==ACT_WIFI_MANUAL && can_name(w)){
            clear_input(w,keys);
            w->manual=w->editing_name=true;
            memset(w->name,0,sizeof(w->name));
            v->page=NET_PASSWORD;
        }else if(tap==ACT_BACK || tap==ACT_WIFI_OPTIONS){
            mb_wifi_clear(w,keys);v->page=tap==ACT_BACK?CALIBRATE:NET_SETUP;*effect=WIFI_UI_SCAN_CLEAR;
        }else if(tap==ACT_WIFI_REFRESH && (w->denied || w->scan.status!=VL_SCAN_WAIT)){
            mb_wifi_clear(w,keys);w->scan.status=VL_SCAN_WAIT;*effect=WIFI_UI_START;
        }else if(tap==ACT_WIFI_AP_PREV && w->list_page)w->list_page--;
        else if(tap==ACT_WIFI_AP_NEXT && more_rows(w))w->list_page++;
        else if(tap>=ACT_WIFI_AP_0 && tap<=ACT_WIFI_AP_4 && scan_ready(w)){
            unsigned i=w->list_page*MB_WIFI_PAGE_SIZE+tap-ACT_WIFI_AP_0;
            if(i<w->scan.count){
                clear_input(w,keys);w->selected=i;v->page=NET_PASSWORD;
            }
        }
        return true;
    }
    if(v->page==NET_PASSWORD){
        if(tap==ACT_BACK){
            clear_input(w,keys);
            if(w->manual && !w->editing_name)w->editing_name=true;
            else{
                w->manual=w->editing_name=false;
                memset(w->name,0,sizeof(w->name));
                v->page=NET_SCAN;
            }
            return true;
        }
        if(w->editing_name){
            size_t n=strlen(w->name);
            if(tap>=ACT_WIFI_BANK_0 && tap<=ACT_WIFI_BANK_3)w->bank=tap-ACT_WIFI_BANK_0;
            else if(tap==ACT_WIFI_ERASE && n)w->name[n-1]=0;
            else if(tap>=ACT_WIFI_CHAR_0 && tap<=ACT_WIFI_CHAR_94 && n<VL_WIFI_SSID_BYTES)
                w->name[n]=(char)(tap-ACT_WIFI_CHAR_0+32);
            else if(tap==ACT_WIFI_NAME_OK && n && can_name(w)){
                clear_input(w,keys);w->editing_name=false;
            }
            return true;
        }
        if(tap==ACT_WIFI_EYE && keys->len){
            w->reveal=!w->reveal;
            keys->hide_at=0;
        }
        else if(tap>=ACT_WIFI_BANK_0 && tap<=ACT_WIFI_BANK_3)w->bank=tap-ACT_WIFI_BANK_0;
        else if(tap==ACT_WIFI_ERASE && keys->len)keys->password[--keys->len]=0;
        else if(tap>=ACT_WIFI_CHAR_0 && tap<=ACT_WIFI_CHAR_94 && keys->len<VL_WIFI_PASS_BYTES){
            keys->password[keys->len++]=(char)(tap-ACT_WIFI_CHAR_0+32);
            keys->password[keys->len]=0;
        }else if(tap==ACT_WIFI_JOIN && can_submit(w) &&
                 vl_password_valid(keys->password)){
            /* Caller synchronously queues then erases; no plaintext leaves App Main except that queue. */
            *effect=WIFI_UI_JOIN;v->page=NET_JOIN;
        }
        w->length=keys->len;
        if(!keys->len || tap==ACT_WIFI_JOIN){w->reveal=false;keys->hide_at=0;}
        w->valid_input=vl_password_valid(keys->password);
        return true;
    }
    if(v->page==NET_JOIN){
        if((tap==ACT_WIFI_DONE || tap==ACT_BACK) && joined(v)){v->page=CALIBRATE;*effect=WIFI_UI_KEEP;}
        else if(tap==ACT_BACK){v->page=NET_SETUP;*effect=WIFI_UI_ABORT;}
        return true;
    }
    return false;
}
