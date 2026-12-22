#include <stdio.h>
/* Display names remain local. Unsupported or malformed UTF-8 is visibly
 * substituted, but the scan retains the original bytes for association. */
static uint32_t name_unit(const unsigned char **p,const unsigned char *end)
{
    unsigned first=*(*p)++;
    if(first<128)return first;
    unsigned parts=first>=0xc2 && first<=0xdf?1:first>=0xe0 && first<=0xef?2:
                   first>=0xf0 && first<=0xf4?3:0;
    if(!parts || (size_t)(end-*p)<parts)return 0xfffd;
    uint32_t value=first & (0x7f>>(parts+1));
    for(unsigned i=0;i<parts;i++){
        unsigned byte=(*p)[i];
        if((byte&0xc0)!=0x80)return 0xfffd;
        value=(value<<6)|(byte&63);
    }
    *p+=parts;
    if((parts==2 && (value<0x800 || (value>=0xd800 && value<=0xdfff))) ||
       (parts==3 && (value<0x10000 || value>0x10ffff)))return 0xfffd;
    return value;
}
static int wifi_glyph_index(uint32_t cp)
{
    unsigned lo=0,hi=sizeof mb_wifi_unicode/sizeof mb_wifi_unicode[0];
    while(lo<hi){
        unsigned m=lo+(hi-lo)/2;
        if(mb_wifi_unicode[m][0]<cp)lo=m+1;
        else hi=m;
    }
    return lo<sizeof mb_wifi_unicode/sizeof mb_wifi_unicode[0] &&
           mb_wifi_unicode[lo][0]==cp?mb_wifi_unicode[lo][1]:-1;
}
/* Shared, native-size glyphs keep thin strokes and punctuation on the
 * same baseline as Chinese, including after Latin and pinyin text. */
static int text_cell(uint32_t cp,bool ssid,unsigned *id)
{
    if(!ssid){
        if(cp==0xfe0f || cp==0xfe0e || cp==0x200d || cp==0x200b)return 0;
        if(cp==0x1f3b5 || cp==0x1f3b6)cp=0x266a;
        if(cp==0x25d5 && wifi_glyph_index(cp)<0)cp='o';
        if(cp==0x203f && wifi_glyph_index(cp)<0)cp='_';
        if(cp==0x2764 || cp==0x1f49b)cp=0x2665;
        if(cp>=0xff01 && cp<=0xff5e && wifi_glyph_index(cp)<0)cp-=0xfee0;
        if(cp==0xa0 || cp==0x3000)cp=32;
    }
    int idx=wifi_glyph_index(cp);
    if(!ssid && idx<0 && cp>=0x1f000 && cp<=0x1faff)return 0;
    int width=cp==32?6:idx<0?21:mb_text_width[idx];
    *id=cp==32?MB_COUNT:idx<0?MB_WIFI_FALLBACK:MB_TEXT_0+idx;
    return width;
}
static void text_run(painter *d,int left,int right,int y,const char *name,
                     unsigned limit,int lines,bool ssid)
{
    const unsigned char *p=(const unsigned char *)name,*end=p;
    for(unsigned i=0;i<limit && *end;i++)end++;
    int origin=left;
    while(p<end){
        uint32_t cp=name_unit(&p,end);
        unsigned id;
        int width=text_cell(cp,ssid,&id);
        if(!width)continue;
        if(left+width+(p<end && lines==1?17:0)>right){
            if(lines==1){label(d,MB_WIFI_CLIP,left+8,y,SOFT);break;}
            --lines;left=origin;y+=23;
            if(cp==32)continue;
        }
        if(id!=MB_COUNT)label(d,id,left+width/2,y,LIGHT);
        left+=width;
    }
}
static void display_name(painter *d,int left,int right,int y,const char *name,uint16_t bg,unsigned limit)
{
    (void)bg;text_run(d,left,right,y,name,limit,1,false);
}
static void wifi_ssid(painter *d,int left,int right,int y,const char *name,uint16_t bg)
{
    (void)bg;text_run(d,left,right,y,name,VL_WIFI_SSID_BYTES,1,true);
}
static void wifi_signal(painter *d,int y,int8_t rssi)
{
    unsigned level=rssi>=-60?4:rssi>=-72?3:rssi>=-83?2:1;
    for(unsigned i=0;i<4;i++){
        const int h=5+(int)i*4;
        box(d,383+(int)i*12,y+10-h,8,h,2,i<level?(d->warm_ui?RGB(0x10635B):MINT):(d->warm_ui?RGB(0xBDAE99):SOFT));
    }
}
static void wifi_scan_screen(painter *d,const mb_view_t *v)
{
    const mb_wifi_view_t *w=&v->wifi;
    if(w->scan.status==VL_SCAN_READY && !w->denied){
        char summary[32];
        snprintf(summary,sizeof summary,"2.4 GHz · %u 个",w->scan.count);
        btn(d,79,42,104,50,MB_DESK,BLUE,LIGHT);
        display_name(d,166,334,42,summary,BLUE,sizeof summary);
        btn(d,397,42,112,49,MB_BACK,BLUE,LIGHT);
    }else net_header(d,MB_WIFI_PICK);
    bool tf=mb_system_can_connect(v);
    btn(d,101,94,141,44,MB_WIFI_TF,tf?BLUE:DARK,tf?LIGHT:SOFT);
    bool manual=mb_wifi_hit(v,240,94)==ACT_WIFI_MANUAL;
    box(d,179,72,130,44,14,manual?BLUE:DARK);
    display_name(d,204,303,94,"手动添加",BLUE,12);
    btn(d,382,94,133,44,MB_WIFI_OPTIONS,BLUE,LIGHT);
    if(w->scan.status==VL_SCAN_READY && w->scan.count && !w->denied){
        for(unsigned j=0;j<MB_WIFI_PAGE_SIZE;j++){
            unsigned i=w->list_page*MB_WIFI_PAGE_SIZE+j;
            if(i>=w->scan.count)break;
            int yy=120+54*(int)j;
            box(d,31,yy+2,418,48,15,DARK);
            wifi_ssid(d,46,296,yy+26,w->scan.ap[i].ssid,DARK);
            char channel[10];
            snprintf(channel,sizeof channel,"CH%u",w->scan.ap[i].channel);
            display_name(d,308,375,yy+26,channel,DARK,sizeof channel);
            wifi_signal(d,yy+26,w->scan.ap[i].rssi);
        }
    }else{
        unsigned id=MB_WIFI_EMPTY;
        if(w->denied || w->scan.status==VL_SCAN_BUSY)id=MB_WIFI_BUSY;
        else if(w->scan.status==VL_SCAN_WAIT)id=MB_WIFI_SCANNING;
        else if(w->scan.status==VL_SCAN_FAIL)id=MB_WIFI_FAIL;
        else if(w->scan.status==VL_SCAN_TIMEOUT)id=MB_WIFI_TIMEOUT;
        box(d,31,148,418,153,25,DARK);
        label(d,id,240,222,id==MB_WIFI_SCANNING?MINT:LIGHT);
    }
    bool prev=mb_wifi_hit(v,86,430)==ACT_WIFI_AP_PREV;
    bool refresh=mb_wifi_hit(v,240,430)==ACT_WIFI_REFRESH;
    bool next=mb_wifi_hit(v,393,430)==ACT_WIFI_AP_NEXT;
    btn(d,86,433,118,50,MB_WIFI_PREV,prev?BLUE:DARK,prev?LIGHT:SOFT);
    if(refresh && w->scan.count>MB_WIFI_PAGE_SIZE){
        char page[16];
        snprintf(page,sizeof page,"%u/%u",w->list_page+1,(w->scan.count+MB_WIFI_PAGE_SIZE-1)/MB_WIFI_PAGE_SIZE);
        box(d,155,408,170,50,15,BLUE);
        label(d,MB_WIFI_REFRESH,206,433,MINT);
        display_name(d,262,321,433,page,BLUE,sizeof page);
    }else btn(d,240,433,170,50,MB_WIFI_REFRESH,refresh?MINT:DARK,refresh?INK:SOFT);
    btn(d,393,433,118,50,MB_WIFI_NEXT,next?BLUE:DARK,next?LIGHT:SOFT);
}
static void wifi_eye(painter *d,bool reveal,bool enabled)
{
    uint16_t tone=enabled?(reveal?MINT:LIGHT):SOFT;
    for(int x=-15;x<=15;x++){
        int dy=(225-x*x)*9/225;
        disk(d,418+x,142-dy,1,tone);
        disk(d,418+x,142+dy,1,tone);
    }
    disk(d,418,142,5,tone);
    disk(d,418,142,2,BLUE);
    if(!reveal)for(int x=-12;x<=12;x++){
        disk(d,418+x,142+x,2,BLUE);
        disk(d,418+x,142+x,1,tone);
    }
}
/* Only the on-device renderer receives the live keys. Previews and state
 * snapshots never copy characters. Show all 63 characters without clipping. */
void mb_wifi_draw_secret(uint16_t *pixels,const uint8_t *art,size_t size,const mb_view_t *v,const mb_wifi_keys_t *keys)
{
    if(!pixels || !art || size<MB_ATLAS_BYTES || !v || !keys || v->page!=NET_PASSWORD ||
       !v->wifi.reveal || !keys->len || keys->len>VL_WIFI_PASS_BYTES || keys->len!=v->wifi.length)return;
    painter p={.p=pixels,.art=art,.warm_ui=v->courtyard && court_atlas()!=NULL};
    bool compact=keys->len>15;
    if(keys->len>21)box(&p,31,78,418,86,14,BLUE);
    else box(&p,31,120,418,44,14,BLUE);
    for(unsigned i=0;i<keys->len;i++){
        unsigned c=(unsigned char)keys->password[i];
        int x=compact?49+16*(int)(i%21):53+22*(int)i;
        int y=keys->len<=21?142:keys->len<=42?110+22*(int)(i/21):98+22*(int)(i/21);
        if(c==32)row(&p,x-4,y+7,9,SOFT);
        else if(c>=33 && c<=126)label(&p,(compact?MB_TV_ASCII_33:MB_WIFI_ASCII_33)+c-33,x,y,LIGHT);
    }
    wifi_eye(&p,true,true);
}
static void wifi_password_screen(painter *d,const mb_view_t *v)
{
    const mb_wifi_view_t *w=&v->wifi;
    if(w->editing_name){
        net_header(d,MB_NET_WIFI);
        display_name(d,35,448,93,"输入网络名称",DARK,24);
        box(d,31,112,418,53,14,BLUE);
        for(unsigned i=0;w->name[i] && i<VL_WIFI_SSID_BYTES;i++){
            unsigned c=(unsigned char)w->name[i];
            int x=52+(i%16)*24,y=127+(i/16)*22;
            if(c==32)row(d,x-4,y+7,9,SOFT);
            else if(c>=33 && c<=126)label(d,MB_WIFI_ASCII_33+c-33,x,y,LIGHT);
        }
        display_name(d,104,448,184,"英文、数字或符号，最多 32 位",DARK,48);
    }else{
        net_header(d,MB_WIFI_PASS_TITLE);
        box(d,31,78,418,38,13,DARK);
        if(w->manual)wifi_ssid(d,42,435,97,w->name,DARK);
        else if(w->selected<w->scan.count)wifi_ssid(d,42,435,97,w->scan.ap[w->selected].ssid,DARK);
        box(d,31,120,418,44,14,BLUE);
        if(w->length){
            int rows=(w->length+20)/21;
            for(int i=0;i<w->length;i++)
                disk(d,50+(i%21)*16,142+(i/21)*12-(rows-1)*6,rows==1?4:3,LIGHT);
        }else label(d,MB_WIFI_ENTER_PASS,211,142,SOFT);
        wifi_eye(d,false,w->length>0);
        label(d,w->valid_input?MB_WIFI_NOT_SAVED:MB_WIFI_PASS_HINT,240,183,SOFT);
    }
    for(unsigned r=0;r<MB_WIFI_ROWS;r++)for(unsigned col=0;col<MB_WIFI_COLUMNS;col++){
        int x=42+(int)col*44,y=225+(int)r*50;
        if(r==2 && col==9){btn(d,x,y,41,45,MB_WIFI_DEL,HONEY,INK);continue;}
        unsigned c=mb_wifi_char(w->bank,r,col);
        if(c>=33 && c<=126){
            box(d,x-20,y-21,40,42,9,BLUE);
            label(d,MB_WIFI_ASCII_33+c-33,x,y,LIGHT);
        }
    }
    for(unsigned i=0;i<MB_WIFI_BANKS;i++)
        btn(d,75+(int)i*109,380,102,44,MB_WIFI_LOWER+i,w->bank==i?MINT:BLUE,
            w->bank==i?INK:LIGHT);
    btn(d,88,438,122,52,MB_WIFI_CANCEL,BLUE,LIGHT);
    btn(d,240,438,154,52,MB_WIFI_SPACE,BLUE,LIGHT);
    if(w->editing_name){
        box(d,333,412,120,52,15,mb_wifi_hit(v,393,438)==ACT_WIFI_NAME_OK?BLUE:DARK);
        display_name(d,363,449,438,"下一步",BLUE,9);
        return;
    }
    bool valid=mb_wifi_hit(v,393,438)==ACT_WIFI_JOIN;
    btn(d,393,438,120,52,MB_WIFI_CONNECT,valid?MINT:DARK,valid?INK:SOFT);
}
static void wifi_join_screen(painter *d,const mb_view_t *v)
{
    const mb_wifi_view_t *w=&v->wifi;
    net_header(d,MB_WIFI_JOIN_TITLE);
    box(d,31,91,418,49,14,DARK);
    if(w->manual)wifi_ssid(d,50,426,114,w->name,DARK);
    else if(w->selected<w->scan.count)wifi_ssid(d,50,426,114,w->scan.ap[w->selected].ssid,DARK);
    bool waiting=!w->denied && (v->net.pending || v->net.wifi==VL_WIFI_STARTING);
    bool ok=!w->denied && !waiting && v->net.wifi==VL_WIFI_UP;
    box(d,34,161,412,161,25,DARK);
    unsigned reason=w->denied?MB_WIFI_DENIED:
        w->issue>VL_LINK_NONE && w->issue<=VL_LINK_DRIVER?MB_WIFI_JOIN_FAIL+w->issue:MB_WIFI_JOIN_FAIL;
    unsigned progress=w->issue==VL_LINK_DHCP?MB_WIFI_IP_WAIT:MB_WIFI_JOIN_WAIT;
    label(d,ok?MB_WIFI_JOIN_OK:waiting?progress:reason,240,218,ok?MINT:LIGHT);
    if(!waiting)label(d,ok?(v->net.save_error?MB_NOSAVE:MB_WIFI_XZ_NEXT):MB_WIFI_JOIN_NOTE,240,272,SOFT);
    btn(d,240,422,206,61,ok?MB_WIFI_DONE:waiting?MB_WIFI_CANCEL:MB_WIFI_RETRY,ok?MINT:BLUE,ok?INK:LIGHT);
}
