#include "view.h"
#include <stdio.h>
#include <stdlib.h>
#include "glyphs.h"
#include "pictures.h"
#include "game.h"
#include "study.h"
#include "apps.h"
#include "system_setup.h"
#include "wifi_touch.h"
#include "mb_tv.h"
#include "role.h"
#include <string.h>
#include "zlib.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#define RGB(c) (uint16_t)((((c)>>19)&31)<<11 | (((c)>>10)&63)<<5 | (((c)>>3)&31))
#define INK RGB(0x071326)
#define DARK RGB(0x12243D)
#define BLUE RGB(0x223D5C)
#define SOFT RGB(0xBDD0E7)
#define LIGHT RGB(0xF5F8FF)
#define HONEY RGB(0xFFD189)
#define MINT RGB(0x78EBD1)
#define SUNSET RGB(0xFF9A83)
#define WHITE RGB(0xFFFFFF)
typedef struct { uint16_t *p; const uint8_t *art; bool failed; const uint8_t *court; bool warm_ui; } painter;
/* Translate UI strokes and surfaces before blending. Keep photo, QR and
 * projection pixels untouched. Bespoke courtyard screens own their palette. */
static uint16_t warm_ink(uint16_t c)
{
    switch(c){
    case SOFT:return RGB(0x614C40);
    case MINT:return RGB(0x005B54);
    case HONEY:return RGB(0x89410A);
    case SUNSET:return RGB(0x942B23);
    case LIGHT:case WHITE:case INK:return RGB(0x30221E);
    default:return ((c>>5)&63)>33?RGB(0x45352A):c;
    }
}
static uint16_t warm_fill(uint16_t c)
{
    switch(c){
    case INK:return RGB(0xFAF0DF);
    case DARK:return RGB(0xFFF8EB);
    case BLUE:return RGB(0xEBD6BD);
    case RGB(0x51273E):case RGB(0xC32949):case RGB(0xD83A52):return RGB(0xFFCCB9);
    case RGB(0x142552):case RGB(0x344279):case RGB(0x39325F):
    case RGB(0x403467):case RGB(0x194C58):return RGB(0xE9D6BE);
    case LIGHT:case SOFT:return warm_ink(c);
    default:return c;
    }
}
static void glass(painter *,int,int,int,int,int,uint16_t);

/* The UI task consumes one sprite at a time. Labels stay in flash. Reuse
 * one tile and one inflate state, even across an entire page of thumbnails. */
static const uint8_t *sprite_pixels(painter *d,mb_sprite_t sp)
{
    static z_stream stream;
#ifdef ESP_PLATFORM
    static uint8_t *tile;
#else
    static uint8_t tile[MB_TILE_BYTES];
#endif
    size_t off=sp.offset, bytes=((size_t)sp.w*sp.h+3)/4;
    if(off>=MB_UI_OFFSET && off<MB_STUDY_ATLAS_OFFSET){
        if(bytes>MB_STUDY_ATLAS_OFFSET-off)goto fail;
        return d->art+off;
    }
    size_t end=off<MB_UI_OFFSET?MB_UI_OFFSET:MB_ATLAS_BYTES;
    if(off>end-2 || !bytes || bytes>MB_TILE_BYTES)goto fail;
    unsigned len=d->art[off] | ((unsigned)d->art[off+1]<<8);
    if(!len || len>end-off-2)goto fail;
#ifdef ESP_PLATFORM
    if(!tile)tile=heap_caps_malloc(MB_TILE_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!tile)goto fail;
#endif
    if(!stream.state){
        if(inflateInit(&stream)!=Z_OK)goto fail;
    }else if(inflateReset(&stream)!=Z_OK)goto fail;
    stream.next_in=(Bytef *)(d->art+off+2);
    stream.avail_in=len;
    stream.next_out=tile;
    stream.avail_out=bytes;
    if(inflate(&stream,Z_FINISH)==Z_STREAM_END && !stream.avail_in && !stream.avail_out)
        return tile;
fail:
    d->failed=true;
    return NULL;
}
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static int clamp(int n,int lo,int hi){return min(hi,max(lo,n));}
static void row(painter *d,int x,int y,int w,uint16_t c)
{
    if(y<0 || y>=MB_H) return;
    int end=min(x+w,MB_W);
    for (int i=max(x,0);i<end;i++) d->p[y*MB_W+i]=c;
}
static void disk(painter *d,int cx,int cy,int r,uint16_t c)
{
    if(d->warm_ui)c=r<=5?warm_ink(c):warm_fill(c);
    int t=r;
    for(int y=0;y<=r;y++) {
        while(t>0 && (t*t+y*y)>r*r) --t;
        row(d,cx-t,cy+y,2*t+1,c);
        if(y) row(d,cx-t,cy-y,2*t+1,c);
    }
}
static void box(painter *d,int x,int y,int w,int h,int r,uint16_t c)
{
    if(d->warm_ui){
        if(c==DARK && w>=90 && h>=40 && r>=8 && x>=0 && y>=0 && x+w<=476 && y+h<=473){
            glass(d,x+w/2,y+h/2,w,h,r,RGB(0xFFF8EB));return;
        }
        c=warm_fill(c);
    }
    for(int i=0;i<h;i++){
        int t=0;
        int dy=r-min(i,h-1-i);
        if (dy>0) while (t<r && (r-t)*(r-t)+dy*dy>r*r) t++;
        row(d,x+t,y+i,w-t*2,c);
    }
}
static void star(painter *d,int x,int y,int r,uint16_t c)
{
    for(int b=-r;b<=r;b++) {
        int q=r-(b<0?-b:b); q=q*q/(2*r);
        row(d,x-q,y+b,2*q+1,c);
    }
}
static uint16_t mix(uint16_t a,uint16_t b,unsigned n)
{
    unsigned r=((a>>11)*(3-n)+(b>>11)*n+1)/3;
    unsigned g=(((a>>5)&63)*(3-n)+((b>>5)&63)*n+1)/3;
    unsigned bl=((a&31)*(3-n)+(b&31)*n+1)/3;
    return (uint16_t)((r<<11)|(g<<5)|bl);
}
static inline unsigned alpha(const uint8_t *data,unsigned i)
{
    return (data[i>>2]>>((i&3)*2))&3;
}
static void label(painter *d,unsigned id,int x,int y,uint16_t color)
{
    if(d->warm_ui)color=warm_ink(color);
    if(id>=MB_COUNT) return;
    mb_sprite_t s=mb_sprites[id];
    const uint8_t *src=sprite_pixels(d,s);
    if(!src)return;
    x-=s.w/2; y-=s.h/2;
    for(int j=0;j<s.h;j++) for(int i=0;i<s.w;i++) {
        if((unsigned)(x+i)>=MB_W || (unsigned)(y+j)>=MB_H) continue;
        unsigned n=alpha(src,j*s.w+i);
        if (n) {
            uint16_t *p=&d->p[(y+j)*MB_W+x+i];
            *p=(n==3)?color:mix(*p,color,n);
        }
    }
}
static void number(painter *d,unsigned n,int x,int y,uint16_t color)
{
    if(n>9) label(d,MB_NUM_0+(n/10)%10,x-7,y,color);
    label(d,MB_NUM_0+(n%10),n>9?x+7:x,y,color);
}
/* Quarter-pixel edge samples for UI surfaces only. Keep the optical
 * renderers and the game primitives on their exact pixel paths. */
static void panel(painter *d,int x,int y,int w,int h,int r,uint16_t color)
{
    if(d->warm_ui)color=warm_fill(color);
    r=min(r,min(w,h)/2);
    if(r<2 || x<0 || y<0 || x+w>480 || y+h>480){box(d,x,y,w,h,r,color);return;}
    for(int j=r;j<h-r;j++)row(d,x,y+j,w,color);
    int edge=r;
    for(int j=0;j<r;j++){
        int a=4*(r-j)-2;
        while(edge>0 && a*a+16*(r-edge+1)*(r-edge+1)<=16*r*r)edge--;
        int left=max(0,edge-2);
        for(int k=left;k<edge;k++){
            int n=0,b=4*(r-k)-2;
            for(int u=-1;u<=1;u+=2)for(int v=-1;v<=1;v+=2)
                n+=(a+u)*(a+u)+(b+v)*(b+v)<=16*r*r;
            if(!n)continue;
            for(int iy=0;iy<2;iy++)for(int ix=0;ix<2;ix++){
                uint16_t *p=d->p+(y+(iy?h-1-j:j))*480+x+(ix?w-1-k:k);
                *p=n==4?color:mix(*p,color,n==3?2:1);
            }
        }
        row(d,x+edge,y+j,w-2*edge,color);
        row(d,x+edge,y+h-1-j,w-2*edge,color);
    }
}
#include "courtyard.inc"
static void btn(painter *d,int x,int y,int w,int h,unsigned id,uint16_t fill,uint16_t text)
{
    if(d->court){
        uint16_t tone=fill==MINT?RGB(0x79DFCB):fill==HONEY?RGB(0xFFCF84):
            fill==SUNSET || fill==RGB(0xC32949) || fill==RGB(0xD83A52)?RGB(0xFFB79D):IVORY;
        if(x-w/2<0 || y-h/2<0 || x-w/2+w>476 || y-h/2+h>473)
            panel(d,x-w/2,y-h/2,w,h,min(22,h/2),tone);
        else glass(d,x,y,w,h,min(26,h/2),tone);
        label(d,id,x,y,text==SOFT?WALNUT:COCOA);return;
    }
    panel(d,x-w/2,y-h/2,w,h,min(22,h*3/8),fill);
    label(d,id,x,y,text);
}
mb_settings_t mb_defaults(void)
{
    return (mb_settings_t){.span=340,.dx=0,.dy=0,.rotation=0,.mirror=1,.volume=50,.brightness=50,.pictures=1,.continuous=1,.auto_listen=1};
}
void mb_limit(mb_settings_t *s)
{
    s->span=clamp(s->span,180,460);
    int off=(480-s->span)/2;
    s->dx=clamp(s->dx,-off,off);
    s->dy=clamp(s->dy,-off,off);
    s->rotation&=3; s->mirror=!!s->mirror;
    s->volume=min(s->volume,MB_VOLUME_MAX);
    s->brightness=clamp(s->brightness,MB_BRIGHT_MIN,MB_BRIGHT_MAX);
    s->pictures=!!s->pictures; s->continuous=(s->continuous==1);
    s->auto_listen=(s->auto_listen==1);s->reserved=0;
}
void mb_adjust(mb_settings_t *s,mb_action_t a)
{
    switch(a){
    case ACT_UP: s->dy-=10; break;
    case ACT_DOWN: s->dy+=10; break;
    case ACT_LEFT: s->dx-=10; break;
    case ACT_RIGHT: s->dx+=10; break;
    case ACT_CENTER:s->dx=s->dy=0;break;
    case ACT_ROTATE:s->rotation=(s->rotation+1)&3;break;
    case ACT_PICTURES:s->pictures=!s->pictures;break;
    case ACT_MIRROR:s->mirror=!s->mirror;break;
    case ACT_MORE:s->span+=20;break;
    case ACT_LESS:s->span-=20;break;
    case ACT_VOL_DN:s->volume=max(0,s->volume-MB_LEVEL_STEP);break;
    case ACT_VOL_UP:s->volume=min(MB_VOLUME_MAX,s->volume+MB_LEVEL_STEP);break;
    case ACT_MUTE:s->volume=s->volume?0:15;break;
    case ACT_LIGHT_DN:s->brightness=max(MB_BRIGHT_MIN,s->brightness-MB_LEVEL_STEP);break;
    case ACT_LIGHT_UP:s->brightness=min(MB_BRIGHT_MAX,s->brightness+MB_LEVEL_STEP);break;
    default:break;
    }
    mb_limit(s);
}
int mb_index(const char *g)
{
    if(g) for(int i=0;i<MB_DECK;i++) if(!strcmp(mb_hanzi[i],g)) return i;
    return -1;
}
_Static_assert(MB_SLOTS==12 && MB_SLOTS*MB_GROUPS==MB_DECK && MB_DECK<=255,"Invalid chooser map");
int mb_card_step(unsigned card,bool next)
{
    if(card>=MB_DECK)return -1;
    return mb_order[(mb_slot[card]+(next?1:MB_DECK-1))%MB_DECK];
}
// Keep the v1 card IDs stable for voice and the optional local bridge. Navigation
// instead follows the themed order, and moves through the entire deck cyclically.
bool mb_navigate(mb_view_t *v,mb_action_t a,int *selection)
{
    *selection=-1;
    if(v->card>=MB_DECK) return false;
    if(a==ACT_NEXT || a==ACT_PREVIOUS){
        *selection=mb_card_step(v->card,a==ACT_NEXT);
        return true;
    }
    if(a==ACT_CHOOSE) {
        v->group=mb_slot[v->card]/MB_SLOTS;
        v->page=CHOOSER;
        return true;
    }
    if(v->page!=CHOOSER || v->group>=MB_GROUPS) return false;
    if(a==ACT_GROUP_PREV || a==ACT_GROUP_NEXT){
        v->group=(v->group+((a==ACT_GROUP_NEXT)?1:MB_GROUPS-1))%MB_GROUPS;
        return true;
    }
    if(a>=ACT_SLOT_0 && a<=ACT_SLOT_11) {
        *selection=mb_order[v->group*MB_SLOTS+(a-ACT_SLOT_0)];
        v->page=HOME;
        return true;
    }
    return false;
}
/* Map source pixels into the selected centered aperture with a quarter-turn
 * applied BEFORE the optical horizontal flip. Absolute positions stay bounded.
 * No work buffer or third-party image transformation is required. */
static void prism(painter *d, int card, mb_settings_t s, int cx,int cy,int extent)
{
    mb_limit(&s);
    int span=s.span*extent/480;
    int x0=cx+s.dx*extent/480-span/2;
    int y0=cy+s.dy*extent/480-span/2;
    mb_sprite_t sp=mb_sprites[MB_HAN_0+card];
    const uint8_t *data=sprite_pixels(d,sp);
    if(!data)return;
    const uint16_t lut[]={0,mix(0,LIGHT,1),mix(0,LIGHT,2),LIGHT};
    unsigned map[MB_W];
    for(int k=0;k<span;k++) map[k]=(unsigned)((2*k+1)*sp.w/(span*2));
    for(int y=0;y<span;y++){
        uint16_t *line=&d->p[(y0+y)*MB_W+x0];
        for(int x=0;x<span;x++) {
            int a=s.mirror?span-1-x:x, b=y, z=span-1;
            int u=a,v=b;
            if(s.rotation==1){u=b;v=z-a;}
            if(s.rotation==2){u=z-a;v=z-b;}
            if(s.rotation==3){u=z-b;v=a;}
            line[x]=lut[alpha(data,map[v]*sp.w+map[u])];
        }
    }
}
/* Desktop identity and navigation are drawn in apps_view.inc. */
static void scaled(painter *d,mb_sprite_t sp,int cx,int cy,int size,uint16_t bg,uint16_t fg)
{
    const uint8_t *src=sprite_pixels(d,sp);
    if(!src)return;
    if(d->warm_ui){bg=warm_fill(bg);fg=warm_ink(fg);}
    const uint16_t lut[]={bg,mix(bg,fg,1),mix(bg,fg,2),fg};
    int left=cx-size/2,top=cy-size/2;
    if(left<0 || top<0 || left+size>MB_W || top+size>MB_H) return;
    for(int j=0;j<size;j++) {
        int base=((2*j+1)*sp.h/(2*size))*sp.w;
        for(int i=0;i<size;i++){
            unsigned n=alpha(src,base+(2*i+1)*sp.w/(2*size));
            if(n) d->p[(top+j)*MB_W+left+i]=lut[n];
        }
    }
}
static void glyph(painter *d,unsigned index,int cx,int cy,int size,uint16_t bg,uint16_t fg)
{
    scaled(d,mb_sprites[MB_HAN_0+index],cx,cy,size,bg,fg);
}
static void dots(painter *d,int group,int x,int y,int step)
{
    for(int i=0;i<MB_GROUPS;i++)
        disk(d,x+i*step,y,i==group?4:2,i==group?MINT:BLUE);
}
static void chooser(painter *d,const mb_view_t *v)
{
    btn(d,80,42,94,44,MB_BACK,BLUE,LIGHT);
    label(d,MB_THEME_0+v->group,240,42,LIGHT);
    number(d,v->group+1,215,385,MINT);
    disk(d,235,385,2,SOFT);number(d,MB_GROUPS,256,385,SOFT);
    for(int i=0;i<MB_SLOTS;i++){
        int id=mb_order[v->group*MB_SLOTS+i];
        int x=84+(i%4)*104,y=126+(i/4)*100;
        bool current=id==v->card;
        uint16_t fill=current?MINT:DARK;
        box(d,x-47,y-45,94,90,20,fill);
        glyph(d,id,x,y,75,fill,current?INK:LIGHT);
    }
    btn(d,89,426,114,62,MB_PREV_GROUP,BLUE,LIGHT);
    dots(d,v->group,177,426,14);
    btn(d,391,426,114,62,MB_NEXT_GROUP,HONEY,INK);
}
/* Original MoonBud face, entirely local. These shapes paint the card panel
 * only while no lesson is being presented. No generated or downloaded images. */
static void smile(painter *d,int cx,int y,int radius,int lift,int width,uint16_t c)
{
    for(int i=-radius;i<=radius;i++)
        disk(d,cx+i,y-i*i*lift/(radius*radius),width,c);
}
static void mini_robot(painter *d)
{
    box(d,159,38,37,10,4,MINT);
    box(d,163,31,29,23,8,MINT);
    box(d,166,34,23,17,6,INK);
    box(d,171,38,3,8,1,LIGHT);
    box(d,181,38,3,8,1,LIGHT);
    box(d,176,27,3,6,1,MINT);
    disk(d,177,26,3,HONEY);
}
static void robot(painter *d,const mb_view_t *v)
{
    bool hear=v->face==FACE_LISTEN,think=v->face==FACE_THINK;
    bool speak=v->face==FACE_SPEAK,blink=v->face==FACE_IDLE && v->pose;
    int cx=hear?221:think?225:240;
    uint16_t accent=hear?SUNSET:think?HONEY:MINT;
    // Crescent antenna, speaker pods and the pale enamel bezel.
    box(d,cx-4,118,8,38,4,SOFT);
    disk(d,cx,115,18,HONEY);disk(d,cx+7,109,15,DARK);
    star(d,cx+14,107,8,MINT);
    for(int side=-1;side<=1;side+=2){
        int x=cx+side*134;
        if(hear && side>0)disk(d,x,224,36,RGB(0x683E52));
        box(d,x-17,189,35,74,16,hear && side>0?SUNSET:SOFT);
        box(d,x-6,208,12,35,6,BLUE);
    }
    box(d,cx-135,143,270,178,62,SOFT);
    box(d,cx-135,138,270,175,62,LIGHT);
    box(d,cx-120,152,240,146,50,BLUE);
    box(d,cx-120,157,240,141,48,INK);
    // Looking towards sound, looking up for an idea, or smiling as we speak.
    for(int side=-1;side<=1;side+=2) {
        int x=cx+side*57;
        if(blink) {
            smile(d,x,215,18,4,4,MINT);
        }else if(speak) {
            smile(d,x,201,17,-13,5,MINT);
        }else{
            int shift=hear?8:think?10:0;
            int y=think?200:hear?216:214;
            int h=hear?26:think?17:21;
            if(hear)box(d,x-6,180,29,5,2,SUNSET);
            if(think && side>0)box(d,x-5,174,31,5,2,HONEY);
            box(d,x+shift-13,y-h,27,2*h,13,think?HONEY:MINT);
            disk(d,x+shift-3,y-h+9,4,WHITE);
        }
        box(d,x+side*16-12,244,24,9,4,RGB(0xF98599));
    }
    if(speak && v->pose){
        int h=v->pose==3?34:v->pose==2?23:13;
        int w=v->pose==3?49:v->pose==2?55:48;
        box(d,cx-w/2,238,w,h,h/2,SUNSET);
        if(h>15)box(d,cx-11,238+h-10,23,7,3,RGB(0xFFD0BE));
    }else if(think){
        box(d,cx+2,248,29,7,3,HONEY);
    }else if(hear){
        disk(d,cx+8,252,10,LIGHT);disk(d,cx+8,252,5,INK);
    }else smile(d,cx,256,22,12,4,MINT);
    if(hear) {
        for(int i=0;i<3;i++){
            int h=i==1?30:17;
            if(v->pose)h=i==1?17:26;
            box(d,394+i*12,225-h,7,2*h,3,SUNSET);
        }
        star(d,64,149,10,HONEY);
    }else if(think){
        disk(d,315,156,4,HONEY);disk(d,326,146,6,HONEY);
        box(d,327,94,96,49,22,BLUE);
        for(unsigned i=0;i<3;i++)
            disk(d,351+i*24,118,v->pose==i?8:5,v->pose==i?HONEY:SOFT);
        star(d,73,138,12,MINT);
    }else{
        star(d,72,151,14,HONEY);star(d,93,127,7,MINT);
        star(d,400,288,14,accent);star(d,415,257,7,HONEY);
    }
    label(d,MB_FACE_TIP,240,348,SOFT);
}
static void card_panel(painter *d,unsigned id,bool pictures)
{
    (void)pictures;
    glyph(d,id,240,249,250,DARK,LIGHT);
    label(d,MB_PIN_0+id,240,108,HONEY);
}
#include "role_view.inc"
#include "mask_view.inc"

static void home(painter *d,const mb_view_t *v)
{
    static const unsigned stati[]={MB_READY,MB_LISTEN,MB_THINK,MB_READING,MB_LOCAL,MB_ERROR,MB_CHAT_CONNECTING};
    unsigned state=v->io_error?MB_NOAUDIO:stati[v->status];
    if(!v->io_error && v->status==ST_READY && v->online) state=MB_XIAOZHI;
    uint16_t beacon=(state==MB_ERROR || state==MB_LISTEN)?SUNSET:MINT;
    if(!v->io_error && v->face==FACE_SPEAK)state=MB_TALKING;
    if(!v->io_error && (v->status==ST_READY || v->status==ST_OFFLINE)){
        box(d,146,16,188,52,26,DARK);
        mini_robot(d);
        label(d,state,259,42,beacon);
    }else{
        if(!v->io_error)disk(d,187,42,5,beacon);
        label(d,state,243,42,beacon);
    }
    btn(d,399,42,104,49,MB_CHOOSE,BLUE,LIGHT);
    box(d,30,81,420,294,36,DARK);
    if(v->face==FACE_NONE)dots(d,mb_slot[v->card]/MB_SLOTS,159,385,18);
    if(v->face!=FACE_NONE)robot(d,v);
    else card_panel(d,v->card,v->pref.pictures);
    btn(d,90,426,118,62,v->role.enabled?MB_ROLE_RETURN:MB_PREV_CARD,BLUE,LIGHT);
    btn(d,240,425,148,68,v->online?MB_TALK:MB_REPLAY,
        v->status==ST_LISTENING?SUNSET:MINT,INK);
    btn(d,400,426,118,62,MB_NEXT,HONEY,INK);
}
static void plus(painter *d,int x,int y,bool positive)
{
    disk(d,x,y,21,BLUE);
    box(d,x-9,y-2,18,4,1,LIGHT);
    if (positive) box(d,x-2,y-9,4,18,1,LIGHT);
}
static void level_value(painter *d,int value,int x,int y,uint16_t accent)
{
    int n=value==100?3:value>=10?2:1;
    int start=x-7*(n-1)-12;
    if(n==3)label(d,MB_NUM_0+1,start,y,accent);
    number(d,value,start+(n==3?21:n==2?7:0),y,accent);
    int mark=x+7*n;
    disk(d,mark-5,y-6,3,accent);disk(d,mark+5,y+6,3,accent);
    for(int i=-8;i<=8;i++)disk(d,mark-i*3/4,y+i,1,accent);
}
static void percent(painter *d,int value,int x,int y){level_value(d,value,x,y,MINT);}
/* Composited last, outside the touch map. Stay between the navigation keys. */
void mb_volume_overlay(uint16_t *pixels,const uint8_t *art,const mb_view_t *v)
{
    if(!v->volume_until)return;
    painter p={.p=pixels,.art=art};
    int value=min(100,v->pref.volume);
    uint16_t ink=v->courtyard?COCOA:WHITE;
    uint16_t accent=value?(v->courtyard?JADE:MINT):(v->courtyard?BRICK:SUNSET);
    uint16_t track=v->courtyard?RGB(0xD7C3AA):RGB(0x41546B);
    panel(&p,134,16,204,52,26,v->courtyard?RGB(0xC3A587):RGB(0x576C86));
    panel(&p,135,17,202,50,25,v->courtyard?IVORY:RGB(0x0E1C31));
    box(&p,147,38,6,9,1,accent);
    for(int i=0;i<7;i++)row(&p,152+i,39-i,1,accent);
    for(int i=-9;i<=9;i++)row(&p,152+max(0,abs(i)-3),42+i,7-max(0,abs(i)-3),accent);
    if(!value){
        for(int i=-3;i<=3;i++){
            disk(&p,166+i,42+i,1,accent);disk(&p,166+i,42-i,1,accent);
        }
    }else{
        for(int i=-4;i<=4;i++)disk(&p,164-i*i/6,42+i,1,accent);
        if(value>=50)for(int i=-7;i<=7;i++)disk(&p,169-i*i/10,42+i,1,accent);
    }
    panel(&p,178,37,82,10,5,track);
    if(value){
        int w=max(5,(82*value+50)/100);
        panel(&p,178,37,w,10,min(5,w/2),accent);
    }
    level_value(&p,value,297,42,ink);
}
static void scale(painter *d,unsigned id,int y,int value)
{
    label(d,id,74,y,SOFT);plus(d,155,y,false);plus(d,398,y,true);
    percent(d,value,272,y);
}
static void player(painter *d,const mb_view_t *v)
{
    btn(d,80,42,94,44,MB_BACK,BLUE,LIGHT); label(d,MB_SONGS,240,42,LIGHT);
    btn(d,NE_ENTRY_X,NE_ENTRY_Y,NE_ENTRY_W,NE_ENTRY_H,MB_NE_OPEN,RGB(0xC32949),WHITE);
    number(d,v->track+1,63,273,MINT);
    disk(d,87,273,2,SOFT);number(d,v->total,111,273,SOFT);
    /* Leave a clear gap between the record and the cloud shortcut. */
    panel(d,145,80,174,174,87,RGB(0x3C5774));
    panel(d,147,82,170,170,85,RGB(0x111E32));
    for(int r=77;r>=39;r-=6){
        disk(d,232,167,r,RGB(0x29405B));
        disk(d,232,167,r-1,RGB(0x111E32));
    }
    panel(d,196,131,72,72,36,v->playing?MINT:HONEY);
    disk(d,232,167,8,INK);
    for(int i=0;i<7;i++){
        int h=v->playing?10+(i*17)%37:7;
        panel(d,54+i*9,166-h/2,5,h,2,i==3?HONEY:MINT);
    }
    star(d,372,200,15,HONEY);star(d,397,180,7,MINT);
    unsigned title=v->io_error?MB_NOAUDIO:v->bad_track?MB_UNSUPPORTED:v->track?MB_SD:MB_BUILTIN;
    label(d,title,240,278,v->io_error||v->bad_track?SUNSET:LIGHT);
    scale(d,MB_VOL,340,v->pref.volume);
    btn(d,89,426,108,62,MB_PREV_TRACK,BLUE,LIGHT);
    btn(d,238,425,158,68,v->playing?MB_PAUSE:MB_PLAY,MINT,INK);
    btn(d,391,426,112,62,MB_NEXT_TRACK,BLUE,LIGHT);
}
static void arrow(painter *d,int x,int y,int dx,int dy)
{
    disk(d,x,y,22,BLUE);
    for(int i=-8;i<=8;i++) {
        disk(d,x+dx*i,y+dy*i,1,LIGHT);
        if(i>=0)for(int j=-1;j<=1;j+=2)
            disk(d,x+dx*(8-i)+j*dy*i,y+dy*(8-i)+j*dx*i,1,LIGHT);
    }
}
static void setting_step(painter *d,int x,int y,bool up,bool enabled)
{
    if(d->court)glass(d,x,y,50,50,25,IVORY);
    else panel(d,x-38,y-28,76,56,18,enabled?BLUE:RGB(0x192F47));
    uint16_t c=d->court?(enabled?COCOA:RGB(0xBDA694)):enabled?LIGHT:RGB(0x8298B1);
    panel(d,x-10,y-2,20,4,2,c);
    if(up)panel(d,x-2,y-10,4,20,2,c);
}
static void setting_level(painter *d,unsigned id,int y,int value,int floor,int ceiling)
{
    uint16_t accent=id==MB_VOL?MINT:HONEY;
    if(d->court)glass(d,240,y,420,76,26,IVORY);
    else panel(d,30,y-38,420,76,21,DARK);
    label(d,id,187,y-10,d->court?COCOA:LIGHT);
    level_value(d,value,294,y-10,d->court?COCOA:accent);
    setting_step(d,86,y,false,value>floor);
    setting_step(d,394,y,true,value<ceiling);
    if(d->court){
        panel(d,133,y+8,214,16,8,WHITE);
        panel(d,134,y+9,212,14,7,RGB(0xCAB7A6));
        if(value){
            int w=max(5,212*value/100);
            panel(d,134,y+9,w,14,7,id==MB_VOL?RGB(0x168E81):RGB(0xDA810F));
            panel(d,135,y+10,w-2,8,4,id==MB_VOL?RGB(0x63D9BE):RGB(0xFFBF3F));
        }
    }else{
        panel(d,147,y+12,186,9,4,BLUE);
        if(value>0)panel(d,147,y+12,max(4,186*value/100),9,4,accent);
    }
}
static void update_entry(painter *d);
static void version_corner(painter *d);
static void settings(painter *d,const mb_view_t *v)
{
    update_entry(d);
    bool muted=!v->pref.volume;
    btn(d,397,42,111,49,muted?MB_UNMUTE:MB_MUTE,muted?HONEY:BLUE,muted?INK:LIGHT);
    for(int row=0;row<2;row++){
        int y=105+66*row;
        if(d->court)glass(d,240,y,420,58,24,IVORY);
        else panel(d,30,y-29,420,58,18,DARK);
        panel(d,46,y-19,38,38,12,row?RGB(0x244D50):BLUE);
        if(row){
            panel(d,53,y-8,24,17,6,MINT);
            panel(d,56,y-5,18,10,4,INK);
            disk(d,61,y,2,MINT);disk(d,69,y,2,MINT);
            disk(d,65,y-11,2,HONEY);
        }else{
            for(int r=8;r<=14;r+=6)for(int k=-r*3/4;k<=r*3/4;k++)
                disk(d,65+k,y+7-r+k*k/(2*r),1,LIGHT);
            disk(d,65,y+7,2,LIGHT);
        }
        label(d,row?MB_XZ_TITLE:MB_NET_TITLE,132,y,d->court?COCOA:LIGHT);
        bool ready=row?v->net.host==VL_HOST_ENDPOINT:v->net.wifi==VL_WIFI_UP;
        unsigned state=row?MB_HOST_STATE_0+v->net.host:MB_NET_STATE_0+v->net.wifi;
        label(d,state,294,y,d->court?(ready?JADE:WALNUT):ready?MINT:SOFT);
        for(int i=-7;i<=7;i++)disk(d,421-abs(i),y+i,1,d->court?COCOA:SOFT);
    }
    setting_level(d,MB_VOL,244,v->pref.volume,0,MB_VOLUME_MAX);
    setting_level(d,MB_SCREEN_BRIGHT,329,v->pref.brightness,MB_BRIGHT_MIN,MB_BRIGHT_MAX);
    if(v->prefs_error)label(d,MB_NOSAVE,240,458,d->court?BRICK:SUNSET);
    else version_corner(d);
    btn(d,138,412,212,60,MB_PRISM_SETUP,BLUE,LIGHT);
    btn(d,354,412,190,60,v->courtyard?MB_THEME_NIGHT:MB_THEME_WARM,BLUE,LIGHT);
}
static void prism_setup(painter *d,const mb_view_t *v)
{
    btn(d,80,42,94,44,MB_BACK,BLUE,LIGHT);
    label(d,MB_PRISM_SETUP,240,42,LIGHT);
    if(v->prefs_error)label(d,MB_NOSAVE,392,146,SUNSET);
    label(d,MB_PRISM_GUIDE,240,108,SOFT);
    box(d,37,191,155,155,15,0);
    prism(d,v->card,v->pref,114,268,150);
    btn(d,254,214,94,43,MB_ROT,BLUE,LIGHT);
    btn(d,368,214,105,43,v->pref.mirror?MB_MIRRORED:MB_NORMAL,v->pref.mirror?HONEY:BLUE,v->pref.mirror?INK:LIGHT);
    plus(d,232,269,false);label(d,MB_SIZE,313,269,SOFT);plus(d,395,269,true);
    arrow(d,223,326,-1,0);arrow(d,274,326,0,-1);
    arrow(d,325,326,0,1);arrow(d,376,326,1,0);
    btn(d,240,397,270,60,MB_ENTER,MINT,INK);
    label(d,MB_PRISM_EXIT,240,451,SOFT);
}
static void bookmark_icon(painter *d,int x,int y)
{
    box(d,x-23,y-34,46,64,7,HONEY);
    // Small ribbon cutout, not a status or warning symbol.
    for(int i=0;i<18;i++)row(d,x-1-i,y+11+i,2*i+3,DARK);
    star(d,x,y-12,14,INK);
}
#include "study_view.inc"
#include "pet_view.inc"
#include "mb_tv_view.inc"
static void mini_draw(painter *d,const mb_view_t *v);
static void ep_lock_label(painter *d,uint16_t ink);
#include "status_view.inc"
#include "media_catalog.h"
#if !defined(MB_COMMUNITY) && __has_include("podcast_art.inc")
#include "podcast_art.inc"
#define POD_COVERS 1
#endif
#include "apps_view.inc"
#include "aquarium_view.inc"
#include "system_view.inc"
#include "wifi_touch_view.inc"
#include "ne_view.inc"
#include "update_view.inc"
#include "listen_view.inc"
#include "mini_view.inc"
#include "media_view.inc"
#include "jump_view.inc"
#include "arcade_view.inc"
#include "chat_caption_view.inc"

bool mb_draw(uint16_t *pixels,const uint8_t *art,size_t size,const mb_view_t *v)
{
    if(!pixels || !art || size<MB_ATLAS_BYTES || !v || v->card>=MB_DECK ||
       (unsigned)v->status>ST_CONNECTING || (unsigned)v->page>PODCAST ||
       (mb_wifi_page(v->page) && !mb_wifi_valid(&v->wifi)) ||
       (v->page==NETEASE && !ne_valid(&v->ne)) ||
       ((v->page==RADIO || v->page==PODCAST) && (v->ne.source>=(v->page==RADIO?MEDIA_CHANNELS:XM_TOTAL) || v->ne.count>NE_ROWS)) ||
       (v->page==LIVE_TV && !mb_tv_valid(&v->tv)) ||
       ((v->page==CALIBRATE || mb_system_page(v->page)) && (v->net.wifi>VL_WIFI_STOP_FAILED || v->net.host>VL_HOST_BIND_FAILED)) || (unsigned)v->face>FACE_SPEAK ||
       (v->role.enabled && (v->role.selected>=MB_ROLE_COUNT || v->role.motion>ROLE_CHEER || v->role.mask_pose>=MASK_COUNT)) ||
       (v->page==ROLE_PICKER && v->role.selected>=MB_ROLE_COUNT) ||
       (v->page==PRISM && v->prism_card>=MB_DECK) ||
       (mb_pinyin_page(v->page) && !mb_pinyin_valid(v)) ||
       (mb_study_page(v->page) && !mb_study_valid(&v->study)) ||
       (v->page==CHOOSER && v->group>=MB_GROUPS) ||
       (v->page==PLAYROOM && v->jump.phase>JUMP_OVER)) return false;
    painter d={.p=pixels,.art=art};
    bool shade=v->shade && mb_shade_allowed(v);
    bool song=v->page==NETEASE && ne_song_page(&v->ne);
    bool episode=v->page==NETEASE && ne_episode_page(&v->ne);
    bool projection=v->page==PRISM || v->page==AQ_PRISM || (song && v->ne.prism);
    if(v->courtyard && (shade || !projection)){
        d.court=court_atlas();
        if(d.court){
            courtyard(&d);
            if(shade){shade_screen(&d,v);return !d.failed;}
            d.warm_ui=v->page!=CALIBRATE && v->page!=DESKTOP && !song && !episode &&
                !(mb_mask_visible(v) && !v->binding[0] && !v->chat_popup);
        }
    }
    if(v->page==CALIBRATE && v->update.state!=UP_CLOSED){update_draw(&d,&v->update);return !d.failed;}
    if(v->mini.locked){listen_draw(&d,v);return !d.failed;}
    if(v->page==HOME && v->chat_popup && !v->binding[0]){
        if(v->popup_card>=MB_DECK)return false;
        if(!d.court)for(int i=0;i<MB_W*MB_H;i++)pixels[i]=INK;
        btn(&d,79,42,104,50,MB_BACK,BLUE,LIGHT);
        label(&d,MB_CHAT_POPUP,240,42,LIGHT);
        box(&d,30,85,420,291,36,DARK);
        card_panel(&d,v->popup_card,v->pref.pictures);
        btn(&d,240,426,154,61,MB_CHAT_CLOSE,MINT,INK);
        return !d.failed;
    }
    if(mb_mask_visible(v)){
        if(!d.court)memset(pixels,0,MB_W*MB_H*2);
        mask_facial(&d,&v->role,v->status==ST_LISTENING && !v->role.preparing);
        pet_overlay(&d,v);
        if(v->online && !v->caption_visible && (v->status==ST_THINKING || v->status==ST_SPEAKING))
            lyric_row(&d,"轻点脸部打断",240,367,246,18,1,d.court?WALNUT:SOFT,NULL);
        return !d.failed;
    }
    if(v->page==AQ_PRISM){
        memset(pixels,0,MB_W*MB_H*2);
        aqua_scene(&d,v,true,0,0,480);
        return !d.failed;
    }
    if(v->binding[0] && (v->page==HOME || v->page==XZ_SETUP)){
        size_t n=0;
        while (n<12 && v->binding[n]>='0' && v->binding[n]<='9') n++;
        if(n>=4 && v->binding[n]==0){
            if(!d.court)for(int i=0;i<MB_W*MB_H;i++) pixels[i]=INK;
            btn(&d,79,42,104,50,MB_DESK,BLUE,LIGHT);
            btn(&d,240,142,156,55,MB_XIAOZHI,MINT,INK);
            box(&d,31,190,418,100,32,DARK);
            for(size_t i=0;i<n;i++) {
                int cx=240+((int)i*2+1-(int)n)*16;
                box(&d,cx-14,215,28,50,10,BLUE);
                label(&d,MB_NUM_0+v->binding[i]-'0',cx,240,HONEY);
            }
            label(&d,v->page==XZ_SETUP?MB_NET_PORTAL:MB_PAIR,240,337,SOFT);
            if(v->page==XZ_SETUP){
                btn(&d,397,42,112,49,MB_BACK,BLUE,LIGHT);
                label(&d,MB_BIND_WAIT,210,94,SOFT);
                study_number(&d,v->bind_seconds,349,94,HONEY);
                btn(&d,240,411,166,48,MB_BIND_CANCEL,BLUE,LIGHT);
            }else btn(&d,240,411,132,48,MB_BACK,BLUE,LIGHT);
            return !d.failed;
        }
    }
    if(v->page==PRISM){
        memset(pixels,0,MB_W*MB_H*2);
        prism(&d,v->prism_card,v->pref,240,240,480);
        return !d.failed;
    }
    if(!d.court)for(int i=0;i<MB_W*MB_H;i++) pixels[i]=INK;
    if(v->page==HOME){if(mb_role_visible(v))role_home(&d,v);else home(&d,v);}
    if(v->page==PLAYROOM)arcade_screen(&d,v);
    if(v->page==RADIO || v->page==PODCAST)media_screen(&d,v);
    if(v->page==PLAYER) player(&d,v);
    if(song || episode){
        if(episode)episode_screen(&d,&v->ne);else ne_song_screen(&d,v);
        if(mb_home_gesture(v))box(&d,192,470,96,5,2,d.court?WALNUT:SOFT);
        if(v->shade && mb_shade_allowed(v))shade_screen(&d,v);
        return !d.failed;
    }
    if(v->page==NETEASE) ne_screen(&d,v);
    if(v->page==CHOOSER) chooser(&d,v);
    if(v->page==CALIBRATE) settings(&d,v);
    if(v->page==PRISM_SETUP) prism_setup(&d,v);
    if(v->page==STUDY_MENU) study_menu(&d,&v->study);
    if(v->page==STUDY_CARD) study_card(&d,v);
    if(v->page==STUDY_RANGES) study_ranges(&d);
    if(v->page==STUDY_INDEX) study_index(&d,&v->study);
    if(v->page==STUDY_SETTINGS) study_settings(&d,&v->study);
    if(v->page==DESKTOP){
        if(v->mini.history)history_draw(&d,v);
        else{desktop(&d,v);mini_draw(&d,v);}
    }
    else btn(&d,79,42,104,50,v->page==HOME?MB_BACK:MB_DESK,BLUE,LIGHT);
    if(v->page==CHOOSER || v->page==STORY_SETTINGS || v->page==PRISM_SETUP ||
       v->page==STUDY_RANGES || v->page==STUDY_INDEX || v->page==STUDY_SETTINGS)
        btn(&d,397,42,112,49,MB_BACK,BLUE,LIGHT);
    if(v->page==PINYIN_MENU) pinyin_menu(&d);
    if(v->page==PINYIN_CARD) pinyin_card(&d,v);
    if(v->page==PET_MENU)pet_menu(&d,v);
    if(mb_role_visible(v))pet_overlay(&d,v);
    if(v->page==ROLE_PICKER) role_picker(&d,v);
    if(v->page==LIVE_TV)tv_screen(&d,v);
    if(v->page==AQUARIUM) aquarium_view(&d,v);
    if(v->page==AQ_SETUP) aquarium_setup(&d,v);
    if(v->page==NET_SETUP) net_setup(&d,v);
    if(v->page==XZ_SETUP) xz_setup_screen(&d,v);
    if(v->page==NET_CONFIRM) net_confirm(&d,v);
    if(v->page==SYSTEM_HELP) system_help(&d);
    if(v->page==NET_SCAN) wifi_scan_screen(&d,v);
    if(v->page==NET_PASSWORD) wifi_password_screen(&d,v);
    if(v->page==NET_JOIN) wifi_join_screen(&d,v);
    if(mb_home_gesture(v))box(&d,192,470,96,5,2,d.court?WALNUT:SOFT);
    if(v->shade && mb_shade_allowed(v))shade_screen(&d,v);
    return !d.failed;
}
mb_action_t mb_hit(const mb_view_t *v,int x,int y)
{
    if (!v || (unsigned)x>=MB_W || (unsigned)y>=MB_H) return ACT_NONE;
    if(v->page==CALIBRATE && v->update.state!=UP_CLOSED)return update_hit(v->update.state,x,y);
    if(v->mini.locked)return listen_hit(v,x,y);
    if(v->shade && mb_shade_allowed(v)){
        if(mb_can_lock(v) && y>=18 && y<79 && x>=174 && x<306)return ACT_LISTEN_LOCK;
        if(v->mini.owner && y>=MINI_SHADE_Y-28 && y<MINI_SHADE_Y+28)
            return mini_hit(v,x,y,MINI_SHADE_Y);
        if(y>=330 || (y<84 && x>=310))return ACT_SHADE;
        if(x>=48 && x<124)return y>=93 && y<173?ACT_VOL_DN:y>=193 && y<273?ACT_LIGHT_DN:ACT_NONE;
        if(x>=356 && x<432)return y>=93 && y<173?ACT_VOL_UP:y>=193 && y<273?ACT_LIGHT_UP:ACT_NONE;
        return ACT_NONE;
    }
    if(v->page==NETEASE && ne_episode_page(&v->ne))return episode_hit(&v->ne,x,y);
    if(v->page==NETEASE && ne_song_page(&v->ne))return ne_song_hit(&v->ne,x,y);
    if (v->page==PRISM) return ACT_NEXT;
    if (v->page==AQ_PRISM)return ACT_NONE;
    if (v->page==HOME && v->chat_popup && !v->binding[0]){
        if(mb_desk_target(x,y))return ACT_DESKTOP;
        return x>=162 && x<318 && y>=396 && y<458?ACT_POPUP_CLOSE:ACT_NONE;
    }
    if(v->page==HOME && !v->binding[0]){
        if(mb_desk_target(x,y))return ACT_DESKTOP;
        if(v->role.enabled && v->online && (v->status==ST_THINKING || v->status==ST_SPEAKING) &&
           x>=80 && x<400 && y>=112 && y<338)return ACT_CHAT_INTERRUPT;
        if(mb_ai_awake(v))return ACT_NONE;
    }
    if(mb_role_visible(v)){
        bool face=mb_mask_visible(v);
        bool playable=!v->role.preparing && mb_role_can_play(v);
        if(face && playable && y>=90 && y<378)return ACT_MASK_TOUCH;
        if(face && !v->role.controls && !v->role.preparing && v->status!=ST_LISTENING && v->status!=ST_ERROR)
            return ACT_MASK_REVEAL;
        if(playable && x>=341 && x<453 && y>=17 && y<67)return ACT_PET_MENU;
        if(v->online && !v->caption_visible && playable && x>=166 && x<314 && y>=391 && y<459)
            return mb_auto_dialog(v)?ACT_CHAT_START:ACT_PTT;
        if(!face && playable && y>=80 && y<389)
            return v->role.asking?ACT_ROLE_HELLO:ACT_ROLE_PLAY;
        return ACT_NONE;
    }
    if (v->page!=DESKTOP && mb_desk_target(x,y))return ACT_DESKTOP;
    if (v->page==DESKTOP || mb_pinyin_page(v->page))return mb_apps_hit(v,x,y);
    if (v->page==LIVE_TV)return mb_tv_hit(&v->tv,x,y);
    if (mb_aq_page(v->page))return mb_aq_hit(v,x,y);
    if (v->page==XZ_SETUP && v->binding[0]){
        if(x>=342 && x<455 && y>=15 && y<69)return ACT_BACK;
        return x>=157 && x<323 && y>=387 && y<435?ACT_BIND_CANCEL:ACT_NONE;
    }
    if (v->page==HOME && v->binding[0])
        return x>=174 && x<306 && y>=387 && y<435?ACT_BACK:ACT_NONE;
    if (v->page==ROLE_PICKER)return mb_role_pick_hit(x,y);
    if (mb_system_page(v->page))return mb_system_hit(v,x,y);
    if(v->page==PLAYROOM)return arcade_hit(v,x,y);
    if(v->page==RADIO || v->page==PODCAST)return media_hit(v,x,y);
    if(v->page==PET_MENU){
        if(x>=341 && x<453 && y>=17 && y<67)return ACT_BACK;
        if(x>=273 && x<427 && y>=208 && y<263 && !v->role.full)return ACT_PET_FEED;
#ifndef MB_COMMUNITY
        if(x>=317 && x<427 && y>=305 && y<355)return ACT_PET_WAKE;
#endif
        return ACT_NONE;
    }
    if (mb_study_page(v->page))return mb_study_hit(v,x,y);
    if (v->page==HOME) {
        if(y<75 && x>335)return ACT_CHOOSE;
        if(y<78 && x>=150 && x<=330 && !v->io_error && (v->status==ST_READY || v->status==ST_OFFLINE))return ACT_FACE;
        if(y>=78 && y<389)return v->face==FACE_NONE?ACT_REPEAT:ACT_FACE;
        if(y>=389){
            if(x>=28 && x<=151)return v->role.enabled?ACT_ROLE_RETURN:ACT_PREVIOUS;
            if(x>=162 && x<=318)return ACT_PTT;
            return x>=337 && x<=452?ACT_NEXT:ACT_NONE;
        }
    }
    if(y>=15 && y<69 && x>=341 && x<453 &&
       (v->page==CHOOSER || v->page==STORY_SETTINGS || v->page==PRISM_SETUP))return ACT_BACK;
    if(v->page==CHOOSER){
        if(y>=389)return x<151?ACT_GROUP_PREV:x>=329?ACT_GROUP_NEXT:ACT_NONE;
        if(y>=81 && y<371 && x>=37 && x<443){
            int col=(x-37)/104,line=(y-81)/100;
            if((x-37)%104<94 && (y-81)%100<90)
                return (mb_action_t)(ACT_SLOT_0+line*4+col);
        }
        return ACT_NONE;
    }
    if(v->page==NETEASE)return ne_hit(v,x,y);
    if(v->page==PLAYER) {
        if(ne_music_target(x,y))return ACT_NETEASE;
        if(y>=389)return x<151?ACT_SONG_BACK:x<325?ACT_PLAY:ACT_SONG_NEXT;
        if(y>=306 && y<380) return x<185?ACT_VOL_DN:x>365?ACT_VOL_UP:ACT_NONE;
        if(y>=73 && y<305) return ACT_PLAY;
    }
    if(v->page==CALIBRATE) {
        if(y>=15 && y<69 && x>=153 && x<327)return ACT_UPDATE;
        if(y>=15 && y<69 && x>=342 && x<455)return ACT_MUTE;
        if(x>=30 && x<450 && y>=76 && y<134)return ACT_NET_SETUP;
        if(x>=30 && x<450 && y>=142 && y<200)return ACT_XZ_SETUP;
        if(y>=216 && y<272){
            if(x>=48 && x<124 && v->pref.volume>0)return ACT_VOL_DN;
            if(x>=356 && x<432 && v->pref.volume<MB_VOLUME_MAX)return ACT_VOL_UP;
        }
        if(y>=301 && y<357){
            if(x>=48 && x<124 && v->pref.brightness>MB_BRIGHT_MIN)return ACT_LIGHT_DN;
            if(x>=356 && x<432 && v->pref.brightness<MB_BRIGHT_MAX)return ACT_LIGHT_UP;
        }
        if(y>=380 && y<444 && x>=32 && x<244)return ACT_PRISM_SETUP;
        if(y>=380 && y<444 && x>=259 && x<449)return ACT_THEME;
        return ACT_NONE;
    }
    if(v->page==PRISM_SETUP) {
        if(y>=183 && y<357){
            if(x<196) return ACT_CENTER;
            if(y<241)return x<310?ACT_ROTATE:ACT_MIRROR;
            if(y<297)return x<280?ACT_LESS:x>350?ACT_MORE:ACT_NONE;
            return x<249?ACT_LEFT:x<300?ACT_UP:x<351?ACT_DOWN:ACT_RIGHT;
        }
        if(y>=367 && y<=427 && x>=105 && x<=375)return ACT_PRISM;
    }
    return ACT_NONE;
}
