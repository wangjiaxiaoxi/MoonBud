/* Original, screen-native vector app icons and a visual-only Pinyin app. */
#include "pinyin_data.h"
_Static_assert(sizeof(mb_tone_n)==MB_PIN_TONES && sizeof(mb_tone_levels)==MB_PIN_TONES*3,"tone table");
_Static_assert(MB_PIN_MARK_23==MB_PIN_MARK_0+MB_PIN_FINALS*MB_PIN_TONES-1,"pinyin card range");
static const uint16_t app_accent[]={MINT,HONEY,RGB(0xC8B4FF),SUNSET,RGB(0x8FC7FF),RGB(0xAEEB9B)};
#include "launcher_icons.h"
static void phone_sky(painter *d)
{
    // Dither the night sky in RGB565 without storing a wallpaper bitmap.
    static const unsigned char pattern[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    for(int y=0;y<480;y++){
        uint16_t sky[4];
        for(int j=0;j<4;j++){
            unsigned t=pattern[y&3][j]*16;
            int h=min(y,340);
            sky[j]=(uint16_t)((1+((h*4+t)>>8))<<11 | (5+((h*9+t)>>8))<<5 | (5+((h*8+t)>>8)));
        }
        uint16_t *dst=d->p+y*MB_W;
        for(int x=0;x<MB_W;x++)dst[x]=sky[x&3];
    }
    static const int stars[][3]={{32,101,2},{154,65,3},{311,112,4},{448,220,2},
        {172,221,2},{32,276,3},{313,279,2},{145,144,2},{447,88,3},{25,215,1}};
    for(unsigned j=0;j<sizeof stars/sizeof *stars;j++)
        star(d,stars[j][0],stars[j][1],stars[j][2],RGB(0x8A9CCC));
    // Three ridges fade into the dock, below the labels.
    for(int x=0;x<480;x++){
        int h=x-22,k=x-468;
        int a=321+h*h/1780,b=319+k*k/1690,c=352+(x-240)*(x-240)/1430;
        for(int y=min(a,min(b,c));y<480;y++)
            d->p[y*MB_W+x]=y>=c?RGB(0x0A1B33):y>=a?RGB(0x153451):RGB(0x1F4860);
    }
}
// Keep the SVG raster cache outside internal DMA and TLS memory.
/* The atlas keeps the hidden music box at slot 1 for future use. */
enum { PHONE_ICONS=3*(7*82*82+4*58*58) };
_Static_assert(MB_ICON_BYTES==PHONE_ICONS+768+300*256,"launcher atlas shape");
static void radio_moon(painter *d,const uint8_t *atlas)
{
    if(!atlas)return;
    const uint8_t *pal=atlas+PHONE_ICONS,*index=pal+768;
    for(int j=0;j<256;j++)for(int i=0;i<300;i++){
        const uint8_t *color=pal+3*(*index++);
        unsigned a=color[2];
        if(!a)continue;
        uint16_t *p=d->p+(66+j)*480+155+i;
        uint32_t fg=color[0]|color[1]<<8,bg=*p;
        if(a==32){*p=fg;continue;}
        fg=(fg|(fg<<16))&0x07e0f81fu;
        bg=(bg|(bg<<16))&0x07e0f81fu;
        uint32_t out=((bg*(32-a)+fg*a)>>5)&0x07e0f81fu;
        *p=(uint16_t)(out|(out>>16));
    }
}
static const uint8_t *phone_atlas(void)
{
#ifdef ESP_PLATFORM
    static uint8_t *pixels;
    if(!pixels)pixels=heap_caps_malloc(MB_ICON_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!pixels)return NULL;
#else
    static uint8_t pixels[MB_ICON_BYTES];
#endif
    static bool ready;
    if(!ready){
        z_stream z={0};
        if(inflateInit(&z)!=Z_OK)return NULL;
        z.next_in=(Bytef *)mb_icon_data;z.avail_in=sizeof mb_icon_data;
        z.next_out=pixels;z.avail_out=MB_ICON_BYTES;
        ready=inflate(&z,Z_FINISH)==Z_STREAM_END && !z.avail_in && !z.avail_out;
        inflateEnd(&z);
    }
    return ready?pixels:NULL;
}
static void phone_icon(painter *d,const uint8_t *atlas,int id,int x,int y)
{
    int size=id<7?82:58;
    if(!atlas){
        disk(d,x,y,size/2,BLUE);
        star(d,x,y,size/4,MINT);
        return;
    }
    int offset=id<7?id*82*82:7*82*82+(id-7)*58*58;
    const uint8_t *p=atlas+3*offset;
    for(int j=0;j<size;j++){
        uint16_t *dst=d->p+(y-size/2+j)*MB_W+x-size/2;
        for(int i=0;i<size;i++,p+=3){
            unsigned a=p[2];
            if(!a)continue;
            uint32_t fg=p[0]|(p[1]<<8);
            if(a==32){dst[i]=fg;continue;}
            uint32_t bg=dst[i];
            bg=(bg|(bg<<16))&0x07e0f81fu;
            fg=(fg|(fg<<16))&0x07e0f81fu;
            uint32_t out=((bg*(32-a)+fg*a)>>5)&0x07e0f81fu;
            dst[i]=(uint16_t)(out|(out>>16));
        }
    }
}
static void phone_dock(painter *d,const uint8_t *atlas)
{
    if(d->court)glass(d,240,410,440,108,32,IVORY);
    else{
        panel(d,20,357,440,106,32,RGB(0x34516A));
        panel(d,21,358,438,104,31,DARK);
    }
    for(int i=0;i<DESK_FIXED;i++){
        int slot=i==0?0:i+1;
        if(d->court)court_image(d,6+i,dock_x(i),396);
        else phone_icon(d,atlas,7+slot,dock_x(i),398);
        label(d,MB_PHONE_DOCK_0+slot,dock_x(i),444,d->court?COCOA:WHITE);
    }
}
static void desktop(painter *d,const mb_view_t *v)
{
    bool second=v->desk_second;
    if(!d->court)phone_sky(d);
    status_parts(d,v,99,381,33);
    uint16_t wifi=d->court?COCOA:v->net.wifi==VL_WIFI_UP?MINT:SOFT;
    for(int r=15;r>=8;r-=7)for(int k=-r*3/4;k<=r*3/4;k++)
        disk(d,359+k,42-r+k*k/(2*r),2,wifi);
    disk(d,359,42,2,wifi);
    if(v->net.wifi!=VL_WIFI_UP)for(int k=-9;k<=9;k++)disk(d,359+k,34+k,1,d->court?BRICK:SUNSET);
    if(second && mb_tv_valid(&v->tv))tv_entry(d);
    else{
        disk(d,201,34,10,d->court?RGB(0xD68722):HONEY);disk(d,205,30,9,d->court?IVORY:INK);star(d,210,28,5,d->court?JADE:MINT);
        label(d,second?MB_PHONE_KIDS:MB_PHONE_HOME,251,34,d->court?COCOA:LIGHT);
        panel(d,222,54,36,3,1,RGB(0x48637D));
    }
    const uint8_t *atlas=second || !d->court?phone_atlas():NULL;
    if(second)radio_moon(d,atlas);
    for(int i=0;i<(second?1:DESK_APPS);i++){
        int id=second?1:i==1?6:i;
        int cy=desk_y(i)+(v->mini.owner?mini_dy(i):0);
        if(d->court && !second){
            glass(d,desk_x(i),cy,88,88,24,IVORY);
            court_image(d,i,desk_x(i),cy);
        }else phone_icon(d,atlas,id,desk_x(i),cy);
        label(d,MB_PHONE_APP_0+id,desk_x(i),cy+60,d->court?COCOA:WHITE);
    }
    if(!v->mini.owner){
        panel(d,second?244:217,DESK_FOOT-4,19,8,4,d->court?COCOA:MINT);
        disk(d,second?227:253,DESK_FOOT,4,d->court?RGB(0xA58A73):SOFT);
    }
    phone_dock(d,atlas);
}
static void pinyin_menu(painter *d)
{
    label(d,MB_APP_PIN,240,42,LIGHT);
    label(d,MB_PIN_TIP,240,82,SOFT);
    for(unsigned i=0;i<MB_PIN_FINALS;i++){
        int x=96+144*(i%3),y=175+162*(i/3);
        box(d,x-60,y-64,120,128,24,DARK);
        label(d,MB_PIN_LETTER_0+i,x,y,app_accent[i]);
    }
    label(d,MB_PIN_NOAUDIO,240,440,SOFT);
}
static void trajectory(painter *d,unsigned tone)
{
    const int x0=264,x1=416,top=132,dy=18;
    const uint16_t c=app_accent[(tone+1)%6];
    for(int j=0;j<5;j++)row(d,x0-5,top+j*dy,x1-x0+11,BLUE);
    unsigned n=mb_tone_n[tone];
    for(unsigned i=0;i+1<n;i++){
        int a=x0+(x1-x0)*(int)i/((int)n-1);
        int b=x0+(x1-x0)*(int)(i+1)/((int)n-1);
        int u=top+(5-(int)mb_tone_levels[tone][i])*dy;
        int v=top+(5-(int)mb_tone_levels[tone][i+1])*dy;
        for(int x=a;x<=b;x++)disk(d,x,u+(v-u)*(x-a)/(b-a),3,c);
    }
    for(unsigned i=0;i<n;i++)
        disk(d,x0+(x1-x0)*(int)i/((int)n-1),top+(5-(int)mb_tone_levels[tone][i])*dy,6,c);
}
static void pinyin_card(painter *d,const mb_view_t *v)
{
    unsigned i=v->pin_final,t=v->pin_tone;
    label(d,MB_APP_PIN,240,42,LIGHT);
    btn(d,396,42,116,49,MB_PIN_PICK,BLUE,LIGHT);
    box(d,30,84,420,211,30,DARK);
    label(d,MB_PIN_MARK_0+i*4+t,145,177,LIGHT);
    label(d,MB_PIN_DEMO,340,106,SOFT);
    trajectory(d,t);
    label(d,MB_PIN_CUE_0+t,340,233,app_accent[(t+1)%6]);
    label(d,MB_PIN_MOUTH_0+i,240,270,SOFT);
    label(d,MB_PIN_EX_0+i*4+t,240,i==5?326:343,LIGHT);
    if(i==5)label(d,MB_PIN_U_NOTE_0+t,240,360,SOFT);
    for(unsigned j=0;j<MB_PIN_TONES;j++)
        btn(d,75+110*j,422,98,64,MB_PIN_TONE_0+j,j==t?MINT:BLUE,j==t?INK:LIGHT);
}
