/* Warm theme. Immutable indexed art in PSRAM, live controls in RGB565. */
#include "courtyard_art.inc"
#define COCOA RGB(0x30221E)
#define WALNUT RGB(0x614C40)
#define JADE RGB(0x005B54)
#define AMBER RGB(0x89410A)
#define BRICK RGB(0x942B23)
#define IVORY RGB(0xFFF8EB)
enum { WALL_BYTES=160*160+192, TILE_BYTES=86*86+96, DOCK_BYTES=82*62+80 };
_Static_assert(COURT_SIZE==WALL_BYTES+6*TILE_BYTES+3*DOCK_BYTES,"courtyard asset layout");
static const uint8_t *court_atlas(void)
{
#ifdef ESP_PLATFORM
    static uint8_t *data;
    if(!data)data=heap_caps_malloc(COURT_SIZE,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!data)return NULL;
#else
    static uint8_t data[COURT_SIZE];
#endif
    static bool ready;
    if(!ready){
        z_stream z={0};
        if(inflateInit(&z)!=Z_OK)return NULL;
        z.next_in=(Bytef *)court_z;z.avail_in=sizeof court_z;
        z.next_out=data;z.avail_out=COURT_SIZE;
        ready=inflate(&z,Z_FINISH)==Z_STREAM_END && !z.avail_in && !z.avail_out;
        inflateEnd(&z);
    }
    return ready?data:NULL;
}
static uint16_t court_pixel(const uint8_t *art,unsigned off,unsigned index)
{
    const uint8_t *p=art+2*art[off+index];
    return p[0]|(p[1]<<8);
}
static uint16_t tint(uint16_t a,uint16_t b,unsigned strength)
{
    uint32_t u=(a|((uint32_t)a<<16))&0x07e0f81fu;
    uint32_t v=(b|((uint32_t)b<<16))&0x07e0f81fu;
    uint32_t k=((u*(32-strength)+v*strength)>>5)&0x07e0f81fu;
    return (uint16_t)(k|(k>>16));
}
static void courtyard(painter *d)
{
    for(int y=0;y<160;y++){
        uint16_t *line=d->p+1440*y;
        for(int x=0;x<160;x++){
            int i=y*160+x;
            uint16_t a=court_pixel(d->court,192,i);
            uint16_t b=x==159?a:court_pixel(d->court,192,i+1);
            line[x*3]=a;line[x*3+1]=tint(a,b,11);line[x*3+2]=tint(a,b,21);
        }
        if(y)for(int x=0;x<480;x++){
            uint16_t a=line[x-1440],b=line[x];
            line[x-960]=tint(a,b,11);line[x-480]=tint(a,b,21);
        }
    }
    for(int i=478;i<480;i++)memcpy(d->p+480*i,d->p+480*477,960);
}
static int glass_inset(int j,int h,int r)
{
    int dy=max(0,r-min(j,h-1-j)-1),i=0;
    while(i<r && (r-i)*(r-i)+dy*dy>r*r)i++;
    return i;
}
static void glass(painter *d,int cx,int cy,int w,int h,int r,uint16_t tone)
{
    int x=cx-w/2,y=cy-h/2;
    if(x<0 || y<0 || x+w+4>480 || y+h+7>480)return;
    r=min(r,min(w,h)/2);
    for(int j=0;j<h;j++){
        int m=glass_inset(j,h,r);
        uint16_t *p=d->p+(y+j+6)*480+x+3;
        for(int i=m;i<w-m;i++)p[i]=tint(p[i],RGB(0x744523),min(6,min(i-m+1,w-m-i)));
    }
    for(int j=0;j<h;j++){
        uint16_t *p=d->p+(y+j)*480+x;
        int m=glass_inset(j,h,r);
        int dist=min(j,h-1-j);
        uint16_t fill=tint(tone,WHITE,j<h/2?18-34*j/h:1);
        if(j>h/2)fill=tint(fill,RGB(0xC78757),(j-h/2)*15/h);
        for(int i=m;i<w-m;i++){
            int k=min(dist,min(i-m,w-1-m-i));
            uint16_t a=tint(p[i],fill,tone==IVORY?22:29);
            if(k==0)a=tint(a,WHITE,29);
            else if(k<5)a=tint(a,WHITE,(5-k)*(j<h/2?5:3));
            p[i]=a;
        }
    }
}
static void court_image(painter *d,int slot,int cx,int cy)
{
    bool dock=slot>=6;
    int w=dock?82:86,h=dock?62:86;
    const uint8_t *a=d->court+WALL_BYTES+(dock?6*TILE_BYTES+(slot-6)*DOCK_BYTES:slot*TILE_BYTES);
    for(int y=0;y<h;y++){
        int m=glass_inset(y,h,dock?26:23);
        uint16_t *p=d->p+(cy+y-h/2)*480+cx-w/2;
        for(int x=m;x<w-m;x++){
            uint16_t color=court_pixel(a,dock?80:96,y*w+x);
            int edge=min(min(x-m,w-1-m-x),min(y,h-1-y));
            p[x]=dock && edge<5?tint(p[x],color,edge*6):color;
        }
    }
}
