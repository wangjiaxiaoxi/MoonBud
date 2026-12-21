#if defined(ESP_PLATFORM) || defined(MB_TEST_NE_TILES)
#include "ne_http.h"
#endif
static void ne_time(painter *d,unsigned sec,int x,int y)
{
    uint16_t text=d->court?COCOA:SOFT;
    study_number(d,sec/60,x-19,y,text);
    disk(d,x+4,y-4,1,text);disk(d,x+4,y+4,1,text);
    label(d,MB_NUM_0+sec/10%6,x+16,y,text);
    label(d,MB_NUM_0+sec%10,x+30,y,text);
}
#include "ne_lyrics_view.inc"
#include "ne_episode_view.inc"
static void ne_search_screen(painter *d,const ne_view_t *n)
{
    label(d,MB_NE_INPUT,240,99,SOFT);
    box(d,24,126,432,53,16,DARK);
    display_name(d,40,440,152,n->keyword,DARK,NE_KEYWORD);
    for(unsigned r=0;r<3;r++)for(unsigned col=0;col<10;col++){
        int x=42+(int)col*44,y=225+(int)r*50;
        if(r==2 && col==9){btn(d,x,y,41,45,MB_WIFI_DEL,HONEY,INK);continue;}
        unsigned c=mb_wifi_char(n->bank,r,col);
        if(c>=33 && c<=126){
            box(d,x-20,y-21,40,42,9,BLUE);
            label(d,MB_WIFI_ASCII_33+c-33,x,y,LIGHT);
        }
    }
    for(unsigned i=0;i<4;i++)
        btn(d,75+(int)i*109,380,102,44,MB_WIFI_LOWER+i,n->bank==i?MINT:BLUE,n->bank==i?INK:LIGHT);
    btn(d,88,438,122,52,MB_WIFI_CANCEL,BLUE,LIGHT);
    btn(d,240,438,154,52,MB_WIFI_SPACE,BLUE,LIGHT);
    btn(d,393,438,120,52,MB_NE_FIND,n->keyword[strspn(n->keyword," ")]?RGB(0xD83A52):DARK,LIGHT);
}
#include "ne_album_view.inc"
static void ne_screen(painter *d,const mb_view_t *v)
{
    const ne_view_t *n=&v->ne;
    if(ne_album_grid(n)){ne_albums(d,n);return;}
    unsigned title=ne_episodes(n->source)?MB_NE_PODS:MB_NE_TITLE;
    if(n->state==NE_LIBRARY && n->signed_in)
        title=n->erase_failed?MB_NE_ERASE_ERR:n->saved?MB_NE_SAVED:MB_NE_TEMP;
    net_header(d,title);
    uint16_t red=RGB(0xC32949);
    if((n->state==NE_ENTRY && v->net.wifi==VL_WIFI_UP) || (n->state==NE_LIBRARY && !n->signed_in)){
        label(d,MB_NE_GUEST,240,94,MINT);
        for(int i=0;i<4;i++){
            int x=130+(i%2)*220,y=148+(i/2)*70;
            panel(d,x-99,y-29,198,58,18,DARK);
            static const uint16_t chart_tone[]={SUNSET,MINT,HONEY,RGB(0xAABFFF)};
            static const int heights[][3]={{14,27,19},{23,15,27},{10,18,27},{21,27,15}};
            for(int k=0;k<3;k++)panel(d,x-75+9*k,y+13-heights[i][k],6,heights[i][k],3,chart_tone[i]);
            label(d,MB_NE_SRC_0+NE_HOT+i,x+16,y,LIGHT);
        }
        btn(d,130,285,198,54,MB_NE_SRC_0+NE_SEARCH,BLUE,LIGHT);
        btn(d,350,285,198,54,MB_NE_SRC_0+NE_BLUEY,BLUE,MINT);
        btn(d,240,353,212,58,MB_NE_LOGIN,red,WHITE);
        label(d,MB_NE_LIMIT,240,425,SOFT);
        return;
    }
    if(n->state==NE_LIBRARY){
        btn(d,81,104,104,44,MB_NE_SRC_0+NE_SUBS,BLUE,MINT);
        btn(d,191,104,104,44,MB_NE_SRC_0+NE_FM,red,WHITE);
        btn(d,296,104,94,44,MB_NE_SRC_0+NE_BLUEY,BLUE,MINT);
        btn(d,401,104,104,44,MB_NE_LEAVE,BLUE,LIGHT);
        static const uint16_t accents[]={MINT,SUNSET,HONEY,RGB(0xA9BFFF),SUNSET,MINT,RGB(0xD3AEFF),HONEY};
        for(int i=0;i<8;i++){
            int x=130+(i%2)*220,y=172+(i/2)*81;
            box(d,x-99,y-34,198,68,19,DARK);
            if(i==3){
                disk(d,x-68,y-2,10,accents[i]);disk(d,x-68,y-2,7,DARK);
                for(int k=0;k<8;k++)disk(d,x-62+k,y+5+k,2,accents[i]);
            }else if(i==1){
                disk(d,x-73,y-4,7,SUNSET);disk(d,x-63,y-4,7,SUNSET);
                for(int k=0;k<12;k++)row(d,x-79+k,y+k,23-2*k,SUNSET);
            }else if(i>=4){
                for(int k=0;k<3;k++)box(d,x-80+9*k,y+12-6*(k+2),6,6*(k+2),2,accents[i]);
            }else{
                disk(d,x-68,y,14,accents[i]);disk(d,x-68,y,9,INK);disk(d,x-68,y,4,accents[i]);
            }
            label(d,MB_NE_SRC_0+i,x+18,y,LIGHT);
        }
        return;
    }
    if(n->state==NE_FIND){ne_search_screen(d,n);return;}
    if(n->queue){
        btn(d,88,101,116,45,MB_NE_LIB,BLUE,LIGHT);
        label(d,MB_NE_SRC_0+n->source,240,101,LIGHT);
        if(n->state>NE_READY)btn(d,392,101,115,45,MB_MEDIA_BACK,BLUE,LIGHT);
        for(int i=0;i<NE_ROWS;i++){
            int idx=n->page*NE_ROWS+i,y=157+i*54;
            if(idx>=n->count)break;
            bool selected=idx==n->index && n->state>NE_READY;
            uint16_t bg=selected?RGB(0x51273E):DARK;
            box(d,28,y-24,424,48,14,bg);
            number(d,idx+1,60,y,selected?SUNSET:SOFT);
            display_name(d,92,434,y,n->rows[i],bg,NE_NAME);
        }
        bool prev=n->page || n->batch;
        btn(d,94,432,132,50,MB_WIFI_PREV,prev?BLUE:DARK,prev?LIGHT:SOFT);
        bool more=n->more || (n->page+1)*NE_ROWS<n->count;
        btn(d,386,432,132,50,MB_WIFI_NEXT,more?BLUE:DARK,more?LIGHT:SOFT);
        if(n->batch || n->more){
            char page[20];snprintf(page,sizeof page,"%u",n->batch*(NE_BATCH/NE_ROWS)+n->page+1);
            display_name(d,223,300,432,page,INK,sizeof page);
            return;
        }
        number(d,n->page+1,215,432,MINT);disk(d,240,432,2,SOFT);
        number(d,(n->count+NE_ROWS-1)/NE_ROWS,265,432,SOFT);
        return;
    }
    if(n->signed_in || ne_public(n->source))btn(d,93,104,124,46,MB_NE_LIB,BLUE,LIGHT);
    if(n->state==NE_SCAN){
        int step=286/(n->side+8);
        int start=240-step*n->side/2;
        box(d,94,82,292,292,16,WHITE);
        for(int y=0;y<n->side;y++)for(int x=0;x<n->side;x++){
            int bit=y*n->side+x;
            if(n->modules[bit/8]&(1u<<(bit%8)))
                box(d,start+x*step,start-12+y*step,step,step,0,0);
        }
        label(d,MB_NE_SCAN,240,405,LIGHT);
        label(d,MB_NE_SESSION,240,443,SOFT);
        return;
    }
    disk(d,240,207,55,red);disk(d,240,207,35,WHITE);disk(d,240,207,22,red);disk(d,240,207,7,WHITE);
    if(n->state==NE_ENTRY){
        label(d,MB_NE_OFF,240,308,LIGHT);
        btn(d,240,411,202,62,MB_PREFS,BLUE,LIGHT);
        return;
    }
    unsigned msg=n->state==NE_OFFLINE?MB_NE_OFF:n->state==NE_REQUEST?MB_NE_GET:
        n->state==NE_FETCH?(n->source==NE_SEARCH?MB_NE_SEARCHING:MB_NE_BUSY):n->state==NE_CONFIRM?MB_NE_CONFIRM:
        n->state==NE_EXPIRED?MB_NE_EXPIRED:n->state==NE_EMPTY?MB_NE_NONE:
        n->state==NE_INVALID?MB_NE_INVALID:n->state==NE_QR_FAIL?MB_NE_QR_FAIL:n->signed_in?MB_NE_LOADERR:MB_NE_FAIL;
    label(d,msg,240,308,LIGHT);
    if(n->state==NE_OFFLINE)btn(d,240,411,202,62,MB_PREFS,BLUE,LIGHT);
    else if(ne_can_request(n))
        btn(d,240,411,202,62,n->state==NE_INVALID?MB_NE_AGAIN:MB_NE_RETRY,red,WHITE);
    else label(d,MB_NE_SESSION,240,410,SOFT);
}
static mb_action_t ne_hit(const mb_view_t *v,int x,int y)
{
    const ne_view_t *n=&v->ne;
    if(x>=341 && x<453 && y>=17 && y<67)return ACT_BACK;
    if(ne_album_grid(n))return ne_album_hit(n,x,y);
    if(n->state==NE_ENTRY || (n->state==NE_LIBRARY && !n->signed_in)){
        if(n->state==NE_ENTRY && !n->entry_painted)return ACT_NONE;
        if(v->net.wifi!=VL_WIFI_UP)return x>=139 && x<341 && y>=380 && y<442?ACT_SETTINGS:ACT_NONE;
        if(x>=134 && x<346 && y>=324 && y<382)return n->state==NE_ENTRY?ACT_NE_RETRY:ACT_NE_LOGIN;
        if(x>=31 && x<229 && y>=258 && y<312)return ACT_NE_SOURCE_0+NE_SEARCH;
        if(x>=251 && x<449 && y>=258 && y<312)return ACT_NE_BLUEY;
        for(int i=0;i<4;i++){
            int dx=x-130-(i%2)*220,dy=y-148-(i/2)*70;
            if(dx>=-99 && dx<99 && dy>=-29 && dy<29)return (mb_action_t)(ACT_NE_SOURCE_0+NE_HOT+i);
        }
        return ACT_NONE;
    }
    if(n->state==NE_LIBRARY){
        if(y>=82 && y<126){
            if(x>=29 && x<133)return ACT_NE_SUBS;
            if(x>=139 && x<243)return ACT_NE_FM;
            if(x>=249 && x<343)return ACT_NE_BLUEY;
            if(x>=349 && x<453)return ACT_NE_LOGOUT;
        }
        for(int i=0;i<8;i++){
            int dx=x-130-(i%2)*220,dy=y-172-(i/2)*81;
            if(dx>=-99 && dx<99 && dy>=-34 && dy<34)return (mb_action_t)(ACT_NE_SOURCE_0+i);
        }
        return ACT_NONE;
    }
    if(n->state==NE_FIND){
        if(y>=201 && y<351 && x>=20 && x<460){
            unsigned r=(y-201)/50,col=(x-20)/44;
            if(r==2 && col==9)return ACT_WIFI_ERASE;
            unsigned c=mb_wifi_char(n->bank,r,col);
            if(c)return (mb_action_t)(ACT_WIFI_CHAR_0+c-32);
        }
        if(y>=355 && y<404 && x>=25 && x<455)return (mb_action_t)(ACT_WIFI_BANK_0+(x-25)/109);
        if(y>=412 && y<465){
            if(x>=26 && x<150)return ACT_BACK;
            if(x>=160 && x<319)return ACT_WIFI_CHAR_0;
            if(x>=331 && x<454 && n->keyword[strspn(n->keyword," ")])return ACT_NE_FIND;
        }
        return ACT_NONE;
    }
    if((n->signed_in || ne_public(n->source)) && x>=30 && x<146 && y>=80 && y<126)return ACT_NE_MENU;
    if(n->queue){
        if(n->state>NE_READY && x>=335 && x<450 && y>=79 && y<124)return ACT_NE_QUEUE;
        if(x>=28 && x<452 && y>=133 && y<403 && (y-133)%54<48){
            int i=(y-133)/54;
            if(n->page*NE_ROWS+i<n->count)return (mb_action_t)(ACT_NE_ROW_0+i);
        }
        if(y>=407 && y<457){
            if(x>=28 && x<160 && (n->page || n->batch))return ACT_NE_PREV;
            if(x>=320 && x<452 && (n->more || (n->page+1)*NE_ROWS<n->count))return ACT_NE_NEXT;
        }
        return ACT_NONE;
    }
    if(x>=139 && x<341 && y>=380 && y<442){
        if(n->state==NE_OFFLINE)return ACT_SETTINGS;
        if(ne_can_request(n))return ACT_NE_RETRY;
    }
    return ACT_NONE;
}
