#include "wifi_touch.h"
static mb_wifi_effect_t wifi_tap(mb_input_t *p,mb_wifi_keys_t *keys,int x,int y)
{
    assert(mb_touch(p,&v,true,x,y,100)==ACT_NONE);
    mb_action_t a=mb_touch(p,&v,false,x,y,101);
    assert(a!=ACT_PTT && a!=ACT_PTT_STOP);
    mb_wifi_effect_t e;
    assert(mb_wifi_action(&v,keys,a,&e));
    return e;
}
static void wifi_keys_empty(const mb_wifi_keys_t *keys)
{
    const unsigned char *p=(const void *)keys;
    for(size_t i=0;i<sizeof(*keys);i++)assert(!p[i]);
}
static void wifi_touch_paths(void)
{
    mb_wifi_keys_t keys={0};mb_input_t p={.wake=active};
    v=(mb_view_t){.page=NET_SETUP,.pref=mb_defaults(),.status=ST_OFFLINE};
    v.page=CALIBRATE;
    assert(wifi_tap(&p,&keys,90,105)==WIFI_UI_START && v.page==NET_SCAN);
    v.net.pending=true;
    assert(mb_hit(&v,161,94)==ACT_NONE);
    v.net.pending=false;
    assert(wifi_tap(&p,&keys,161,94)==WIFI_UI_TF && v.page==NET_SETUP);
    assert(v.wifi.scan.status==VL_SCAN_OFF);
    wifi_keys_empty(&keys);
    assert(wifi_tap(&p,&keys,130,249)==WIFI_UI_START && v.page==NET_SCAN);
    assert(wifi_tap(&p,&keys,379,94)==WIFI_UI_SCAN_CLEAR && v.page==NET_SETUP);
    assert(mb_hit(&v,130,321)==ACT_NET_CONNECT && mb_hit(&v,130,249)==ACT_NET_SCAN);
    redraw();snapshot("wifi_setup");
    assert(wifi_tap(&p,&keys,130,249)==WIFI_UI_START && v.page==NET_SCAN);
    assert(v.wifi.scan.status==VL_SCAN_WAIT && mb_hit(&v,95,145)==ACT_NONE);
    assert(mb_hit(&v,240,429)==ACT_NONE);
    redraw();snapshot("wifi_scanning");
    v.wifi.scan=(vl_scan_info_t){.generation=8,.status=VL_SCAN_READY,.count=7};
    strcpy(v.wifi.scan.ap[0].ssid,"Example-WiFi");
    strcpy(v.wifi.scan.ap[1].ssid,"家里网络");
    strcpy(v.wifi.scan.ap[2].ssid,"Demo-Desk-Testing");
    strcpy(v.wifi.scan.ap[3].ssid,"Sample-Router");
    strcpy(v.wifi.scan.ap[4].ssid,"All-Names-Are-Simulated");
    strcpy(v.wifi.scan.ap[5].ssid,"Simulated 6");
    strcpy(v.wifi.scan.ap[6].ssid,"SSID7");
    for(unsigned i=0;i<7;i++){
        v.wifi.scan.ap[i].rssi=-48-(int)i*8;v.wifi.scan.ap[i].channel=i+1;
    }
    v.wifi.scan.ap[1].channel=13;
    redraw();snapshot("wifi_list");
    v.courtyard=true;redraw();snapshot("wifi_list_warm");v.courtyard=false;
    v.wifi.scan.count=VL_SCAN_LIMIT;
    for(unsigned page=1;page<8;page++)
        assert(wifi_tap(&p,&keys,393,430)==WIFI_UI_NONE && v.wifi.list_page==page);
    assert(mb_hit(&v,393,430)==ACT_NONE);
    assert(wifi_tap(&p,&keys,90,362)==WIFI_UI_NONE && v.wifi.selected==39);
    assert(wifi_tap(&p,&keys,397,42)==WIFI_UI_NONE);
    v.wifi.scan.count=7;v.wifi.list_page=0;
    assert(wifi_tap(&p,&keys,240,94)==WIFI_UI_NONE && v.wifi.editing_name);
    assert(mb_hit(&v,393,438)==ACT_NONE && mb_hit(&v,418,142)==ACT_NONE);
    for(unsigned i=0;i<34;i++)wifi_tap(&p,&keys,42,225);
    assert(strlen(v.wifi.name)==32 && keys.len==0);
    wifi_tap(&p,&keys,438,325);
    assert(strlen(v.wifi.name)==31);
    redraw();snapshot("wifi_named");
    wifi_tap(&p,&keys,393,438);
    assert(!v.wifi.editing_name && v.wifi.manual);
    wifi_tap(&p,&keys,42,225);
    wifi_tap(&p,&keys,397,42);
    assert(v.wifi.editing_name && strlen(v.wifi.name)==31);
    wifi_keys_empty(&keys);
    wifi_tap(&p,&keys,397,42);
    assert(v.page==NET_SCAN && !v.wifi.manual && !v.wifi.name[0]);
    assert(wifi_tap(&p,&keys,393,430)==WIFI_UI_NONE && v.wifi.list_page==1);
    assert(mb_hit(&v,91,274)==ACT_NONE);
    assert(wifi_tap(&p,&keys,86,430)==WIFI_UI_NONE && !v.wifi.list_page);
    assert(mb_touch(&p,&v,true,90,146,1000)==ACT_NONE);
    v.wifi.scan.generation=9;
    assert(mb_touch(&p,&v,false,90,146,1001)==ACT_NONE && v.page==NET_SCAN);
    assert(wifi_tap(&p,&keys,90,146)==WIFI_UI_NONE && v.page==NET_PASSWORD);
    assert(!v.wifi.selected && !v.wifi.valid_input && !v.wifi.length);
    assert(mb_hit(&v,390,438)==ACT_NONE);
    assert(mb_touch(&p,&v,true,42,225,1100)==ACT_NONE);
    assert(mb_touch(&p,&v,false,67,225,1101)==ACT_NONE); /* same key, drag suppressed */
    assert(!keys.len && !p.owner);
    assert(mb_hit(&v,418,142)==ACT_NONE);
    for(unsigned i=1;i<=4;i++){
        assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE && v.wifi.length==i);
        redraw();
        for(unsigned j=0;j<8;j++)assert((pixels[142*MB_W+50+16*j]==pixels[142*MB_W+50])==(j<i));
    }
    assert(!strcmp(keys.password,"qqqq"));
    assert(wifi_tap(&p,&keys,184,380)==WIFI_UI_NONE && v.wifi.bank==1);
    assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE);
    assert(wifi_tap(&p,&keys,294,380)==WIFI_UI_NONE && v.wifi.bank==2);
    assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE);
    assert(wifi_tap(&p,&keys,402,380)==WIFI_UI_NONE && v.wifi.bank==3);
    assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE);
    assert(wifi_tap(&p,&keys,174,325)==WIFI_UI_NONE);
    assert(v.wifi.valid_input && !strcmp(keys.password,"qqqqQ1!\\"));
    redraw();snapshot("wifi_keyboard");memcpy(normal,pixels,sizeof normal);
    assert(wifi_tap(&p,&keys,240,438)==WIFI_UI_NONE);
    assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE);
    redraw();assert(memcmp(normal,pixels,sizeof normal) && v.wifi.length==10);
    memcpy(normal,pixels,sizeof normal);
    assert(wifi_tap(&p,&keys,418,142)==WIFI_UI_NONE && v.wifi.reveal);
    redraw();assert(!memcmp(normal,pixels,sizeof normal)); /* no secret in snapshots */
    mb_wifi_draw_secret(pixels,data,sizeof data,&v,&keys);
    assert(memcmp(normal,pixels,sizeof normal));
    assert(wifi_tap(&p,&keys,418,142)==WIFI_UI_NONE && !v.wifi.reveal);
    redraw();assert(!memcmp(normal,pixels,sizeof normal));
    wifi_tap(&p,&keys,418,142);
    mb_wifi_visibility_tick(&v.wifi,&keys,100);
    mb_wifi_visibility_tick(&v.wifi,&keys,8000099);
    assert(v.wifi.reveal);
    mb_wifi_visibility_tick(&v.wifi,&keys,8000100);
    assert(!v.wifi.reveal && !keys.hide_at && keys.len==10);
    assert(wifi_tap(&p,&keys,438,325)==WIFI_UI_NONE && keys.len==9 && !keys.password[9]);
    for(unsigned i=0;i<150;i++)assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE);
    assert(keys.len==VL_WIFI_PASS_BYTES && keys.password[VL_WIFI_PASS_BYTES]==0);
    assert(v.wifi.length==63);
    wifi_tap(&p,&keys,418,142);
    redraw();mb_wifi_draw_secret(pixels,data,sizeof data,&v,&keys);
    assert(v.wifi.reveal && frame[0]==0xF4F4 && frame[MB_W*MB_H+1]==0xF4F4);
    assert(wifi_tap(&p,&keys,88,438)==WIFI_UI_NONE && v.page==NET_SCAN);
    wifi_keys_empty(&keys);
    assert(wifi_tap(&p,&keys,90,146)==WIFI_UI_NONE && v.page==NET_PASSWORD);
    for(unsigned i=0;i<8;i++)assert(wifi_tap(&p,&keys,42,225)==WIFI_UI_NONE);
    assert(wifi_tap(&p,&keys,393,438)==WIFI_UI_JOIN && v.page==NET_JOIN);
    mb_wifi_wipe(&keys);wifi_keys_empty(&keys);v.wifi.length=v.wifi.valid_input=false;
    v.net.wifi=VL_WIFI_STARTING;redraw();snapshot("wifi_connecting");
    assert(mb_hit(&v,240,422)==ACT_BACK && mb_hit(&v,390,438)==ACT_NONE);
    assert(wifi_tap(&p,&keys,397,42)==WIFI_UI_ABORT && v.page==NET_SETUP);
    v.page=NET_JOIN;
    v.net.wifi=VL_WIFI_FAILED;redraw();snapshot("wifi_failure");
    assert(wifi_tap(&p,&keys,240,422)==WIFI_UI_ABORT && v.page==NET_SETUP);
    v.page=NET_JOIN;v.net.wifi=VL_WIFI_UP;
    redraw();snapshot("wifi_connected");
    assert(wifi_tap(&p,&keys,240,422)==WIFI_UI_KEEP && v.page==CALIBRATE);
    v.page=NET_JOIN;
    assert(wifi_tap(&p,&keys,397,42)==WIFI_UI_KEEP && v.page==CALIBRATE);
    v.page=NET_JOIN;v.net.pending=true;
    assert(wifi_tap(&p,&keys,397,42)==WIFI_UI_ABORT && v.page==NET_SETUP);
    v.page=CALIBRATE;v.net.pending=false;
    assert(mb_hit(&v,90,105)==ACT_NET_SETUP && mb_hit(&v,90,171)==ACT_XZ_SETUP);
    mb_wifi_effect_t effect;
    assert(!mb_wifi_action(&v,&keys,ACT_NET_SETUP,&effect) && effect==WIFI_UI_NONE);
    v.page=NET_SETUP;
    assert(mb_hit(&v,130,249)==ACT_NONE && mb_hit(&v,130,411)==ACT_NET_DISCONNECT);
    v.page=NET_SCAN;v.wifi.scan.count=0;v.wifi.scan.status=VL_SCAN_BUSY;
    assert(wifi_tap(&p,&keys,240,430)==WIFI_UI_START);
    assert(wifi_tap(&p,&keys,397,42)==WIFI_UI_SCAN_CLEAR);
    assert(v.page==CALIBRATE && v.wifi.scan.status==VL_SCAN_OFF);
    v.page=NET_SCAN;
    assert(wifi_tap(&p,&keys,379,94)==WIFI_UI_SCAN_CLEAR && v.page==NET_SETUP);
    v.page=NET_SCAN;v.net=(vl_net_info_t){0};
    v.wifi.scan=(vl_scan_info_t){.generation=10,.status=VL_SCAN_READY,.count=0};
    wifi_tap(&p,&keys,240,94);
    wifi_tap(&p,&keys,42,225);
    wifi_tap(&p,&keys,393,438);
    for(unsigned i=0;i<8;i++)wifi_tap(&p,&keys,42,225);
    assert(wifi_tap(&p,&keys,393,438)==WIFI_UI_JOIN && v.wifi.manual && !strcmp(v.wifi.name,"q"));
    mb_wifi_clear(&v.wifi,&keys);
    wifi_keys_empty(&keys);
    bool seen[127]={0};seen[' ']=true;
    for(unsigned b=0;b<MB_WIFI_BANKS;b++)for(unsigned r=0;r<MB_WIFI_ROWS;r++)
        for(unsigned x=0;x<MB_WIFI_COLUMNS;x++)seen[mb_wifi_char(b,r,x)]=true;
    for(unsigned i=32;i<127;i++)assert(seen[i]);
    puts("PASS touch Wi-Fi: explicit scan, 8 pages and manual SSID, stale/drag rejection, all 95 ASCII keys, per-character mask, local reveal and timed hiding, erase/length, cancel/retry/keep");
}
