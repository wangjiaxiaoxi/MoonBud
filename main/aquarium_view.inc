/* Bounded integer aquarium. Applies the prism transform before rasterizing,
 * so black stays black and there is no extra 480×480 pixel scratch buffer. */
#include "aquarium.h"
#include "aquarium_data.h"
typedef struct {
    const mb_view_t *view;
    bool prism;
    int offset_x,offset_y,extent;
} aq_canvas;
static ch_pixel aq_point(aq_canvas c,int x,int y)
{
    if(c.prism)mb_aq_project(&x,&y,c.view->pref);
    return (ch_pixel){c.offset_x+x*c.extent/480,c.offset_y+y*c.extent/480};
}
static int aq_wave(uint64_t time,unsigned period)
{
    unsigned t=(unsigned)(time%period)*1024/period;
    return t<512?(int)t-256:768-(int)t;
}
static uint16_t aq_color(unsigned i)
{
    const uint16_t palette[]={MINT,HONEY,0xfbda};
    return palette[i%3];
}
/* Use the pose at touch time, so a swimming fish cannot cross into
 * the hit area halfway through another fish's response. */
static void aq_dodge(const mb_aq_t *s,int cx,int cy,int *x,int *y)
{
    int dx=cx-s->ripple_x,dy=cy-s->ripple_y;
    if(dx*dx+2*dy*dy>48*48)return;
    int t=s->dart;
    int strength=t<=4?t*9:(16-t)*(16-t)/4;
    int sign=cx<109?1:cx>371?-1:dx<0?-1:1;
    *x=max(69,min(411,*x+sign*strength));
    *y+=(*y>310 || (*y>151 && dy<0)?-1:1)*strength/2;
}
static void aq_custom(painter *d,aq_canvas c)
{
    const mb_aq_t *s=&c.view->aq;
    const mb_sketch_t *f=&c.view->fish;
    if(!f->marked)return;
    unsigned t=(unsigned)(((uint64_t)s->frame*2+160)%640);
    int x=80+(int)(t>320?640-t:t);
    int y=280+(s->calm?0:aq_wave(s->frame,80)/18);
    if(s->dart && !c.prism){
        int old=(t+640-2*(s->dart-1))%640;
        aq_dodge(s,80+(old>320?640-old:old),280+aq_wave(s->frame-s->dart+1,80)/18,&x,&y);
    }
    if(s->food)y-=2*min(s->food,22-s->food);
    int wag=s->calm?0:aq_wave(s->frame,12);
    for(int j=0;j<20;j++)for(int i=0;i<32;i++){
        if(!(f->row[j]&(UINT32_C(1)<<i)))continue;
        ch_pixel q=aq_point(c,x+(t>=320?-2:2)*(i-16),y+2*(j-10)+max(0,14-i)*wag/840);
        disk(d,q.x,q.y,c.extent<480?1:2,aq_color(f->color));
    }
}
static void aq_fish(painter *d,aq_canvas c,const aq_profile_t *p,unsigned lane)
{
    const mb_aq_t *s=&c.view->aq;
    const aq_species_t *f=&aq_species[p->id[lane]];
    uint64_t tm=(uint64_t)s->frame*MB_AQ_STEP_MS;
    unsigned span=(p->hi-p->lo)*10;
    unsigned start=f->start*span/256;
    if(f->direction<0)start=2*span-start;
    unsigned t=(start+(uint64_t)s->frame*f->speed)%(2*span);
    bool left=t>=span;
    int x=p->lo+(int)(left?2*span-t:t)/10;
    int y=p->y[lane];
    int edge=min(x-p->lo,p->hi-x);
    int turn=min(256,172+edge*12);
    if(!s->calm)y+=f->bob_px*aq_wave(tm+f->bias,f->bob_period)/256;
    if(s->food && s->food<17){
        int dfood=240-x;
        if(dfood>-76 && dfood<76)x+=dfood*min(s->food,17-s->food)/43;
        y-=min(s->food,17-s->food);  /* Briefly rise towards the falling food. */
    }
    const int scale=c.prism?f->prism_scale:f->normal_scale;
    int tail=s->calm?0:aq_wave(tm+f->bias,f->tail_period);
    if(s->dart && !c.prism){
        uint64_t frame=s->frame-(s->dart-1);
        unsigned old=(start+frame*f->speed)%(2*span);
        int cx=p->lo+(int)(old>=span?2*span-old:old)/10;
        int cy=p->y[lane]+f->bob_px*aq_wave(frame*MB_AQ_STEP_MS+f->bias,f->bob_period)/256;
        aq_dodge(s,cx,cy,&x,&y);
        if(abs(cx-s->ripple_x)<48 && abs(cy-s->ripple_y)<34)tail=aq_wave(tm,300);
    }
    for(unsigned i=0;i<f->n;i++){
        aq_shape_t sh=aq_shapes[f->shape+i];
        if(sh.n<2 || sh.n>16)continue;
        ch_pixel out[16]={0};
        for(unsigned j=0;j<sh.n;j++){
            const aq_pt_t q=aq_points[sh.xy+j];
            int ax=q.x,ay=q.y;
            if(sh.tail){
                ax+=((int)q.x-sh.px)*tail/1370;
                ay+=((int)q.x-sh.px)*tail/1900;
            }
            out[j]=aq_point(c,x+(left?-1:1)*(ax-32)*scale*turn/65536,y+(ay-20)*scale/256);
        }
        const uint16_t col=c.prism?sh.prism:sh.normal;
        if(sh.poly) ch_poly(d,out,sh.n,col);
        else ch_ellipse(d,min(out[0].x,out[1].x),min(out[0].y,out[1].y),
                        max(out[0].x,out[1].x),max(out[0].y,out[1].y),col);
    }
}
#include "betta_view.inc"
static void aq_pellets(painter *d,aq_canvas c)
{
    const mb_aq_t *s=&c.view->aq;
    if(!s->food)return;
    unsigned n=c.prism?2:3;
    for(unsigned i=0;i<n;i++){
        int x=240+((int)i*2+1-(int)n)*12;
        int y=(c.prism?154:135)+2*s->food+(int)i*7;
        ch_pixel p=aq_point(c,x,y);
        int r=max(1,(c.prism?3:4)*c.extent/480);
        disk(d,p.x,p.y,r,c.prism?AQ_PELLET_PRISM:AQ_PELLET_NORMAL);
    }
}
static void aqua_ripple(painter *d,int cx,int cy,int radius,uint16_t col)
{
    int x=radius;
    for(int y=0;y<=radius;y++){
        while(x>0 && x*x+y*y>radius*radius)--x;
        int px[]={-x,x,-x,x,-y,y,-y,y};
        int py[]={-y,-y,y,y,-x,-x,x,x};
        for(unsigned i=0;i<8;i++){
            int bx=cx+px[i],by=cy+py[i];
            if(bx>=22 && bx<458 && by>=80 && by<386)disk(d,bx,by,1,col);
        }
    }
}
#include "water_art.inc"
static void aq_scenery(painter *d,const mb_view_t *v)
{
    bool summer=v->aquarium_scene==2;
    const uint8_t *art=summer?summer_art:reef_art;
    const uint16_t *colors=summer?summer_colors:reef_colors;
    unsigned tick=v->aq.frame*(v->aq.calm?1u:3u);
    for(int j=0;j<310;j++){
        int edge=max(0,abs(j-155)-121);
        int inset=34;
        while(inset>0 && edge*edge+(35-inset)*(35-inset)<=34*34)inset--;
        int shift=silk_wave(tick*6+j*19)/155;
        int gain=summer?188:211;
        for(int i=inset;i<450-inset;i+=2){
            unsigned addr=(j/2)*225+clamp(i+shift,0,449)/2;
            uint16_t col=silk_light(colors[art[addr]],gain);
            int p=(77+j)*480+15+i;
            d->p[p]=d->p[p+1]=col;
        }
    }
    for(unsigned i=0;i<18;i++){
        int x=44+(i*173+i*i*13)%390+silk_wave(tick*4+i*101)/19;
        int y=359-(int)((i*139+tick/(3+i%3))%246);
        if(summer)disk(d,x,y,i%2+1,RGB(0xffdca5));
        else aqua_ripple(d,x,y,2+i%4,RGB(0x69bcc7));
    }
}
static void aqua_scene(painter *d,const mb_view_t *v,bool optical,int x,int y,int extent)
{
    const aq_canvas c={v,optical,x,y,extent};
    const aq_profile_t *p=&aq_profiles[optical];
    const mb_aq_t *s=&v->aq;
    if(!optical && v->aquarium_scene)aq_scenery(d,v);
    else if(!optical && !v->betta){
        box(d,15,77,450,310,34,p->bg);
        box(d,24,320,432,58,22,AQ_NORMAL_FLOOR);
        row(d,28,324,424,AQ_NORMAL_GRID);
        for(unsigned i=0;i<6;i++){
            int bx=45+i*74;
            int by=106+(i*61+3*(s->frame%900))%194;
            // Tiny muted circles, confined to water. No bright flashes.
            aqua_ripple(d,bx,by,2+(i%3),AQ_NORMAL_GRID);
        }
    }
    if(v->betta){
        if(!optical && !v->aquarium_scene)silk_water(d,s);
        aq_betta(d,c);
    }
    else{
        for(unsigned i=0;i<p->n;i++)aq_fish(d,c,p,i);
        aq_custom(d,c);
    }
    aq_pellets(d,c);
    if(!optical && s->ripple && !s->calm){
        unsigned level=s->ripple<=2?3:s->ripple<=4?2:1;
        aqua_ripple(d,s->ripple_x,s->ripple_y,7+5*(s->ripple-1),mix(p->bg,AQ_RIPPLE,level));
    }
}
static void aquarium_view(painter *d,const mb_view_t *v)
{
    if(v->aq.drawing){
        const mb_sketch_t *f=&v->aq.draft;
        label(d,MB_AQ_DRAW,240,42,LIGHT);
        btn(d,393,42,124,50,MB_BACK,BLUE,LIGHT);
        label(d,MB_AQ_HINT,240,93,SOFT);
        box(d,36,112,408,256,16,DARK);
        for(int j=0;j<20;j++)for(int i=0;i<32;i++){
            int x=54+12*i,y=126+12*j;
            if(f->row[j]&(UINT32_C(1)<<i))disk(d,x,y,7,aq_color(f->color));
            else if(!(i%2 || j%2))disk(d,x,y,1,BLUE);
        }
        btn(d,73,424,102,60,MB_AQ_CLEAR,BLUE,LIGHT);
        for(unsigned i=0;i<3;i++){
            int x=158+56*i;
            if(f->color==i){disk(d,x,424,24,LIGHT);disk(d,x,424,21,INK);}
            disk(d,x,424,17,aq_color(i));
        }
        btn(d,380,424,152,60,MB_AQ_RELEASE,f->marked?MINT:DARK,f->marked?INK:SOFT);
        return;
    }
    btn(d,240,42,164,50,MB_AQ_DRAW,MINT,INK);
    btn(d,393,42,124,50,MB_AQ_SETUP,BLUE,LIGHT);
    aqua_scene(d,v,false,0,0,480);
    btn(d,92,110,112,46,MB_AQ_SCENE+v->aquarium_scene,BLUE,LIGHT);
    btn(d,388,110,112,46,v->betta?MB_AQ_SCHOOL:MB_AQ_BETTA,BLUE,LIGHT);
    btn(d,90,427,128,60,v->aq.paused?MB_AQ_RESUME:MB_PAUSE,v->aq.paused?HONEY:BLUE,
        v->aq.paused?INK:LIGHT);
    bool can_feed=!v->aq.paused && !v->aq.cooldown;
    btn(d,240,427,148,60,MB_AQ_FEED,can_feed?MINT:DARK,can_feed?INK:SOFT);
    btn(d,390,427,130,60,v->aq.calm?MB_AQ_SOFT:MB_AQ_LIVELY,BLUE,LIGHT);
}
static void aquarium_setup(painter *d,const mb_view_t *v)
{
    label(d,MB_AQ_TITLE,240,42,LIGHT);
    btn(d,396,42,116,50,MB_BACK,BLUE,LIGHT);
    label(d,MB_AQ_GUIDE,240,91,SOFT);
    box(d,131,112,218,218,18,0);
    aqua_scene(d,v,true,131,112,218);
    label(d,MB_AQ_KEY_ONE,240,350,LIGHT);
    label(d,MB_AQ_KEY_TWO,240,378,SOFT);
    btn(d,240,429,288,60,MB_AQ_START,MINT,INK);
}
