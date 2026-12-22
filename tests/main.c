#include "view.h"
#include "ne_qr.h"
#include "pictures.h"
#include "expression.h"
#include "game.h"
#include "prefs.h"
#include "story_book.h"
#include "study.h"
#include "apps.h"
void study_storage_test(void);
void settings_test(void);
void bookmark_test(void);
void bookmark_failure_test(void);
#include "pcm.h"
#include "input.h"
#include "glyphs.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>

static uint16_t frame[MB_W*MB_H+2],normal[MB_W*MB_H];
static uint8_t data[MB_ATLAS_BYTES];
static uint16_t *pixels=&frame[1];
static mb_view_t v;
#ifdef MB_TEST_NE_TILES
bool ne_cover_draw(uint32_t ticket,unsigned slot,uint16_t *dst,unsigned stride)
{
    if(ticket!=99)return false;
    if(slot==NE_TILES){
        static uint16_t sample[96*96];
        if(!ne_cover_draw(ticket,2,sample,96))return false;
        for(int y=0;y<NE_EP_ART;y++)for(int x=0;x<NE_EP_ART;x++)
            dst[y*stride+x]=sample[(y*96/NE_EP_ART)*96+x*96/NE_EP_ART];
        return true;
    }
    if(slot>=3)return false;
    char path[96];snprintf(path,sizeof path,".sdk/check/bluey-%u.rgb565",slot);
    FILE *fp=fopen(path,"rb");
    if(!fp)return false;
    for(int j=0;j<96;j++)assert(fread(dst+j*stride,2,96,fp)==96);
    fclose(fp);
    return true;
}
#endif
static void snapshot(const char *name)
{
    char path[112];
    snprintf(path,sizeof(path),".sdk/check/%s.raw",name);
    FILE *f=fopen(path,"wb");assert(f);
    assert(fwrite(pixels,sizeof(uint16_t),MB_W*MB_H,f)==MB_W*MB_H);
    fclose(f);
    static const char *const samples[]={"wifi_keyboard","wifi_list","wifi_setup","xz_verified",
        "ne_library","ne_scan","ne_landing_online","ne_search","podcast_list","radio_list",
        "study_menu","study_index","jump_ready","games","pinyin_menu","chooser",
        "aq_setup","ne_episodes","podcast_play","study_plain","ne_subscriptions","xz_pending"};
    for(size_t i=0;i<sizeof samples/sizeof samples[0];i++){
        if(strcmp(name,samples[i]))continue;
        static uint16_t warm[MB_W*MB_H];
        mb_view_t alt=v;alt.courtyard=true;
        assert(mb_draw(warm,data,sizeof data,&alt));
        assert(memcmp(warm,pixels,sizeof warm)!=0);
        snprintf(path,sizeof path,".sdk/check/court_%s.raw",name);
        f=fopen(path,"wb");assert(f);
        assert(fwrite(warm,1,sizeof warm,f)==sizeof warm);
        fclose(f);
    }
}
static void redraw(void)
{
    frame[0]=frame[MB_W*MB_H+1]=0xF4F4;
    assert(mb_draw(pixels,data,sizeof(data),&v));
    assert(frame[0]==0xF4F4 && frame[MB_W*MB_H+1]==0xF4F4);
}
static void graphics(void)
{
    FILE *src=fopen("main/glyphs.bin","rb");assert(src);
    assert(fread(data,1,sizeof(data),src)==sizeof(data));
    assert(fgetc(src)==EOF);fclose(src);
    v=(mb_view_t){.pref=mb_defaults(),.page=HOME,.status=ST_OFFLINE,.total=1};
    assert(!mb_draw(pixels,data,sizeof(data)-1,&v));
    assert(mb_index(NULL)==-1 && mb_index("a")==-1);
    assert(mb_hit(&v,236,425)==ACT_PTT);
    assert(mb_hit(&v,395,39)==ACT_CHOOSE);
    assert(mb_hit(&v,390,425)==ACT_NEXT);
    assert(mb_hit(&v,68,418)==ACT_PREVIOUS);
    assert(mb_hit(&v,-1,300)==ACT_NONE);
    redraw(); snapshot("home");
    assert(mb_hit(&v,80,42)==ACT_DESKTOP && v.pref.pictures);
    v.online=true;v.status=ST_READY;v.card=mb_index("虎");
    redraw(); snapshot("voice");
    v.pref.pictures=0;redraw();snapshot("plain");
    v.pref.pictures=1;v.card=0;v.page=CALIBRATE;
    redraw();snapshot("settings");
    v.courtyard=true;redraw();snapshot("version_warm");v.courtyard=false;
    assert(mb_hit(&v,240,42)==ACT_UPDATE);
    uint8_t raw[123]={0};memcpy(raw,"MB216AB1",8);raw[8]=OTA_CHANNEL;raw[11]=1;raw[13]=62;raw[17]=80;
    mb_update_t offer={0};
    assert(mb_up_parse(raw,sizeof raw,&offer)==UP_OFFER && !strcmp(offer.target,"0.1.62"));
    raw[13]=61;assert(mb_up_parse(raw,sizeof raw,&offer)==UP_CURRENT);
    raw[13]=60;assert(mb_up_parse(raw,sizeof raw,&offer)==UP_CURRENT);
    raw[8]=1-OTA_CHANNEL;assert(mb_up_parse(raw,sizeof raw,&offer)==UP_INVALID);
    raw[8]=OTA_CHANNEL;raw[17]=127;assert(mb_up_parse(raw,sizeof raw,&offer)==UP_INVALID);
    assert(mb_up_parse(raw,42,&offer)==UP_INVALID);
    assert(mb_up_url("https://release-assets.githubusercontent.com/file"));
    assert(!mb_up_url("https://release-assets.githubusercontent.com.other.net/file"));
    assert(!mb_up_url("http://github.com/wangjiaxiaoxi/MoonBud/releases/download/v1/file"));
    memset(raw,0,sizeof raw);raw[0]=0xe9;raw[12]=9;
    memcpy(raw+32,"\x32\x54\xcd\xab",4);snprintf((char*)raw+48,32,"%s" OTA_SUFFIX,offer.target);memcpy(raw+80,"moonbud",8);
    assert(mb_up_header(raw,sizeof raw,&offer));
    raw[12]=0;assert(!mb_up_header(raw,sizeof raw,&offer));raw[12]=9;
    raw[80]='x';assert(!mb_up_header(raw,sizeof raw,&offer));
    v.update.state=UP_IDLE;redraw();snapshot("ota_idle");
    assert(mb_hit(&v,240,400)==ACT_UPDATE_RUN && mb_hit(&v,395,42)==ACT_NONE);
    v.update=offer;v.update.state=UP_OFFER;redraw();snapshot("ota_offer");
    v.update.state=UP_WRITE;v.update.percent=62;v.courtyard=true;redraw();snapshot("ota_write");
    assert(mb_hit(&v,240,400)==ACT_NONE && mb_hit(&v,79,42)==ACT_BACK && !mb_shade_allowed(&v));
    v.update.state=UP_COMMIT;assert(mb_hit(&v,79,42)==ACT_NONE);
    v.update.state=UP_INVALID;redraw();snapshot("ota_error");
    v.update=(mb_update_t){0};v.courtyard=false;
    puts("PASS OTA version, channel, length, redirects, application header and interaction states");
    assert(mb_hit(&v,95,413)==ACT_PRISM_SETUP && mb_hit(&v,385,413)==ACT_THEME);
    redraw();snapshot("settings_off");
    assert(mb_hit(&v,240,412)==ACT_PRISM_SETUP);
    v.page=PRISM_SETUP;
    redraw();snapshot("prism_setup");
    assert(mb_hit(&v,300,403)==ACT_PRISM);
    v.page=PLAYER;v.playing=true;
    redraw();snapshot("music");
    assert(mb_hit(&v,220,422)==ACT_PLAY);
    v.page=PRISM;
    v.prism_card=0;
    data[2]^=1; /* corrupt the first zlib header, then verify recovery */
    assert(!mb_draw(pixels,data,sizeof(data),&v));
    data[2]^=1;
    for (int i=0;i<MB_DECK;i++) {
        v.card=i;v.prism_card=i;
        assert(mb_index(mb_hanzi[i])==i);
        v.pref.mirror=0;
        redraw();memcpy(normal,pixels,sizeof(normal));
        v.pref.pictures=0;redraw();assert(!memcmp(normal,pixels,sizeof normal));v.pref.pictures=1;
        int n=0;
        for(int k=0;k<MB_W*MB_H;k++)if(normal[k])n++;
        assert(n>1000 && n<120000);
        v.pref.mirror=1;redraw();
        for(int y=0;y<MB_H;y++)for(int x=0;x<MB_W;x++)assert(pixels[y*480+x]==normal[y*480+479-x]);
        if(i==0)snapshot("prism");
        v.pref.mirror=0;v.pref.rotation=1;redraw();
        for(int y=0;y<MB_H;y++)for(int x=0;x<MB_W;x++)
            assert(pixels[y*480+x]==normal[(479-x)*480+y]);
        v.pref.rotation=0;
    }
    v.card=MB_DECK;assert(!mb_draw(pixels,data,sizeof(data),&v));v.card=0;
    for(int a=ACT_VOL_DN;a<=ACT_CENTER;a++) {
        for(int x=0;x<90;x++)mb_adjust(&v.pref,(mb_action_t)a);
        assert(v.pref.volume<=MB_VOLUME_MAX && v.pref.brightness>=1 && v.pref.brightness<=MB_BRIGHT_MAX);
        assert(v.pref.span>=180 && v.pref.span<=460);
        assert(abs(v.pref.dx)*2 + v.pref.span<=MB_W && abs(v.pref.dy)*2+v.pref.span<=MB_H);
        redraw();
    }
    puts("PASS 120 cards, prism picture suppression, tone atlas, touch controls, quarter turns, exact mirror and bounded crop");
}
static void little16(FILE *f,unsigned n){fputc(n&255,f); fputc((n>>8)&255,f);}
static void little32(FILE *f,unsigned n){little16(f,n);little16(f,n>>16);}
static FILE *fixture(unsigned rate,unsigned channels,unsigned samples,unsigned short_by)
{
    FILE *f=fopen(".sdk/check/fixture.wav","wb+");assert(f);
    unsigned len=samples*channels*2;
    fwrite("RIFF",1,4,f); little32(f,36+len+10);
    fwrite("WAVEJUNK",1,8,f);little32(f,1);little16(f,99);
    fwrite("fmt ",1,4,f);little32(f,16);little16(f,1);little16(f,channels);
    little32(f,rate);little32(f,rate*2*channels);little16(f,channels*2);little16(f,16);
    fwrite("data",1,4,f);little32(f,len);
    for(unsigned i=0;i<samples-short_by;i++) {
        little16(f,1000);
        if(channels==2)little16(f,(uint16_t)-800);
    }
    fflush(f);
    return f;
}
static void sound(void)
{
    static const unsigned hz[]={8000,11025,16000,22050,24000,32000,44100,48000};
    static const unsigned lengths[]={1,2,3,127,1024,5013};
    int16_t buf[237];
    mb_pcm_t p;
    for(unsigned r=0;r<8;r++) for(unsigned c=1;c<=2;c++)for(unsigned l=0;l<6;l++) {
        FILE *f=fixture(hz[r],c,lengths[l],0);
        assert(mb_pcm_open(&p,f)); size_t total=0,n;
        while((n=mb_pcm_pull(&p,buf,237))) {
            for(size_t i=0;i<n;i++)assert(buf[i]==(c==2?100:1000));
            total+=n; assert(total<15000);
        }
        assert(!p.failed && total==((size_t)lengths[l]*16000+hz[r]-1)/hz[r]);
        fclose(f);
    }
    FILE *bad=fixture(44100,2,120,2);assert(!mb_pcm_open(&p,bad));fclose(bad);
    bad=fixture(96000,2,230,0);assert(!mb_pcm_open(&p,bad));fclose(bad);
    bad=fixture(16000,1,0,0);assert(!mb_pcm_open(&p,bad));fclose(bad);
    uint32_t cursor=0;size_t n;int peak=0;
    while((n=mb_tune_pull(&cursor,buf,237))){
        for(size_t i=0;i<n;i++)if(abs(buf[i])>peak)peak=abs(buf[i]);
        assert(cursor<=5600*64);
    }
    assert(cursor==5600*64 && peak>5000 && peak<=8000);
    puts("PASS 96 PCM streams, 3 malformed/unsupported inputs, 22.4 s built-in tune");
}
static bool active(int64_t now){(void)now;return false;}
static bool asleep(int64_t now){(void)now;return true;}
static void controls(void)
{
    mb_input_t p={.wake=active};
    mb_view_t screen={.page=HOME,.online=true};
    assert(mb_touch(&p,&screen,true,225,426,100)==ACT_PTT);
    assert(mb_touch(&p,&screen,true,225,426,200)==ACT_NONE);
    assert(mb_touch(&p,&screen,false,22,25,300)==ACT_PTT_STOP);
    assert(!p.owner);
    assert(mb_touch(&p,&screen,true,225,426,400)==ACT_PTT);
    screen.binding[0]='1';
    assert(mb_touch(&p,&screen,false,225,426,500)==ACT_PTT_STOP);
    screen.binding[0]=0;
    screen.online=false;
    assert(mb_touch(&p,&screen,true,225,426,700)==ACT_ROLE_HELLO);
    screen.online=true;
    assert(mb_touch(&p,&screen,false,225,426,800)==ACT_NONE && !p.owner);
    p.wake=asleep;
    assert(mb_touch(&p,&screen,true,225,426,900)==ACT_NONE && !p.owner);
    assert(mb_touch(&p,&screen,false,225,426,1000)==ACT_NONE);
    p.wake=active;
    assert(mb_key(&p,&screen,true,2000)==ACT_NONE);
    assert(mb_key(&p,&screen,true,32000)==ACT_NONE);
    assert(mb_key(&p,&screen,true,464000)==ACT_PTT);
    assert(mb_touch(&p,&screen,true,225,426,465000)==ACT_NONE);
    assert(mb_touch(&p,&screen,false,225,426,466000)==ACT_NONE);
    assert(mb_key(&p,&screen,false,477000)==ACT_NONE);
    assert(mb_key(&p,&screen,false,507000)==ACT_PTT_STOP && !p.owner);
    for(int n=0;n<2;n++) {
        int64_t t=700000+n*120000;
        assert(mb_key(&p,&screen,true,t)==ACT_NONE);
        assert(mb_key(&p,&screen,true,t+30000)==ACT_NONE);
        assert(mb_key(&p,&screen,false,t+60000)==ACT_NONE);
        assert(mb_key(&p,&screen,false,t+90000)==(n?ACT_ROLE_HELLO:ACT_NONE));
    }
    v=(mb_view_t){.page=PRISM,.pref=mb_defaults(),.status=ST_READY};
    redraw();memcpy(normal,pixels,sizeof normal);
    for(int st=ST_LISTENING;st<=ST_SPEAKING;st++){
        v.status=(mb_status_t)st;redraw();assert(!memcmp(normal,pixels,sizeof normal));
    }
    screen.page=PRISM;
    assert(mb_key(&p,&screen,false,2000000)==ACT_NONE);
    for(int n=0;n<2;n++){
        int64_t t=2010000+n*120000;
        assert(mb_key(&p,&screen,true,t)==ACT_NONE);
        assert(mb_key(&p,&screen,true,t+30000)==ACT_NONE);
        assert(mb_key(&p,&screen,false,t+60000)==ACT_NONE);
        assert(mb_key(&p,&screen,false,t+90000)==(n?ACT_DESKTOP:ACT_NONE));
    }
    v.page=HOME;v.online=true;v.status=ST_LISTENING;redraw();snapshot("listening");
    puts("PASS touch/OK talk edges, release off target or during pairing, offline transition, sleep, overlapping inputs, double-click, mic indicators");
}
static void cards_test(void)
{
    int selected=-1;
    v=(mb_view_t){.pref=mb_defaults(),.page=HOME,.status=ST_OFFLINE,.total=1};
    assert(mb_navigate(&v,ACT_CHOOSE,&selected) && v.page==CHOOSER && !v.group);
    mb_input_t p={.wake=active};
    assert(mb_touch(&p,&v,true,60,100,1)==ACT_NONE);
    assert(mb_touch(&p,&v,false,301,106,2)==ACT_GROUP_PREV);
    assert(mb_navigate(&v,ACT_GROUP_PREV,&selected) && v.group==MB_GROUPS-1);
    assert(mb_hit(&v,389,426)==ACT_GROUP_NEXT && mb_hit(&v,89,421)==ACT_GROUP_PREV);
    assert(mb_navigate(&v,ACT_GROUP_NEXT,&selected) && v.group==0);
    assert(mb_hit(&v,132,168)==ACT_NONE && mb_hit(&v,82,42)==ACT_DESKTOP && mb_hit(&v,397,42)==ACT_BACK);
    assert(mb_hit(&v,445,372)==ACT_NONE);
    bool seen[MB_DECK]={0};
    FILE *deck=fopen(".sdk/check/deck.raw","wb");assert(deck);
    for(int i=0;i<MB_DECK;i++){
        int slot=i%MB_SLOTS;
        v.page=CHOOSER;v.group=i/MB_SLOTS;
        redraw();if(i==0)snapshot("chooser");
        int x=84+104*(slot%4),y=126+100*(slot/4);
        assert(mb_touch(&p,&v,true,x,y,3)==ACT_NONE);
        mb_action_t a=mb_touch(&p,&v,false,x,y,4);
        assert((int)a==ACT_SLOT_0+slot);
        assert(mb_navigate(&v,a,&selected) && selected==mb_order[i]);
        assert(v.page==HOME && selected>=0 && selected<MB_DECK && !seen[selected]);
        assert(mb_slot[selected]==i);seen[selected]=true;v.card=selected;
        assert(mb_navigate(&v,ACT_NEXT,&selected) && selected==mb_order[(i+1)%MB_DECK]);
        assert(mb_navigate(&v,ACT_PREVIOUS,&selected) && selected==mb_order[(i+MB_DECK-1)%MB_DECK]);
        assert(mb_navigate(&v,ACT_CHOOSE,&selected) && v.group==i/MB_SLOTS);
        v.page=HOME;v.pref.pictures=1;
        redraw();
        for(unsigned j=81;j<375;j++)assert(fwrite(pixels+j*MB_W+30,2,420,deck)==420);
        memcpy(normal,pixels,sizeof normal);v.pref.pictures=0;redraw();
        assert(!memcmp(normal,pixels,sizeof normal));
        for(int j=0;j<MB_W*MB_H;j++)if(j/MB_W<81 || j/MB_W>=375)assert(normal[j]==pixels[j]);
    }
    fclose(deck);
    v.page=CHOOSER;v.group=MB_GROUPS;
    assert(!mb_draw(pixels,data,sizeof(data),&v) && !mb_navigate(&v,ACT_SLOT_0,&selected));
    puts("PASS text-only cards, legacy picture preference ignored, next/back edges");
}
static void expressions(void){
    mb_expression_t e={0};
    mb_input_t p={.wake=active};
    v=(mb_view_t){.page=HOME,.status=ST_OFFLINE,.pref=mb_defaults(),.card=mb_index("虎")};
    mb_expression_step(&e,&v,1,0,true,false);
    assert(!v.face && !v.pose);
    assert(mb_touch(&p,&v,true,182,40,100)==ACT_NONE);
    mb_action_t toggle=mb_touch(&p,&v,false,182,40,200);
    assert(toggle==ACT_FACE && !p.owner && !v.online);
    mb_expression_action(&e,&v,toggle);
    mb_expression_step(&e,&v,300,0,false,false);
    assert(v.face==FACE_IDLE && !v.pose && !v.online);
    redraw();snapshot("idle");memcpy(normal,pixels,sizeof normal);
    mb_view_t stable=v;
    for(int t=1;t<=330;t++)mb_expression_step(&e,&v,300+10000*t,0,false,false);
    assert(!memcmp(&v,&stable,sizeof v)); // timestamps must not redraw at poll rate
    mb_expression_step(&e,&v,3340300,0,false,true);
    assert(!memcmp(&v,&stable,sizeof v)); // stop blinking while dimmed
    mb_expression_step(&e,&v,3340301,0,false,false);
    assert(v.face==FACE_IDLE && v.pose);redraw();snapshot("blink");
    assert(memcmp(normal,pixels,sizeof normal));
    mb_expression_step(&e,&v,3500300,0,false,false);
    assert(!v.pose);redraw();assert(!memcmp(normal,pixels,sizeof normal));
    assert(mb_hit(&v,245,231)==ACT_FACE);
    mb_expression_action(&e,&v,ACT_FACE);
    mb_expression_step(&e,&v,3500400,0,false,false);
    assert(!v.face && mb_hit(&v,245,231)==ACT_REPEAT);
    // Pairing or discovery alone must not display a listening face.
    v.online=true;v.status=ST_READY;
    mb_expression_action(&e,&v,ACT_PTT);
    mb_expression_step(&e,&v,3700000,0,false,false);
    assert(!v.face);
    v.status=ST_THINKING;mb_expression_step(&e,&v,3800000,0,false,false);
    assert(!v.face);
    v.status=ST_LISTENING;mb_expression_step(&e,&v,4000000,0,false,false);
    assert(v.face==FACE_LISTEN && !v.pose);
    redraw();snapshot("hear");memcpy(normal,pixels,sizeof normal);
    v.face=FACE_NONE;redraw();
    assert(pixels[42*480+187]==normal[42*480+187] && pixels[42*480+187]!=pixels[0]);
    assert(pixels[420*480+215]==normal[420*480+215]);
    v.face=FACE_LISTEN;mb_expression_step(&e,&v,4400000,0,false,false);
    assert(v.pose==1);redraw();assert(memcmp(normal,pixels,sizeof normal));
    mb_expression_action(&e,&v,ACT_PTT_STOP);
    v.status=ST_THINKING;mb_expression_step(&e,&v,4700000,0,false,false);
    assert(v.face==FACE_THINK);redraw();snapshot("think");memcpy(normal,pixels,sizeof normal);
    mb_expression_step(&e,&v,5060000,0,false,false);
    assert(v.pose==1);redraw();assert(memcmp(normal,pixels,sizeof normal));
    v.status=ST_SPEAKING;mb_expression_step(&e,&v,5200000,0,false,false);
    assert(v.face==FACE_SPEAK && !v.pose);
    mb_expression_step(&e,&v,5200100,5200000,false,false);assert(v.pose==2);
    redraw();snapshot("answer");memcpy(normal,pixels,sizeof normal);
    mb_expression_step(&e,&v,5370000,5365000,false,false);
    assert(v.pose==1);redraw();assert(memcmp(normal,pixels,sizeof normal));
    for(int y=0;y<480;y++)for(int x=0;x<480;x++)
        if(x<205 || x>275 || y<238 || y>=275)assert(pixels[y*480+x]==normal[y*480+x]);
    mb_expression_step(&e,&v,5600000,5365000,false,false);assert(!v.pose);
    stable=v;mb_expression_step(&e,&v,6510000,5365000,false,false);assert(!memcmp(&v,&stable,sizeof v));
    v.status=ST_READY;mb_expression_step(&e,&v,6600000,0,false,false);
    assert(v.face==FACE_IDLE && !v.pose);
    mb_expression_step(&e,&v,12600000,0,false,false);
    assert(!v.face && !v.pose);
    // Teaching can repeat the same glyph, midway through a spoken answer.
    v.status=ST_LISTENING;mb_expression_step(&e,&v,13000000,0,false,false);
    v.status=ST_THINKING;mb_expression_step(&e,&v,14000000,0,false,false);
    v.status=ST_SPEAKING;mb_expression_step(&e,&v,15000000,15000000,false,false);
    assert(v.face==FACE_SPEAK && v.pose);
    mb_expression_step(&e,&v,15100000,15100000,true,false);assert(!v.face && !v.pose);
    redraw();snapshot("teaching");stable=v;
    for(int i=1;i<80;i++){
        mb_expression_step(&e,&v,15100000+i*100000,15100000+i*100000,false,false);
        assert(!memcmp(&v,&stable,sizeof v));
    }
    v.status=ST_READY;mb_expression_step(&e,&v,24000000,0,false,false);
    assert(!v.face);
    v.status=ST_LISTENING;mb_expression_step(&e,&v,25000000,0,false,false);assert(v.face==FACE_LISTEN);
    v.page=PRISM;mb_expression_step(&e,&v,25000001,0,false,false);
    assert(!v.face && !v.pose);redraw();assert(!pixels[467*480+240]);
    memcpy(normal,pixels,sizeof normal);v.face=FACE_LISTEN;redraw();assert(!memcmp(normal,pixels,sizeof normal));
    v.page=HOME;v.status=ST_READY;mb_expression_step(&e,&v,25500000,0,false,false);
    v.status=ST_LISTENING;mb_expression_step(&e,&v,26000000,0,false,false);assert(v.face==FACE_LISTEN);
    memcpy(v.binding,"0000",5);
    mb_expression_step(&e,&v,27000000,0,false,false);assert(!v.face && !v.pose);
    redraw();memcpy(normal,pixels,sizeof normal);v.face=FACE_SPEAK;redraw();assert(!memcmp(normal,pixels,sizeof normal));
    v.binding[0]=0;v.online=false;v.status=ST_OFFLINE;mb_expression_step(&e,&v,28000000,0,false,false);
    mb_expression_action(&e,&v,ACT_FACE);mb_expression_step(&e,&v,29000000,0,false,false);assert(v.face==FACE_IDLE);
    mb_expression_action(&e,&v,ACT_REPEAT);
    v.status=ST_SPEAKING;mb_expression_step(&e,&v,30000000,30000000,true,false);
    assert(!v.face && !v.online);
    puts("PASS face transitions, offline blink, no hidden redraws, actual recording cue, audio freshness, teaching even on repeat, pairing and prism priorities");
}
static void games(void)
{
    mb_input_t p={.wake=active};
    v=(mb_view_t){.pref=mb_defaults(),.page=DESKTOP};
    v.desk_second=true;
    assert(mb_hit(&v,240,398)==ACT_GAMES && mb_apps_action(&v,ACT_GAMES) && v.page==PLAYROOM);
    redraw();snapshot("games");
    mb_arcade_t *g=&v.arcade;
    assert(mb_hit(&v,130,169)==ACT_AR_MERGE && mb_hit(&v,350,169)==ACT_AR_SNAKE);
    assert(mb_hit(&v,130,361)==ACT_AR_PAIRS && mb_hit(&v,240,261)==ACT_NONE);
    assert(mb_hit(&v,240,421)==ACT_AR_TTT);
    ar_action(g,ACT_AR_TTT,100);
    assert(g->mode==AR_TTT && !g->duo && mb_hit(&v,240,265)==ACT_AR_CARD+4);
    ar_action(g,ACT_AR_CARD+4,1);assert(g->due && mb_hit(&v,148,173)==ACT_NONE);
    ar_tick(g,480000);assert(g->moves==1);ar_tick(g,480001);assert(g->moves==2);
    ar_action(g,ACT_TTT_UNDO,500000);assert(!g->moves && !g->due);
    ar_action(g,ACT_AR_CARD,3);ar_action(g,ACT_TTT_UNDO,4);ar_tick(g,600000);assert(!g->moves && !g->due);
    ar_action(g,ACT_TTT_MODE,10);assert(g->duo);
    for(int i=0;i<8;i++){
        ar_action(g,ACT_AR_RESTART,i);
        unsigned spare[6],len=0;
        for(int j=0;j<9;j++)if(j!=ttt_lines[i][0] && j!=ttt_lines[i][1] && j!=ttt_lines[i][2])spare[len++]=j;
        for(int j=0;j<3;j++){
            ar_action(g,(mb_action_t)(ACT_AR_CARD+ttt_lines[i][j]),j);
            if(j<2)ar_action(g,(mb_action_t)(ACT_AR_CARD+spare[j]),j);
        }
        assert(g->over && g->winner==1 && g->win_line==i && g->moves==5);
        assert(mb_hit(&v,332,357)==ACT_NONE);
    }
    redraw();snapshot("ttt_win");
    ar_action(g,ACT_TTT_UNDO,1);assert(!g->over && !g->winner && g->moves==4);
    v.courtyard=true;redraw();snapshot("ttt_warm");v.courtyard=false;
    ar_action(g,ACT_AR_RESTART,2);
    const int draw_cells[]={0,1,2,4,3,5,7,6,8};
    for(int i=0;i<9;i++)ar_action(g,(mb_action_t)(ACT_AR_CARD+draw_cells[i]),i);
    assert(g->over && !g->winner && g->moves==9);
    ar_action(g,ACT_BACK,3);assert(g->mode==AR_MENU);
    puts("PASS tic-tac-toe AI delay, undo, all eight lines, draw and back");
    ar_action(g,ACT_AR_MERGE,123);
    unsigned populated=0;
    for(int i=0;i<16;i++)populated+=g->tile[i]!=0;
    assert(populated==2);
    assert(mb_touch(&p,&v,true,270,240,10)==ACT_NONE);
    assert(mb_touch(&p,&v,false,115,252,20)==ACT_AR_LEFT);
    assert(mb_touch(&p,&v,true,240,300,30)==ACT_NONE);
    assert(mb_touch(&p,&v,false,244,289,40)==ACT_NONE);
    *g=(mb_arcade_t){.mode=AR_MERGE,.tile={1,1,1,1,2,2,3,0,4,5,6,7,8,9,0,0}};
    ar_action(g,ACT_AR_LEFT,1);
    assert(g->score==16 && g->tile[0]==2 && g->tile[1]==2 && g->tile[4]==3 && g->tile[5]==3);
    assert(g->slide==6 && g->destination[0]==0 && g->destination[1]==0 &&
           g->destination[2]==1 && g->destination[3]==1);
    ar_tick(g,60001);assert(g->slide==3);redraw();
    ar_tick(g,120001);assert(!g->slide && !g->due);
    redraw();snapshot("merge");
    *g=(mb_arcade_t){.mode=AR_MERGE,.tile={1}};
    ar_action(g,ACT_AR_UP,2);assert(!g->rng && !g->score);
    ar_action(g,ACT_AR_DOWN,3);assert(g->tile[12]==1);
    *g=(mb_arcade_t){.mode=AR_MERGE,.tile={10,10}};
    ar_action(g,ACT_AR_RIGHT,4);assert(g->won && g->over && g->tile[3]==11 && g->score==2048);
    ar_tick(g,120004);assert(!g->slide && g->won);
    ar_action(g,ACT_AR_RESTART,5);assert(!g->over && !g->won && !g->score);
    *g=(mb_arcade_t){.mode=AR_MERGE,.tile={1,2,1,2,2,1,2,1,1,2,1,2,2,1,2,1}};
    ar_action(g,ACT_AR_LEFT,6);assert(g->over && !g->won);
    ar_action(g,ACT_BACK,7);ar_action(g,ACT_AR_SNAKE,8);
    ar_action(g,ACT_AR_LEFT,9);assert(!g->running);
    g->food=78;ar_action(g,ACT_AR_RIGHT,10);ar_tick(g,g->due);
    assert(g->body[0]==78 && g->len==4 && g->score==1);
    ar_action(g,ACT_AR_UP,11);ar_tick(g,g->due);redraw();snapshot("snake");
    ar_action(g,ACT_AR_PAUSE,12);ar_tick(g,999999);assert(g->body[0]==66 && g->paused);
    ar_action(g,ACT_AR_PAUSE,1000000);
    for(int i=0;i<8;i++)ar_tick(g,g->due);
    assert(g->over && !g->won);
    ar_action(g,ACT_BACK,13);ar_action(g,ACT_AR_PAIRS,14);
    assert(mb_hit(&v,118,173)==ACT_AR_CARD && mb_hit(&v,361,416)==ACT_AR_LAST_CARD);
    int other=1;while(g->tile[0]==g->tile[other])other++;
    ar_action(g,ACT_AR_CARD,15);ar_action(g,ACT_AR_CARD,16);assert(!g->score);
    ar_action(g,(mb_action_t)(ACT_AR_CARD+other),17);assert(g->score==1 && g->due);
    ar_tick(g,g->due-1);assert(g->visible);ar_tick(g,g->due);assert(!g->visible);
    for(int k=0;k<8;k++){
        for(int i=0;i<16;i++)if(g->tile[i]==k)ar_action(g,(mb_action_t)(ACT_AR_CARD+i),1000000);
        if(k==3){redraw();snapshot("pairs");}
    }
    assert(g->won && g->over && g->score==9);
    ar_action(g,ACT_BACK,1000001);
    puts("PASS arcade menu, directional swipes, merge once, win/loss, snake growth/pause/wall, memory reveal and clear");
    assert(mb_hit(&v,344,349)==ACT_AR_JUMP);
    ar_action(&v.arcade,ACT_AR_JUMP,1);
    assert(mb_hit(&v,240,425)==ACT_JUMP_START);
    mb_jump_t *j=&v.jump;
    mb_jump_action(j,ACT_JUMP_START,100);
    assert(j->phase==JUMP_IDLE);
    redraw();snapshot("jump_ready");
    int hold=(j->target-90-44)*1100/285;
    assert(mb_touch(&p,&v,true,240,425,200)==ACT_JUMP_HOLD);
    mb_jump_action(j,ACT_JUMP_HOLD,200);
    mb_jump_tick(j,200+hold*1000);
    redraw();snapshot("jump_hold");
    assert(mb_touch(&p,&v,false,249,414,200+hold*1000)==ACT_JUMP_RELEASE);
    mb_jump_action(j,ACT_JUMP_RELEASE,200+hold*1000);
    mb_jump_tick(j,j->since+280000);
    redraw();snapshot("jump_air");
    assert(j->phase==JUMP_AIR && mb_hit(&v,240,425)==ACT_NONE);
    mb_jump_tick(j,j->since+600000);
    assert(j->score==2 && j->phase==JUMP_IDLE);
    mb_jump_action(j,ACT_JUMP_HOLD,2000000);
    mb_jump_action(j,ACT_JUMP_RELEASE,2001000);
    mb_jump_tick(j,2600000);
    assert(j->phase==JUMP_OVER && j->best==2);
    redraw();snapshot("jump_over");
    mb_jump_action(j,ACT_JUMP_START,3000000);
    assert(!j->score && j->best==2);
    mb_jump_action(j,ACT_BACK,3100000);assert(j->phase==JUMP_MENU);
    assert(mb_apps_action(&v,ACT_DESKTOP));
    assert(v.desk_second);
    assert(mb_hit(&v,94,112)==ACT_RADIO && mb_apps_action(&v,ACT_RADIO));
    assert(mb_hit(&v,240,394)==ACT_SETTINGS);
    v.net.wifi=VL_WIFI_UP;
    assert(mb_hit(&v,240,110)==ACT_NE_ROW_0 && mb_hit(&v,240,354)==ACT_NE_ROW_4);
    assert(mb_hit(&v,240,415)==ACT_RADIO_LAST);
    redraw();snapshot("radio_list");
    v.ne=(ne_view_t){.state=NE_PLAYING,.seconds=87,.count=5};
    redraw();snapshot("radio_play");
    assert(mb_hit(&v,369,257)==ACT_RADIO_TIMER);
    assert(mb_hit(&v,240,426)==ACT_PLAY && mb_hit(&v,391,426)==ACT_SONG_NEXT);
    assert(mb_apps_action(&v,ACT_DESKTOP) && mb_apps_action(&v,ACT_DESK_FIRST) && mb_hit(&v,386,112)==ACT_PODCAST);
    assert(mb_apps_action(&v,ACT_PODCAST));
    redraw();snapshot("podcast_list");
    assert(mb_hit(&v,240,42)==ACT_XM_MINE);
    v.xm.mode=XM_MINE;redraw();snapshot("xm_empty");
    assert(mb_hit(&v,240,425)==ACT_XM_ADD && mb_hit(&v,50,163)==ACT_NONE);
    assert(ne_make_qr(&v.ne,"http://192.0.2.1:50000/000000000000000000000000"));
    v.ne.state=NE_ENTRY;v.xm.mode=XM_SCAN;v.xm.seconds=120;
    assert(mb_hit(&v,240,425)==ACT_NONE && mb_hit(&v,397,42)==ACT_BACK);
    redraw();snapshot("xm_scan");
    v.ne=(ne_view_t){.state=NE_ENTRY};v.xm.mode=XM_MINE;
    v.xm.items[2]=(xm_album_t){"47604204","科学故事"};
    assert(mb_hit(&v,80,163)==ACT_NE_ROW_0+2 && mb_hit(&v,400,163)==ACT_XM_DELETE+2);
    redraw();snapshot("xm_mine");
    v.xm.mode=XM_CONFIRM;v.xm.pending=v.xm.items[2];
    assert(mb_hit(&v,240,412)==ACT_XM_SAVE);
    v.courtyard=true;redraw();snapshot("xm_confirm");
    v.ne=(ne_view_t){.state=NE_LISTS,.count=1,.source=POD_ALBUMS+2,.rows={"小小科学家"}};
    v.xm.mode=XM_MINE;redraw();snapshot("xm_episodes");
    v.listening.setup=true;redraw();snapshot("xm_setup");
    v.listening.setup=false;v.ne=(ne_view_t){.state=NE_ENTRY};
    v.xm=(xm_view_t){0};v.courtyard=false;
    assert(mb_hit(&v,83,107)==ACT_POD_GROUP_PREV && mb_hit(&v,397,107)==ACT_POD_GROUP_NEXT);
    assert(mb_hit(&v,130,202)==ACT_NE_ROW_0 && mb_hit(&v,350,355)==ACT_NONE);
    const unsigned groups[]={0,3,7,10,13,17};
    for(unsigned i=0;i<6;i++){
        char key[24];snprintf(key,sizeof key,"podcast_group_%u",i);
        v.ne.source=groups[i];redraw();snapshot(key);
    }
    assert(mb_hit(&v,350,355)==ACT_NE_ROW_0+3);
    v.ne=(ne_view_t){.state=NE_LISTS,.count=5,.source=0,
        .rows={"勇敢的小刺猬","老爷爷和燕子","文明礼让的小绵羊","小猫钓鱼","小马过河"}};
    redraw();snapshot("podcast_episodes");
    ne_view_t saved_episode=v.ne;
    const char *mixed[]={"一二三，月亮为什么跟着我？","小刺猬、蝌蚪和蜗牛","恐龙百科 ABC 123 · 第 5 集","小泽 xiǎo zé / MoonBud","《龟兔赛跑》🎵 01：晚安！"};
    for(int i=0;i<5;i++)strcpy(v.ne.rows[i],mixed[i]);
    redraw();snapshot("mixed_text");
    v.ne=saved_episode;
    assert(mb_hit(&v,240,423)==ACT_NE_ROW_4);
    assert(mb_hit(&v,381,101)==ACT_IMMERSE);
    v.listening=(pod_session_t){.setup=true,.mode=POD_LOOP};
    assert(mb_hit(&v,240,425)==ACT_IMMERSE_START && mb_hit(&v,392,110)==ACT_IMMERSE_PICK);
    assert(mb_hit(&v,96,253)==ACT_IMMERSE_MODE && mb_hit(&v,384,350)==ACT_IMMERSE_LAST);
    redraw();snapshot("listen_setup");
    v.listening=(pod_session_t){.mode=POD_LOOP,.until=1,.remaining=851};
    v.ne=(ne_view_t){.state=NE_PLAYING,.seconds=49,.duration=185,.title="勇敢的小刺猬",.count=5};
    redraw();snapshot("listen_now");
    v.listening=(pod_session_t){0};redraw();snapshot("podcast_play");
    assert(mb_hit(&v,139,202)==ACT_POD_BACK && mb_hit(&v,341,202)==ACT_POD_FORWARD);
    v.ne.state=NE_PAUSED;assert(mb_hit(&v,139,202)==ACT_POD_BACK);
    v.page=RADIO;assert(mb_hit(&v,341,202)==ACT_NONE);v.page=PODCAST;v.ne.state=NE_PLAYING;
    puts("PASS jump charge, arc, hit, miss, restart and radio/podcast navigation");
}
static void new_views(void)
{
    mb_input_t p={.wake=active};
    v=(mb_view_t){.pref=mb_defaults(),.page=CALIBRATE,.status=ST_READY,.online=true};
    assert(mb_hit(&v,86,244)==ACT_VOL_DN && mb_hit(&v,394,244)==ACT_VOL_UP);
    assert(mb_hit(&v,86,329)==ACT_LIGHT_DN && mb_hit(&v,394,329)==ACT_LIGHT_UP);
    assert(mb_hit(&v,397,42)==ACT_MUTE && mb_hit(&v,240,105)==ACT_NET_SETUP);
    assert(mb_hit(&v,170,153)==ACT_XZ_SETUP && mb_hit(&v,357,136)==ACT_NONE);
    assert(mb_pref_action(&v.pref,ACT_MUTE)==(MB_PREF_SAVE|MB_PREF_VOLUME) && !v.pref.volume);
    v.pref.brightness=MB_BRIGHT_MIN;redraw();snapshot("settings_muted");
    assert(mb_hit(&v,86,244)==ACT_NONE && mb_hit(&v,86,329)==ACT_NONE);
    assert(mb_pref_action(&v.pref,ACT_MUTE)==(MB_PREF_SAVE|MB_PREF_VOLUME) && v.pref.volume==15);
    v.pref.volume=MB_VOLUME_MAX;v.pref.brightness=MB_BRIGHT_MAX;
    assert(mb_hit(&v,394,244)==ACT_NONE && mb_hit(&v,394,329)==ACT_NONE);
    assert(mb_touch(&p,&v,true,384,412,10)==ACT_NONE);
    mb_action_t a=mb_touch(&p,&v,false,384,412,90);
    assert(a==ACT_THEME);
    for(int page=CALIBRATE;page<=PRISM_SETUP;page++){
        if(page!=CALIBRATE && page!=STORY_SETTINGS && page!=PRISM_SETUP)continue;
        v.page=(mb_page_t)page;
        assert(mb_key(&p,&v,true,125)==ACT_NONE && mb_key(&p,&v,true,800000)==ACT_NONE);
        v.page=HOME;
        assert(mb_key(&p,&v,true,900000)==ACT_NONE && mb_key(&p,&v,false,1000000)==ACT_NONE && !p.owner);
    }
}
static mb_study_effect_t study_event(mb_action_t a)
{
    mb_study_effect_t effect;
    assert(mb_study_action(&v,a,true,&effect));
    return effect;
}
static mb_study_effect_t study_tap(mb_input_t *p,int x,int y)
{
    assert(mb_touch(p,&v,true,x,y,1)==ACT_NONE);
    mb_action_t a=mb_touch(p,&v,false,x,y,2);
    assert(a!=ACT_PTT && a!=ACT_PTT_STOP);
    return mb_apps_action(&v,a)?STUDY_SILENCE:study_event(a);
}
static void study_views(void)
{
    mb_input_t p={.wake=active};
    v=(mb_view_t){.pref=mb_defaults(),.page=DESKTOP,.status=ST_READY,.online=true,.card=63};
    v.desk_second=false;
    assert(study_tap(&p,94,244)==STUDY_SILENCE && v.page==STUDY_MENU);
    redraw();snapshot("study_menu");
    assert(study_tap(&p,388,42)==STUDY_SILENCE && v.page==CHOOSER && v.card==63);
    v.page=DESKTOP;
    assert(study_tap(&p,94,244)==STUDY_SILENCE && study_tap(&p,240,239)==STUDY_SILENCE);
    assert(v.page==STUDY_CARD && !v.study.card && !v.study.hint && !v.study.has_saved);
    redraw();snapshot("study_plain");memcpy(normal,pixels,sizeof normal);
    v.pref.pictures=0;redraw();assert(!memcmp(normal,pixels,sizeof normal));v.pref.pictures=1;
    assert(study_tap(&p,92,427)==STUDY_SILENCE && v.study.hint && v.card==63);
    redraw();snapshot("study_hint");assert(memcmp(normal,pixels,sizeof normal));
    assert(study_tap(&p,397,42)==STUDY_SILENCE && v.page==STUDY_MENU && !v.study.hint);
    assert(study_tap(&p,240,327)==STUDY_NO_EFFECT && v.page==STUDY_RANGES);
    redraw();snapshot("study_ranges");
    unsigned reached=0;
    // Every cell's real touch target is routed to that stable ID.
    for(unsigned b=0;b<MB_STUDY_BANDS;b++){
        int bx=131+(b%2)*218,by=112+(b/2)*74;
        assert(study_tap(&p,bx,by)==STUDY_NO_EFFECT && v.page==STUDY_INDEX && v.study.band==b);
        unsigned pages=mb_study_pages(b);
        for(unsigned j=0;j<pages;j++){
            assert(study_tap(&p,77+j*65,424)==STUDY_NO_EFFECT && v.study.grid==j);
            redraw();if(b==1 && !j)snapshot("study_index");
            for(unsigned i=0;i<MB_STUDY_PAGE;i++){
                int x=72+(i%5)*84,y=109+(i/5)*77;
                unsigned id=mb_study_slot(b,j,i);
                if(id>=MB_STUDY_TOTAL){assert(mb_hit(&v,x,y)==ACT_NONE);continue;}
                assert(id==reached++);
                assert(study_tap(&p,x,y)==STUDY_SILENCE && v.study.card==id && v.page==STUDY_CARD);
                assert(!v.study.hint && !v.study.has_saved && !v.study.dirty && v.card==63);
                redraw();
                unsigned ink=0,bg=pixels[115*MB_W+235];
                for(int y2=105;y2<375;y2++) for(int x2=105;x2<375;x2++)
                    if(pixels[y2*MB_W+x2]!=bg)++ink;
                /* Compare with the uniform card surround for thin characters
                 * too; anchors outside the mapped glyph preserve the bounds. */
                if(ink>=72000){bg=pixels[100*MB_W+240];ink=0;
                    for(int y2=105;y2<375;y2++)for(int x2=105;x2<375;x2++)
                        if(pixels[y2*MB_W+x2]!=bg)++ink;
                }
                assert(ink>400 && ink<72000);
                if(id==222 || id==316){
                    assert(mb_hit(&v,92,427)==ACT_NONE && study_event(ACT_STUDY_HINT)==STUDY_NO_EFFECT);
                    assert(!v.study.hint);
                    snapshot(id==222?"study_le":"study_xing");
                }
                if(id==MB_STUDY_TOTAL-1){
                    assert(mb_hit(&v,388,427)==ACT_NONE && study_event(ACT_STUDY_NEXT)==STUDY_NO_EFFECT);
                    assert(v.study.card==999);
                    snapshot("study_last");
                }
                assert(study_tap(&p,240,427)==STUDY_SILENCE && v.page==STUDY_INDEX);
            }
        }
        assert(study_tap(&p,397,42)==STUDY_NO_EFFECT && v.page==STUDY_RANGES);
    }
    assert(reached==MB_STUDY_TOTAL);
    assert(mb_hit(&v,240,150)==ACT_NONE);
    assert(study_tap(&p,397,42)==STUDY_NO_EFFECT && v.page==STUDY_MENU);
    assert(study_tap(&p,240,425)==STUDY_NO_EFFECT && v.page==STUDY_SETTINGS);
    redraw();snapshot("study_book_off");
    assert(mb_hit(&v,240,424)==ACT_NONE);
    v.study=(mb_study_t){.enabled=true,.has_saved=true,.saved=999};
    redraw();snapshot("study_book_on");
    assert(mb_hit(&v,240,424)==ACT_STUDY_CLEAR);
    v.page=STUDY_CARD;v.study.card=999;
    strcpy(v.binding,"12345"); /* demonstrably not drawn or clickable in study */
    redraw();memcpy(normal,pixels,sizeof normal);
    memset(v.binding,0,sizeof v.binding);redraw();assert(!memcmp(normal,pixels,sizeof normal));
    for(int page=STUDY_MENU;page<=STUDY_SETTINGS;page++){
        v.page=(mb_page_t)page;
        assert(mb_key(&p,&v,true,100)==ACT_NONE && mb_key(&p,&v,true,800000)==ACT_NONE);
        assert(study_event(ACT_PTT)==STUDY_NO_EFFECT);
        v.page=HOME;
        assert(mb_key(&p,&v,true,900000)==ACT_NONE && mb_key(&p,&v,false,1000000)==ACT_NONE && !p.owner);
    }
    assert(mb_touch(&p,&v,true,270,425,1100000)==ACT_PTT);
    assert(mb_touch(&p,&v,false,270,425,1200000)==ACT_PTT_STOP);
    v.page=STUDY_CARD;v.study.card=MB_STUDY_TOTAL;
    assert(!mb_draw(pixels,data,sizeof data,&v));
    puts("PASS 1000 unique touch-reachable, visible study glyphs; hint/stop/no capture gestures/homographs/last card/saved study display");
}
 #include "apps_test.inc"
#include "role.h"
void role_storage_test(void);
#include "roles_test.inc"
#include "aquarium_test.inc"
#include "mask_test.inc"
#include "pet_test.inc"
#include "system_test.inc"
#include "ne_test.inc"
#include "wifi_touch_test.inc"
int main(void){
    graphics();cards_test();settings_test();bookmark_test();bookmark_failure_test();
    sound();controls();expressions();games();new_views();study_views();study_gestures();system_paths();wifi_touch_paths();study_storage_test();app_views();role_storage_test();role_frames();aquarium_input();aquarium_clock();aquarium_frames();mask_views();pet_views();netease_test();return 0;
}
