/* The texture lives in flash. Sample along the fish spine, delaying the
 * wave towards the trailing edge. No frame cache or floating point trig. */
#include "betta_art.inc"
static int silk_wave(unsigned time)
{
    int t=256-abs((int)(time&1023)-512);
    return t*(512-abs(t))/256;
}
static uint16_t silk_light(uint16_t c,int gain)
{
    int r=min(31,((c>>11)*gain+128)>>8);
    int g=min(63,(((c>>5)&63)*gain+128)>>8);
    int b=min(31,((c&31)*gain+128)>>8);
    return (uint16_t)(r<<11|g<<5|b);
}
static void silk_water(painter *d,const mb_aq_t *s)
{
    /* Soft turquoise shaft over indigo water, fading into the curved tank. */
    unsigned clock=(s->frame%(s->calm?480:160))*1024/(s->calm?480:160);
    int beam=276+silk_wave(clock)/7;
    for(int y=81;y<383;y++){
        int edge=max(0,abs(y-232)-122);
        int margin=20+edge*edge/46;
        int height=(383-y);
        uint32_t grain=(unsigned)y*15731u;
        for(int x=margin;x<480-margin;x++){
            int u=x-beam+(y-150)/2;
            int v=x-160;
            int a=max(0,41000-u*u)*height/200000;
            int b=max(0,35000-v*v-(y-285)*(y-285))/1600;
            grain=grain*1664525u+1013904223u;
            int noise=grain>>29;
            int r=(6+b/2+noise)>>3;
            int g=(13+a+b/2+noise/2)>>2;
            int z=(32+a+b+noise)>>3;
            d->p[y*480+x]=(uint16_t)(r<<11|g<<5|z);
        }
    }
    uint32_t seed=71287;
    for(unsigned i=0;i<36;i++){
        seed=seed*1664525u+1013904223u;
        int x=45+(seed>>16)%390+silk_wave(clock+i*93)/26;
        int y=112+(seed&255)*235/256+silk_wave(clock+i*73)/18;
        int glow=silk_wave(clock*2+i*215);
        int r=i%5?2:7+glow/128;
        for(int j=-r;j<=r;j++)for(int k=-r;k<=r;k++){
            int a=r*r-j*j-k*k;
            if(a<=0)continue;
            uint16_t *p=d->p+(y+j)*480+x+k;
            int light=a*(330+glow)/(r*r);
            *p=silk_light(*p,256+light/(r>3?3:1));
        }
        if(i%5 && glow>0)disk(d,x,y,1,RGB(0x66a7af));
    }
}
static void aq_betta(painter *d,aq_canvas c)
{
    const mb_aq_t *s=&c.view->aq;
    unsigned now=s->frame;
    unsigned phase=now*(s->calm?17u:32u);
    int t=(int)((now+40u)%160u);
    int dir=t<80?1:-1;
    int x=190+(t<80?t:160-t)*5/4;
    int y=234+silk_wave((now%160)*1024/160)/23;
    int flare=0;
    if(s->dart && !c.prism && abs(x-s->ripple_x)<148 && abs(y-s->ripple_y)<94){
        flare=min(4,(int)s->dart)*min(4,16-s->dart);
        y+=flare*(s->ripple_y<y?1:-1)/2;
    }
    int rise=s->food?min(8,min(s->food,22-s->food)):0;
    int turn=min(abs(t-80),min(t,160-t));
    int width=148;
    if(rise){
        width+=(104-width)*rise/8;
        x+=(240-dir*width-x)*rise/8;
        y+=((c.prism?167:150)+2*s->food-y)*rise/8;
    }
    int extent=c.extent;
    int span=c.prism?c.view->pref.span:480;
    int ox=x,oy=y;
    if(c.prism)mb_aq_project(&ox,&oy,c.view->pref);
    ox=c.offset_x+ox*extent/480;oy=c.offset_y+oy*extent/480;
    int rot=c.prism?c.view->pref.rotation&3:0;
    int mirror=c.prism && c.view->pref.mirror?-1:1;
    int bend=(t>=40 && t<120?1:-1)*max(0,9-turn);
    /* The head pivots first. For a few frames the two lobes overlap,
     * then the veil unfurls on the other side of the caudal joint. */
    for(int part=0;part<2;part++){
      int lag=(t+(part?2:157))%160;
      int edge=min(abs(lag-80),min(lag,160-lag));
      int heading=lag<80?1:-1;
      int opening=min(148,21+edge*(24-min(11,edge)));
      int half=max(1,(width*opening/148)*extent*span/(480*480));
      for(int i=0;i<=half;i++){
        int u=part?148+i*149/half:148-i*148/half;
        int flex=max(0,160-u);
        int wave=silk_wave(phase+3*u);
        int sway=flex*wave/(s->calm?6500:3000)+(148-u)*max(0,10-turn)/91;
        int spread=256+flex*(silk_wave(phase+2*u+270)/9+flare*2)/160;
        spread=spread*(32-rise)/32;
        spread=spread*(40-max(0,10-turn))/40;
        int scale=spread*extent*span/(480*480);
        int shine=silk_wave((now%160)*2048/160+u*5);
        int glint=shine>175?(shine-175)*2/3:0;
        int base=244+glint+(flex?wave/16:0);
        int start=silk_cols[u].lo,end=silk_cols[u].hi;
        int center=sway*extent*span/(480*480);
        int top=(start-102)*scale/256,bottom=(end-102)*scale/256;
        if(bottom<=top || !scale)continue;
        int step=(256<<12)/scale;
        int idx=start<<12;
        for(int j=top;j<bottom;j++,idx+=step){
            int v=min(end-1,idx>>12);
            uint16_t color=silk_tex[silk_cols[u].offset+v-start];
            if(!color)continue;
            int dx=(part?i:-i)*heading,dy=j+center;
            /* Round the outer contour as the veil folds towards the viewer.
             * A row shares a single offset across both sides of the joint. */
            if(bend)dx+=bend*(900-dy*dy)/1600;
            int px=ox+mirror*(rot==0?dx:rot==1?-dy:rot==2?-dx:dy);
            int py=oy+(rot==0?dy:rot==1?dx:rot==2?-dy:-dx);
            if((unsigned)px>=480 || (unsigned)py>=480 || (!c.prism && (py<80 || py>=383)))continue;
            int sheen=silk_wave(phase+u*5+v*6);
            int light=base+(u<220?max(0,sheen-195):0);
            d->p[py*480+px]=silk_light(color,light);
        }
      }
    }
}
