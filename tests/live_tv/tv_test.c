#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "mb_tv.h"
#include "apps.h"
#include "input.h"
#include "prefs.h"
#include "glyphs.h"
#define WIFI "\"wifi_ssid\":\"TestAP\",\"wifi_password\":\"abcd1234\","
#define LAN "\"host\":\"192.168.7.30\","
#define YES "{\"enabled\":true,"
#define CH "\"channels\":[\"CH 01\",\"CH 02\"]}"
static mb_tv_config_t cfg;
static void parsed(const char *line,mb_tv_status_t state)
{
    size_t len=strlen(line);char buf[1100];assert(len+1<sizeof(buf));
    memcpy(buf,line,len+1);memset(&cfg,0xaa,sizeof(cfg));
    assert(mb_tv_parse(buf,len,&cfg)==state);
    if(state!=MBTV_OFF){
        for(unsigned i=0;i<sizeof(cfg);i++)assert(!((unsigned char *)&cfg)[i]);
    }
}
static void config_cases(void)
{
    parsed("",MBTV_HIDDEN);
    parsed("{" WIFI LAN CH,MBTV_HIDDEN);
    parsed("{\"enabled\":false," WIFI LAN CH,MBTV_HIDDEN);
    parsed("{\"enabled\":\"true\"," WIFI LAN CH,MBTV_HIDDEN);
    parsed(YES "\"enabled\":false," WIFI LAN CH,MBTV_HIDDEN);
    parsed(YES "\"url\":\"https://invalid.invalid/stream\"," WIFI LAN CH,MBTV_HIDDEN);
    parsed(YES "\"channels\":[[\"Z\"]]}",MBTV_HIDDEN);
    parsed(YES "\"channels\":[]}",MBTV_EMPTY);
    parsed(YES WIFI LAN "\"channels\":[\"X\",\"X\"]}",MBTV_INVALID);
    parsed(YES WIFI LAN "\"channels\":[\"1\",\"2\",\"3\",\"4\",\"5\",\"6\",\"7\",\"8\",\"9\"]}",MBTV_INVALID);
    parsed(YES WIFI LAN "\"channels\":[\"1\",\"2\",\"3\",\"4\",\"5\",\"6\",\"7\",\"8\"]}",MBTV_OFF);
    assert(cfg.count==8);
    parsed(YES WIFI LAN "\"channels\":[\"A\\u0000B\"]}",MBTV_HIDDEN);
    parsed(YES WIFI LAN "\"channels\":[\" abc\"]}",MBTV_INVALID);
    parsed(YES WIFI "\"host\":\"10.1.2.3\"," CH,MBTV_OFF);
    parsed(YES WIFI "\"host\":\"172.31.1.2\"," CH,MBTV_OFF);
    parsed(YES WIFI "\"host\":\"172.32.1.2\"," CH,MBTV_INVALID);
    parsed(YES WIFI "\"host\":\"8.8.8.8\"," CH,MBTV_INVALID);
    parsed(YES WIFI "\"host\":\"127.0.0.1\"," CH,MBTV_INVALID);
    parsed(YES WIFI "\"host\":\"192.168.01.2\"," CH,MBTV_INVALID);
    parsed(YES WIFI "\"host\":\"192.168.7.0\"," CH,MBTV_INVALID);
    parsed(YES WIFI "\"host\":\"192.168.7.255\"," CH,MBTV_INVALID);
    parsed(YES WIFI LAN "\"port\":8754.5," CH,MBTV_INVALID);
    parsed(YES WIFI LAN "\"port\":1023," CH,MBTV_INVALID);
    parsed(YES WIFI LAN "\"port\":65536," CH,MBTV_INVALID);
    parsed(YES WIFI LAN CH,MBTV_OFF);
    assert(cfg.port==8754 && cfg.count==2 && !strcmp(cfg.names[1],"CH 02"));
    assert(mb_tv_same_lan(0xc0a8070au,0xffffff00u,0xc0a8071eu));
    assert(!mb_tv_same_lan(0xc0a8070au,0xffff0000u,0xc0a8081eu));
    assert(!mb_tv_same_lan(0xc0a8070au,0xffffff80u,0xc0a807feu));
    assert(!mb_tv_same_lan(0xc0a8070au,0xffffff80u,0xc0a8077fu));
    assert(!mb_tv_same_lan(0xc0a8070au,0xffffff00u,0xc0a8070au));
    assert(!mb_tv_same_lan(0xc0a8070au,0,0xc0a8071eu));
    assert(!mb_tv_same_lan(0xc0a8070au,0xffff00ffu,0xc0a8071eu));
    assert(!mb_tv_same_lan(0x08080805u,0xffffff00u,0x08080808u));
}
static unsigned char bytes[2u<<20];
static tv_bundle_t bundle;
typedef struct { const uint8_t *p;size_t n; } chunk_t;
static bool get(void *ctx,uint8_t *out,size_t n)
{
    chunk_t *c=ctx;
    if(n>c->n)return false;
    while(n){size_t k=n>47?47:n;memcpy(out,c->p,k);c->p+=k;out+=k;n-=k;c->n-=k;}
    return true;
}
static bool reply(const char *s)
{
    chunk_t c={(const uint8_t *)s,strlen(s)};
    return tv_response(get,&c);
}
static void wire_cases(void)
{
    char req[160];
    assert(tv_request(req,sizeof(req),"192.168.7.30:8754",8)>0);
    assert(!strncmp(req,"GET /moon/8 HTTP/1.0\r\n",22));
    assert(!tv_request(req,sizeof(req),"192.168.7.30:8754",0));
    assert(!tv_request(req,sizeof(req),"192.168.7.30:8754",9));
    assert(!tv_request(req,sizeof(req),"bad\r\n",1));
    assert(!tv_request(req,3,"192.168.7.30:8754",1));
    const char missing[]="HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    chunk_t unavailable={(const uint8_t *)missing,strlen(missing)};
    assert(tv_reply(get,&unavailable)==TV_HTTP_NO_CHANNEL);
    assert(!reply("HTTP/1.0 404 Missing\r\nContent-Type: application/x-moontv\r\n\r\n"));
    assert(!reply("HTTP/1.1 302 Found\r\nLocation: https://example.invalid/\r\n\r\n"));
    assert(!reply("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n"));
    assert(!reply("HTTP/1.1 200 OK\r\nContent-Type: application/x-moontv\r\nTransfer-Encoding: chunked\r\n\r\n"));
    assert(!reply("HTTP/1.1 200 OK\r\nContent-Type: application/x-moontv\r\nContent-Length: 5\r\n\r\n"));
    assert(!reply("HTTP/1.1 200 OK\r\nContent-Type: application/x-moontv\r\nContent-Type: a\r\n\r\n"));
    FILE *file=fopen(".sdk/check/live-tv/stream.bin","rb");assert(file);
    size_t n=fread(bytes,1,sizeof(bytes),file);assert(n>0 && feof(file));fclose(file);
    chunk_t c={bytes,n};assert(tv_response(get,&c));
    chunk_t initial=c;unsigned first=0;
    for(unsigned i=0;i<20;i++){
        assert(tv_packet(get,&c,i*100,&bundle));
        if(!i)first=bundle.size;
        assert(bundle.pts==100*i && bundle.size>=40 && tv_baseline(bundle.video,bundle.size));
    }
    assert(!c.n);
    c=initial;assert(!tv_packet(get,&c,100,&bundle));
    uint8_t *block=bytes+(initial.p-bytes);
    unsigned offs[]={0,4,5,8,15,16,16+first-1,16+first+4,16+first+8,16+first+12,16+first+1616+8};
    for(unsigned i=0;i<sizeof(offs)/sizeof(offs[0]);i++){
        unsigned k=offs[i];block[k]^=0x40;c=initial;assert(!tv_packet(get,&c,0,&bundle));block[k]^=0x40;
    }
    /* Progressive SOF, wrong dimensions and truncated final audio must all fail. */
    unsigned sof=16;
    while(sof+10<first && !(block[sof]==255 && block[sof+1]==192))sof++;
    assert(sof+10<first);
    block[sof+1]=194;c=initial;assert(!tv_packet(get,&c,0,&bundle));block[sof+1]=192;
    block[sof+6]^=2;c=initial;assert(!tv_packet(get,&c,0,&bundle));block[sof+6]^=2;
    c=initial;c.n=16+first+3232-1;assert(!tv_packet(get,&c,0,&bundle));
    assert(!tv_playable(false,3) && tv_playable(false,4) && tv_playable(true,1) && !tv_playable(true,0));
}
static uint16_t panel[480*480+2],pixels[320*180];
static uint8_t glyphs[MB_ATLAS_BYTES];
static mb_view_t ui;
static void show(const char *id)
{
    panel[0]=0xaa55;panel[480*480+1]=0x55aa;
    assert(mb_draw(panel+1,glyphs,sizeof(glyphs),&ui));
    assert(panel[0]==0xaa55 && panel[480*480+1]==0x55aa);
    if(!id)return;
    char path[128];snprintf(path,sizeof(path),".sdk/check/live-tv/%s.raw",id);
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(panel+1,2,480*480,f)==480*480);fclose(f);
}
static bool awake(int64_t now){(void)now;return false;}
static void navigation(void)
{
    FILE *f=fopen("main/glyphs.bin","rb");assert(f);
    assert(fread(glyphs,1,sizeof(glyphs),f)==sizeof(glyphs));fclose(f);
    ui=(mb_view_t){.page=DESKTOP,.pref=mb_defaults(),.desk_second=true};
    show("tv-hidden");
    assert(mb_hit(&ui,240,34)==ACT_NONE);
    assert(mb_apps_action(&ui,ACT_APP_TV) && ui.page==DESKTOP);
    ui.tv.state=MBTV_EMPTY;
    ui.desk_second=false;assert(mb_hit(&ui,240,34)==ACT_NONE);
    ui.desk_second=true;
    assert(mb_hit(&ui,240,34)==ACT_APP_TV && mb_hit(&ui,240,398)==ACT_GAMES);
    assert(mb_apps_action(&ui,ACT_APP_TV) && ui.page==LIVE_TV);
    show("tv-empty");
    assert(mb_hit(&ui,240,351)==ACT_NONE && mb_tv_control(&ui.tv,ACT_TV_PLAY)==-1);
    assert(mb_apps_action(&ui,ACT_DESKTOP));
    ui.tv=(mb_tv_t){.state=MBTV_OFF,.channel=1,.count=2};
    memcpy(ui.tv.names,cfg.names,sizeof(cfg.names));
    show("tv-enabled");
    assert(mb_hit(&ui,122,40)==ACT_NONE);
    assert(mb_apps_action(&ui,mb_hit(&ui,240,34)) && ui.page==LIVE_TV);
    assert(mb_hit(&ui,77,40)==ACT_DESKTOP);
    assert(mb_hit(&ui,240,351)==ACT_TV_PLAY);
    assert(mb_hit(&ui,90,351)==ACT_TV_PREV && mb_hit(&ui,388,351)==ACT_TV_NEXT);
    assert(mb_hit(&ui,66,426)==ACT_VOL_DN && mb_hit(&ui,414,426)==ACT_VOL_UP);
    assert(mb_hit(&ui,220,426)==ACT_MUTE && mb_hit(&ui,240,185)==ACT_NONE);
    show("tv-ready");
    assert(mb_tv_control(&ui.tv,ACT_TV_PREV)==0 && ui.tv.channel==2);
    assert(mb_tv_control(&ui.tv,ACT_TV_PLAY)==2 && mb_tv_running(&ui.tv));
    assert(mb_tv_control(&ui.tv,ACT_TV_NEXT)==1 && ui.tv.channel==1);
    assert(mb_tv_control(&ui.tv,ACT_PTT)==-1);
    for(int st=MBTV_WIFI;st<=MBTV_RELOAD;st++){
        ui.tv.state=(mb_tv_status_t)st;
        show(st==MBTV_DISCONNECTED?"tv-disconnected":st==MBTV_SOURCE?"tv-source":NULL);
    }
    assert(mb_hit(&ui,240,351)==ACT_NONE && mb_tv_control(&ui.tv,ACT_TV_PLAY)==-1);
    ui.tv.state=MBTV_LIVE;
    for(unsigned i=0;i<320*180;i++)pixels[i]=(uint16_t)(i+1);
    ui.tv.pixels=pixels;show(NULL);
    assert(panel[1+72*480+24]==1 && panel[1+314*480+455]==57600);
    for(int i=0;i<20;i++)mb_pref_action(&ui.pref,ACT_VOL_UP);
    assert(ui.pref.volume==MB_VOLUME_MAX);
    mb_pref_action(&ui.pref,ACT_MUTE);assert(!ui.pref.volume);
    mb_input_t ctrl={.wake=awake};ui.online=true;
    assert(mb_key(&ctrl,&ui,true,1000)==ACT_NONE);
    assert(mb_key(&ctrl,&ui,true,1000000)==ACT_NONE && !ctrl.owner);
    for(int y=0;y<480;y++)for(int x=0;x<480;x++)assert(mb_hit(&ui,x,y)!=ACT_PTT);
    assert(mb_tv_control(&ui.tv,ACT_DESKTOP)==0 && !ui.tv.pixels && ui.tv.state==MBTV_OFF);
    assert(mb_apps_action(&ui,ACT_DESKTOP) && ui.page==DESKTOP);
    ui.page=LIVE_TV;ui.tv.count=1;assert(mb_hit(&ui,89,351)==ACT_NONE);
    ui.tv.count=9;assert(!mb_draw(panel+1,glyphs,sizeof(glyphs),&ui));
}
static int replay(const char *path,unsigned frames)
{
    FILE *file=fopen(path,"rb");assert(file);
    size_t n=fread(bytes,1,sizeof(bytes),file);assert(n>0 && feof(file));fclose(file);
    chunk_t c={bytes,n};assert(tv_reply(get,&c)==TV_HTTP_OK);
    bool sound=false;
    for(unsigned j=0;j<frames;j++){
        assert(tv_packet(get,&c,j*100,&bundle));
        for(unsigned i=0;i<TV_BYTES;i++)sound|=bundle.pcm[i]!=0;
    }
    assert(!c.n && sound);
    printf("PASS C receiver replay %u JPEG + %u PCM blocks on exact timestamps\n",frames,2*frames);
    return 0;
}
int main(int argc,char **argv)
{
    if(argc==4 && !strcmp(argv[1],"--http-request")){
        char req[160];
        unsigned n=(unsigned)strtoul(argv[3],NULL,10);
        int len=tv_request(req,sizeof(req),argv[2],n);
        assert(len>0);
        FILE *f=fopen(".sdk/check/live-tv/request.bin","wb");assert(f);
        assert(fwrite(req,1,(size_t)len,f)==(size_t)len);fclose(f);return 0;
    }
    if(argc==4 && !strcmp(argv[1],"--replay"))return replay(argv[2],(unsigned)strtoul(argv[3],NULL,10));
    assert(argc==1);
    config_cases();wire_cases();navigation();
    printf("PASS: opt-in, local IP, source gate, 20 JPEG/40 PCM, malformed input, channel/audio/return, 230400 PTT exclusions; "
           "bundle=%zu, six slots + pixels=%zu bytes\n",sizeof(bundle),6*sizeof(bundle)+320u*180*2);
    return 0;
}
