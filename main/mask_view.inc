/* Xiaoze's head is drawn directly in the current RGB565 frame. */
static void mask_arc(painter *d,int x,int y,int w,int lift,int thickness,uint16_t c)
{
    for(int i=-w;i<=w;i++)disk(d,x+i,y-lift*i*i/(w*w),thickness,c);
}
static void mask_eye(painter *d,int x,int y,int w,int h,int look_x,int look_y,uint16_t c)
{
    w=w*3/4;h=h*3/4;
    box(d,x-w,y-h,2*w,2*h,min(w,h),c);
    if(h<19)return;
    int px=x+look_x,py=y+look_y;
    int pw=w/2,ph=h*3/5;
    box(d,px-pw,py-ph,2*pw,2*ph,pw,RGB(0x0B233B));
    disk(d,px-pw/3,py-ph/2,6,RGB(0xFFFFFF));
    disk(d,px+pw/3,py+ph/3,3,RGB(0xB8FFFF));
}
static void mask_mouth_open(painter *d,int x,int y,int w,int h,uint16_t c)
{
    ch_ellipse(d,x-w,y-h,x+w,y+h,c);
    ch_ellipse(d,x-w+5,y-h+5,x+w-5,y+h-5,0);
    if(w>23 && h>17)
        ch_ellipse(d,x-w/2,y+h/4,x+w/2,y+h-6,RGB(0xFFB8A7));
}
static void mask_heart(painter *d,int x,int y,int size)
{
    const uint16_t rose=RGB(0xFF839F);
    int radius=size/2;
    disk(d,x-radius,y-radius/2,radius,rose);
    disk(d,x+radius,y-radius/2,radius,rose);
    for(int i=-radius/2;i<=size;i++){
        int width=min(size,(size-i)*9/10);
        row(d,x-width,y+i,width*2+1,rose);
    }
    disk(d,x-radius-4,y-radius/2-5,4,RGB(0xFFE7EF));
}

static void robot_shell(painter *d,const mb_role_t *r,int dy)
{
    bool listening=r->mask_pose==MASK_HEAR,think=r->mask_pose==MASK_THINK;
    bool asleep=r->mask_pose==MASK_SLEEP;
    uint16_t lamp=asleep?RGB(0x697F99):think?HONEY:listening?RGB(0x57DFFF):MINT;
    if(d->court){
        panel(d,236,84+dy,8,40,4,RGB(0xB07831));
        glass(d,240,87+dy,32,32,16,RGB(0xFFAD27));
        disk(d,234,81+dy,4,WHITE);
        for(int i=-1;i<=1;i+=2){
            glass(d,240+i*178,227+dy,56,98,28,RGB(0xEBC18C));
            panel(d,236+i*193,206+dy,8,42,4,RGB(0x996442));
            panel(d,237+i*193,210+dy,6,34,3,lamp);
        }
        glass(d,240,222+dy,360,222,100,IVORY);
        panel(d,83,138+dy,314,175,82,RGB(0xCAAB8A));
        panel(d,86,141+dy,308,169,80,RGB(0x281F1B));
        for(int j=0;j<32;j++){
            int width=118+j*2;
            row(d,222-width/2,143+dy+j,width,tint(RGB(0x52443B),RGB(0x281F1B),j));
        }
        return;
    }
    // Twin leaves on a short flexible stem.
    box(d,236,93+dy,8,30,4,RGB(0x56C6A4));
    for(int i=0;i<2;i++){
        int s=i?1:-1;
        for(int k=0;k<=27;k++)
            disk(d,240+s*k,104+dy-k*(i?4:3)/5,2+k*(27-k)/21,i?lamp:RGB(0x3CB79A));
    }
    for(int i=0;i<2;i++){
        int x=i?416:64;
        box(d,x-27,185+dy,54,92,26,RGB(0x749CB7));
        box(d,x-25,186+dy,50,83,24,RGB(0xD6F2FF));
        int h=listening?28+5*r->input_level:r->mouthing?29+4*(r->ms/100%4):30;
        box(d,x+(i?10:-20),229+dy-h/2,10,h,5,RGB(0x153951));
        box(d,x+(i?12:-18),232+dy-h/2,6,h-6,3,lamp);
    }
    box(d,60,107+dy,360,237,99,RGB(0x79A2BD));
    box(d,60,105+dy,360,230,97,RGB(0xC6E5F1));
    box(d,63,105+dy,354,219,94,RGB(0xF4FCFF));
    box(d,82,128+dy,316,190,79,RGB(0x99BFD2));
    box(d,82,132+dy,316,186,78,RGB(0x203C57));
    box(d,87,138+dy,306,177,74,RGB(0x081529));
    for(int i=-1;i<=1;i++)
        disk(d,240+i*13,117+dy,4,think && (int)(r->ms/200%3)==i+1?HONEY:RGB(0x81ABB9));
    if(!asleep){
        for(int s=-1;s<=1;s+=2){
            int x=240+s*110;
            box(d,x-16,257+dy,32,11,5,RGB(0xF58C9D));
            box(d,x-10,258+dy,12,3,1,RGB(0xFFC4B6));
        }
    }
}
static void mask_facial(painter *d,const mb_role_t *r,bool listening)
{
    int phase_ms=r->ms%1600;
    int dy=min(phase_ms,1600-phase_ms)/160;
    robot_shell(d,r,dy);
    if(listening && r->mask_pose==MASK_HEAR){
        uint16_t active=d->court?JADE:MINT,quiet=d->court?WALNUT:SOFT;
        static const uint8_t weights[]={3,5,8,5,9,13,9,5,8,5,3};
        for(int i=0;i<11;i++){
            int h=6+weights[i]*r->input_level/3;
            panel(d,237+(i-5)*14,368-h/2,6,h,3,r->input_level?active:quiet);
        }
    }
    int x=163,z=317,y=210+dy,ym=270+dy;
    const uint16_t aqua=RGB(0x8EF5E1),soft=RGB(0x75D4C8),warm=RGB(0xFFCD8D);
    const int b=(r->ms/100)%4;
    int beat=r->ms%800;
    int pulse=min(beat,800-beat)/100;
    if(d->court && (r->mask_pose==MASK_HEAR || r->mask_pose==MASK_CALM)){
        int offset=r->reduced?0:min(8,abs(800-phase_ms)/50)-4;
        for(int side=-1;side<=1;side+=2){
            int cx=240+side*62+offset,cy=217+dy;
            for(int j=11;j>=0;j--){
                uint16_t c=tint(RGB(0x281F1B),aqua,j>0?13/(j+1):32);
                panel(d,cx-14-j,cy-25-j,28+j*2,50+j*2,14+j,c);
            }
        }
        mask_arc(d,240,257+dy,18,8,3,aqua);
        return;
    }
    switch(r->mask_pose){
    case MASK_BLINK:
        if(r->ms==100){
            mask_arc(d,x,y,34,-7,5,soft);mask_arc(d,z,y,34,-7,5,soft);
        }else{
            mask_eye(d,x,y,43,23,0,0,aqua);mask_eye(d,z,y,43,23,0,0,aqua);
        }
        mask_arc(d,240,ym,20,8,5,aqua);
        break;
    case MASK_HEAR:
        y-=dy;
        mask_eye(d,x,y,43,54,0,1,aqua);mask_eye(d,z,y,43,54,0,1,aqua);
        mask_mouth_open(d,240,ym,13,13,aqua);
        break;
    case MASK_THINK:
        mask_eye(d,x,y-4,37,47,12,-10-b,aqua);mask_eye(d,z,y+3,34,43,12,-9-b,aqua);
        mask_arc(d,248,ym+3,23,-2,5,soft);
        break;
    case MASK_TALK:{
        switch(r->emotion){
        case VL_HAPPY:
            mask_arc(d,x,y,37,-22,6,aqua);mask_arc(d,z,y,37,-22,6,aqua);
            break;
        case VL_SAD:
            mask_eye(d,x,y+9,36,38,5,7,soft);mask_eye(d,z,y+9,36,38,-5,7,soft);
            for(int i=-25;i<=25;i++){
                disk(d,x+i,y-45-i/3,4,soft);
                disk(d,z+i,y-45+i/3,4,soft);
            }
            break;
        case VL_SURPRISED:
            mask_eye(d,x,y-5,44,56,0,0,warm);mask_eye(d,z,y-5,44,56,0,0,warm);
            break;
        case VL_CONFUSED:
            mask_eye(d,x,y-8,42,51,9,-5,aqua);mask_eye(d,z,y+6,32,36,7,-4,soft);
            break;
        case VL_LOVING:
            mask_heart(d,x,y,41);mask_heart(d,z,y,41);
            break;
        case VL_SLEEPY:
            mask_arc(d,x,y+5,35,14,6,soft);mask_arc(d,z,y+5,35,14,6,soft);
            break;
        default:
            mask_eye(d,x,y,39,46,0,b,aqua);mask_eye(d,z,y,39,46,0,b,aqua);
            break;
        }
        if(r->mouthing){int open=clamp(b,1,3);mask_mouth_open(d,240,ym,43-2*open,13+6*open,aqua);}
        else mask_arc(d,240,ym,31,r->emotion==VL_SAD?-8:11,5,aqua);
        break;
    }
    case MASK_CURIOUS:
        mask_eye(d,x,y-9-b,46,53,7,3,aqua);mask_eye(d,z,y+5,34,43,-3,1,soft);
        mask_arc(d,251,ym,22,14,5,aqua);
        break;
    case MASK_SMILE:
        mask_arc(d,x,y-5+b,37,-20,6,aqua);mask_arc(d,z,y-5+b,37,-20,6,aqua);
        mask_mouth_open(d,240,ym+b,45,26,aqua);
        break;
    case MASK_SURPRISE:
        mask_eye(d,x,y-9,44,57,0,-2,warm);mask_eye(d,z,y-9,44,57,0,-2,warm);
        mask_mouth_open(d,240,ym,26,30-b,warm);
        break;
    case MASK_QUIET:
        mask_arc(d,x,y+9,37,12,5,soft);mask_arc(d,z,y+9,37,12,5,soft);
        box(d,226,ym-3,28,6,3,soft);
        break;
    case MASK_YAWN:{
        int stretch=min((int)r->ms,2000-(int)r->ms)/100;
        mask_arc(d,x,y+3,35,18,6,soft);mask_arc(d,z,y+3,35,18,6,soft);
        mask_mouth_open(d,240,ym+2,18+stretch,15+2*stretch,soft);
        break;
    }
    case MASK_WINK_LEFT:
    case MASK_WINK_RIGHT:{
        bool left=r->mask_pose==MASK_WINK_LEFT;
        mask_arc(d,left?x:z,y,37,-16-pulse,6,aqua);
        mask_eye(d,left?z:x,y,43,51,left?-10:10,0,aqua);
        mask_arc(d,left?234:246,ym,29,12+pulse,5,aqua);
        break;
    }
    case MASK_HEART:
        mask_heart(d,x,y,39+2*pulse);mask_heart(d,z,y,39+2*pulse);
        mask_mouth_open(d,240,ym,35+pulse,21+pulse,aqua);
        break;
    case MASK_DROWSY:{
        int phase=r->ms%3000;
        int open=26-min(phase,3000-phase)/100;
        mask_eye(d,x,y+9,41,open,0,1,soft);mask_eye(d,z,y+9,41,open,0,1,soft);
        mask_arc(d,240,ym,16,4,4,soft);
        break;
    }
    case MASK_SLEEP:{
        int phase=r->ms%3200;
        int breath=min(phase,3200-phase)/200;
        mask_arc(d,x,y+10-breath,36,14,5,soft);
        mask_arc(d,z,y+10-breath,36,14,5,soft);
        mask_mouth_open(d,240,ym,11+breath/2,8+breath,soft);
        break;
    }
    default:
        {
            int phase=r->ms%1800;
            int gaze=min(12,min(phase,1800-phase)/40);
            if(r->ms>=1800)gaze=-gaze;
            mask_eye(d,x,y,43,54,gaze,0,aqua);
            mask_eye(d,z,y,43,54,gaze,0,aqua);
        }
        mask_arc(d,240,ym,22,10,5,aqua);
        break;
    }
}

