/* Integer-only whole-body character renderer. Transforms map signed Q8
 * normalized coordinates; only visible core parts are painted. */
#include "role.h"
#include "role_data.h"
_Static_assert(sizeof(ch_assets)/sizeof(ch_assets[0])==MB_ROLE_ANIMALS,"six animal vector assets");
typedef struct { int sx,sy,ox,oy; } ch_matrix;
typedef struct { int x,y; } ch_pixel;
static const ch_key_t ch_neutral={0,0,0,256,256};
unsigned mb_role_duration(unsigned id){return id==MB_ROLE_FACE?1300:id<MB_ROLE_ANIMALS?ch_assets[id].duration:0;}

static int move_lerp(int a,int b,int t,int whole){return a+(b-a)*t/whole;}
static ch_key_t ch_at(const ch_track_t tr,unsigned ms,int gain)
{
    const ch_key_t *p=ch_keys+tr.first;
    unsigned i=0;
    while(i+1<tr.count && ms>=p[i+1].ms)++i;
    ch_key_t k=p[i];
    if(i+1<tr.count){
        ch_key_t n=p[i+1];int span=n.ms-k.ms,t=(int)ms-k.ms;
        k.dx=move_lerp(k.dx,n.dx,t,span);k.dy=move_lerp(k.dy,n.dy,t,span);
        k.sx=move_lerp(k.sx,n.sx,t,span);k.sy=move_lerp(k.sy,n.sy,t,span);
    }
    k.dx=k.dx*gain/256;k.dy=k.dy*gain/256;
    k.sx=256+((int)k.sx-256)*gain/256;k.sy=256+((int)k.sy-256)*gain/256;
    return k;
}
static ch_matrix ch_local(ch_key_t k,int x,int y)
{
    return (ch_matrix){k.sx,k.sy,x*(256-(int)k.sx)+256*k.dx,y*(256-(int)k.sy)+256*k.dy};
}
static ch_matrix ch_combine(ch_matrix p,ch_matrix c)
{
    return (ch_matrix){p.sx*c.sx/256,p.sy*c.sy/256,
                       p.ox+p.sx*c.ox/256,p.oy+p.sy*c.oy/256};
}
static void ch_ellipse(painter *d,int x0,int y0,int x1,int y1,uint16_t col)
{
    int cx=(x0+x1)/2,cy=(y0+y1)/2,rx=max(1,(x1-x0)/2),ry=max(1,(y1-y0)/2);
    int t=rx;int64_t a=(int64_t)rx*rx,b=(int64_t)ry*ry,total=a*b;
    for(int y=0;y<=ry;y++){
        int64_t allowed=total-a*y*y;
        while(t>0 && b*t*t>allowed)--t;
        row(d,cx-t,cy+y,t*2+1,col);
        if(y)row(d,cx-t,cy-y,t*2+1,col);
    }
}
static void ch_poly(painter *d,const ch_pixel *p,unsigned count,uint16_t col)
{
    int lo=p[0].y,hi=lo;
    for(unsigned i=1;i<count;i++){lo=min(lo,p[i].y);hi=max(hi,p[i].y);}
    lo=max(lo,0);hi=min(hi,MB_H-1);
    for(int y=lo;y<=hi;y++){
        int xs[16];unsigned n=0;
        for(unsigned i=0,j=count-1;i<count;j=i++){
            int a=p[i].y,b=p[j].y;
            if((a<=y && b>y)||(b<=y && a>y)){
                int x=p[i].x+(p[j].x-p[i].x)*(y-a)/(b-a);
                unsigned k=n++;
                while(k && xs[k-1]>x){xs[k]=xs[k-1];--k;}
                xs[k]=x;
            }
        }
        for(unsigned i=0;i+1<n;i+=2)row(d,xs[i],y,xs[i+1]-xs[i]+1,col);
    }
}
static void ch_ink(painter *d,ch_shape_t s,ch_matrix m,int x,int y,int zoom)
{
    if(s.count<2 || s.count>16 || (s.kind==2 && s.count<3))return;
    const ch_xy_t *coords=ch_points+s.first;
    ch_pixel p[16]={0};
    for(unsigned i=0;i<s.count;i++){
        p[i]=(ch_pixel){x+(coords[i].x*m.sx+m.ox)*zoom/65536,
                        y+(coords[i].y*m.sy+m.oy)*zoom/65536};
    }
    if(s.kind==0)ch_ellipse(d,p[0].x,p[0].y,p[1].x,p[1].y,s.color);
    else if(s.kind==1){
        int w=p[1].x-p[0].x+1,h=p[1].y-p[0].y+1;
        int radius=min(s.radius*zoom/256,min(w,h)/2);
        box(d,p[0].x,p[0].y,w,h,radius,s.color);
    }else ch_poly(d,p,s.count,s.color);
}
static void character(painter *d,unsigned id,mb_role_motion_t motion,unsigned ms,bool mouth,
                      bool reduced,int x,int y,int zoom)
{
    if(id>=MB_ROLE_ANIMALS)return;
    const ch_asset_t *a=&ch_assets[id];
    ch_key_t body=ch_neutral,keys[16];
    ch_matrix mat[16];uint32_t done=0;
    for(unsigned i=0;i<a->count;i++)keys[i]=ch_neutral;
    bool blink=false;
    if(motion>=ROLE_HELLO){
        int gain=motion==ROLE_HELLO?172:motion==ROLE_PLAY?256:181;
        if(reduced)gain=gain*115/256;
        for(unsigned j=0;j<a->tracks;j++){
            ch_track_t t=ch_tracks[a->track+j];
            ch_key_t k=ch_at(t,ms,gain);
            if(t.part==255)body=k;
            else keys[t.part]=k;
        }
    }else if(motion==ROLE_HEAR){
        body.dx=3;
        keys[a->head].dx=3;
        keys[a->head].sy=257;
        keys[a->head].dy=(ms<800?ms:1600-ms)/200;
    }else if(motion==ROLE_THINK){
        keys[a->head]=ch_at(ch_life[1],ms,256);
        blink=!reduced && ms>=1430 && ms<1550;
    }else if(motion==ROLE_SPEAK){
        body.sy=ms==300?251:ms==200?254:ms==100?258:256;
    }else{
        body=ch_at(ch_life[0],ms,256);
        blink=!reduced && ms>=5200 && ms<5340;
    }
    ch_matrix rootmat=ch_local(body,128,228);
    for(unsigned pass=0;pass<a->count;pass++){
        for(unsigned i=0;i<a->count;i++){
            uint32_t one=1u<<i;
            if(done&one)continue;
            ch_part_t p=ch_parts[a->first+i];
            if(p.parent!=255 && !(done&(1u<<p.parent)))continue;
            mat[i]=ch_combine(p.parent==255?rootmat:mat[p.parent],ch_local(keys[i],p.px,p.py));
            done|=one;
        }
        if(done==(1u<<a->count)-1u)break;
    }
    for(unsigned i=0;i<a->count;i++){
        ch_part_t p=ch_parts[a->first+i];
        if(!(done&(1u<<i)) || (p.gate==1 && blink) || (p.gate==2 && !blink) ||
           (p.gate==3 && mouth) || (p.gate==4 && !mouth))continue;
        for(unsigned j=0;j<p.count;j++)ch_ink(d,ch_shapes[p.first+j],mat[i],x,y,zoom);
    }
}
static void role_picker(painter *d,const mb_view_t *v)
{
    label(d,MB_ROLE_PICK_TITLE,240,42,LIGHT);
    btn(d,397,42,112,49,MB_BACK,BLUE,LIGHT);
    const mb_role_t *r=&v->role;
    if(r->save_error)label(d,MB_NOSAVE,241,67,SUNSET);
    for(unsigned i=0;i<MB_ROLE_ANIMALS;i++){
        int x=96+144*(i%3),y=210+134*(i/3);
        bool chosen=r->selected==i;
        box(d,x-61,y-59,122,118,21,chosen?BLUE:DARK);
        character(d,i,ROLE_IDLE,0,false,true,x-49,y-57,98);
        label(d,MB_ROLE_NAME_0+i,x,y+39,chosen?MINT:LIGHT);
    }
    bool chosen=r->selected==MB_ROLE_FACE;
    box(d,31,80,418,60,21,chosen?BLUE:DARK);
    box(d,66,101,76,21,10,RGB(0x8DAFCA));
    box(d,73,91,62,41,17,LIGHT);
    box(d,78,96,52,31,13,INK);
    disk(d,92,110,5,MINT);disk(d,116,110,5,MINT);
    box(d,100,117,8,3,1,MINT);
    disk(d,101,88,4,MINT);disk(d,107,87,4,MINT);
    label(d,MB_MASK_NAME,242,98,chosen?MINT:LIGHT);
    label(d,MB_MASK_ONLY,273,122,SOFT);
    btn(d,240,440,338,46,r->reduced?MB_ROLE_REDUCED:MB_ROLE_MOTION,r->reduced?MINT:BLUE,
        r->reduced?INK:LIGHT);
}
static void role_home(painter *d,const mb_view_t *v)
{
    const mb_role_t *r=&v->role;
    const uint16_t accent=ch_assets[r->selected].accent;
    box(d,16,80,448,307,50,DARK);
    box(d,29,90,422,286,45,d->warm_ui?IVORY:RGB(0x162546));
    ch_ellipse(d,91,350,390,374,d->warm_ui?RGB(0xD6BD9E):RGB(0x253E5C));
    star(d,82,146,12,SOFT);
    star(d,397,288,10,accent);
    if(r->motion==ROLE_THINK){
        for(int i=0;i<3;i++)disk(d,63+i*20,208,r->ms/600==(unsigned)i?5:3,SOFT);
    }
    if(r->motion==ROLE_HEAR){
        // A listening cue, independent of microphone amplitude.
        for(int i=0;i<5;i++){
            int phase=(r->ms+200*i)%1600;
            int height=8+min(phase,1600-phase)/40;
            box(d,51+i*9,211-height/2,5,height,2,MINT);
        }
    }
    if(r->motion==ROLE_CHEER)star(d,365,151,16,accent);
    character(d,r->selected,r->asking?ROLE_HELLO:(mb_role_motion_t)r->motion,r->ms,r->mouthing,r->reduced,64,61,352);
}
