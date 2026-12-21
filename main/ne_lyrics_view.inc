/* Draw only glyph pixels. A calibrated projection needs no extra framebuffer. */
static void lyric_glyph(painter *d,unsigned id,int cx,int cy,int scale,uint16_t fg,
                        const mb_settings_t *opt)
{
    if(id>=MB_COUNT)return;
    if(!opt && scale==20){label(d,id,cx,cy,fg);return;}
    mb_sprite_t sp=mb_sprites[id];
    const uint8_t *data=sprite_pixels(d,sp);
    if(!data)return;
    int w=(sp.w*scale+10)/20,h=(sp.h*scale+10)/20;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        int u=cx-w/2+i,v=cy-h/2+j;
        int x=u,y=v;
        if(opt){
            int z=opt->span-1;
            if(u<0 || v<0 || u>z || v>z)continue;
            if(opt->rotation==1){x=z-v;y=u;}
            if(opt->rotation==2){x=z-u;y=z-v;}
            if(opt->rotation==3){x=v;y=z-u;}
            if(opt->mirror)x=z-x;
            x+=240+opt->dx-opt->span/2;
            y+=240+opt->dy-opt->span/2;
        }
        if((unsigned)x>=MB_W || (unsigned)y>=MB_H)continue;
        // Bilinear coverage for enlarged strokes.
        int sx=clamp((2*i+1)*sp.w*8/w-8,0,16*(sp.w-1));
        int sy=clamp((2*j+1)*sp.h*8/h-8,0,16*(sp.h-1));
        int a=sx>>4,b=sy>>4,fx=sx&15,fy=sy&15;
        int right=min(a+1,sp.w-1),bottom=min(b+1,sp.h-1);
        unsigned top=alpha(data,b*sp.w+a)*(16-fx)+alpha(data,b*sp.w+right)*fx;
        unsigned low=alpha(data,bottom*sp.w+a)*(16-fx)+alpha(data,bottom*sp.w+right)*fx;
        unsigned opacity=(top*(16-fy)+low*fy+12)/24;
        if(opacity){
            uint16_t *p=d->p+y*MB_W+x;
            uint32_t bg=(*p|((uint32_t)*p<<16))&0x07e0f81fu;
            uint32_t ink=(fg|((uint32_t)fg<<16))&0x07e0f81fu;
            uint32_t mixed=((bg*(32-opacity)+ink*opacity)>>5)&0x07e0f81fu;
            *p=(uint16_t)(mixed|(mixed>>16));
        }
    }
}

static void lyric_row(painter *d,const char *s,int center,int y,int width,int scale,int lines,
                       uint16_t color,const mb_settings_t *opt)
{
    const unsigned char *p=(const unsigned char *)s,*end=p;
    while(end-p<NE_NAME && *end)end++;
    unsigned ids[NE_NAME];
    int advance[NE_NAME],n=0;
    while(p<end){
        uint32_t cp=name_unit(&p,end);
        int w=text_cell(cp,false,&ids[n]);
        if(w && (n || ids[n]!=MB_COUNT))advance[n++]=w;
    }
    if(!n)return;
    if(lines>1 || width<200){
        for(int trial=scale;trial>=max(16,scale*4/5);trial--){
            int span=0;
            for(int i=0;i<n;i++)span+=(advance[i]*trial+10)/20;
            if(span<=width){scale=trial;break;}
        }
    }
    int starts[4],length[3],rows=0,k=0;
    do{
        rows=k=0;
        while(k<n && rows<lines){
            starts[rows]=k;
            int len=0;
            while(k<n && len+(advance[k]*scale+10)/20<=width){
                len+=(advance[k]*scale+10)/20;
                k++;
            }
            length[rows++]=len;
        }
        if(k==n || scale<=16 || lines==1)break;
        scale-=2;
    }while(true);
    starts[rows]=k;
    for(int pass=1;pass<rows;pass++)for(int r=rows-1;r>0;r--){
        while(starts[r]>starts[r-1]+1){
            int w=(advance[starts[r]-1]*scale+10)/20;
            if(length[r-1]-length[r]<=w || length[r]+w>width)break;
            starts[r]--;length[r-1]-=w;length[r]+=w;
        }
    }
    if(k<n && k>0)ids[k-1]=MB_WIFI_CLIP;
    int spacing=scale+9;
    for(int r=0;r<rows;r++){
        int x=center-length[r]/2;
        for(int i=starts[r];i<starts[r+1];i++){
            int w=(advance[i]*scale+10)/20;
            lyric_glyph(d,ids[i],x+w/2,y+(2*r-rows+1)*spacing/2,scale,color,opt);
            x+=w;
        }
    }
}

static void lyric_text(painter *d,const char *s,int y,int width,int scale,int lines,
                       uint16_t color,const mb_settings_t *opt)
{
    lyric_row(d,s,(opt?opt->span:MB_W)/2,y,width,scale,lines,color,opt);
}

static void lyric_triangle(painter *d,int x,int y,int dir,int size,uint16_t color)
{
    for(int i=0;i<size;i++)box(d,x+dir*(i-size/2),y-size+i,1,2*(size-i)+1,0,color);
}
static void lyric_scroll(painter *d,const ne_view_t *n,const char *focus,int mid,int gap,
                         int width,int size,int lines,const mb_settings_t *opt)
{
    int t=n->slide;
    int r=t*t*(48-2*t)/256;
    int shift=gap*r/16;
    int tint=(3*r+8)/16;
    uint16_t dim=opt?RGB(0x739CBC):d->court?WALNUT:RGB(0x849BBE);
    uint16_t main_color=d->court?JADE:MINT;
    int small=20+(size-20)*r/16;
    lyric_text(d,n->previous,mid-gap+shift,width,small,r?lines:1,mix(dim,main_color,tint),opt);
    lyric_text(d,focus,mid+shift,width,size+20-small,lines,mix(main_color,dim,tint),opt);
    if(r<=6)lyric_text(d,n->following,mid+gap+shift/2,width,20,1,mix(dim,d->court?IVORY:0,r/2),opt);
}
static void ne_song_screen(painter *d,const mb_view_t *v)
{
    const ne_view_t *n=&v->ne;
    bool active=n->state==NE_PLAYING || n->state==NE_PAUSED;
    bool words=active && n->line[0];
    const char *focus=words?n->line:n->title;
    if(n->prism){
        memset(d->p,0,MB_W*MB_H*sizeof *d->p);
        mb_settings_t opt=v->pref;
        mb_limit(&opt);
        int mid=opt.span/2,w=opt.span-12;
        int size=clamp(opt.span/10,20,36);
        if(active && opt.span>=260)lyric_scroll(d,n,focus,mid,opt.span/3,w,size,3,&opt);
        else lyric_text(d,focus,mid,w,size,3,MINT,&opt);
        if(!active && n->state!=NE_BUFFER)disk(d,240+opt.dx,240+opt.dy+opt.span/3,3,SUNSET);
        return;
    }
    uint16_t text=d->court?COCOA:LIGHT,sub=d->court?WALNUT:SOFT;
    if(d->court){
        glass(d,45,43,54,51,22,IVORY);
        glass(d,240,203,450,238,38,IVORY);
        glass(d,240,411,448,88,40,IVORY);
    }
    for(int i=-10;i<=10;i++)disk(d,40+abs(i),43+i,2,text);
    lyric_text(d,n->title,32,290,20,1,text,NULL);
    lyric_text(d,n->artist,63,290,18,1,sub,NULL);
    btn(d,421,43,84,46,MB_AQ_SETUP,BLUE,MINT);
    if(active){
        lyric_scroll(d,n,focus,207,80,426,30,2,NULL);
        if(!words && !n->following[0])label(d,n->state==NE_PAUSED?MB_NE_PAUSED:MB_NE_PLAYING,240,284,sub);
    }else{
        unsigned state=n->state==NE_BUFFER?MB_NE_LOADING:n->state==NE_BLOCKED?MB_NE_BLOCKED:
            n->state==NE_INTERRUPTED?MB_NE_AUDIOERR:n->state==NE_END?MB_NE_STOPPED:MB_NE_GO;
        label(d,state,240,205,d->court?COCOA:n->state==NE_BUFFER?MINT:SUNSET);
    }
    ne_time(d,n->seconds,64,342);ne_time(d,n->duration,414,342);
    box(d,118,340,244,5,2,d->court?RGB(0xBAA694):BLUE);
    int w=n->duration?(int)(244ULL*(n->seconds<n->duration?n->seconds:n->duration)/n->duration):0;
    if(w>1)box(d,118,340,w,5,2,d->court?JADE:MINT);
    disk(d,118+w,342,5,d->court?JADE:MINT);
    label(d,MB_NE_MODE_0+n->mode,65,411,sub);
    for(int dir=-1;dir<=1;dir+=2){
        int x=240+dir*88;
        lyric_triangle(d,x,411,dir,13,text);
        box(d,x+dir*11-2,398,4,27,2,text);
    }
    if(d->court)glass(d,240,411,76,76,38,n->state==NE_BUFFER?IVORY:RGB(0x62D6BF));
    else disk(d,240,411,37,n->state==NE_BUFFER?BLUE:MINT);
    if(n->state==NE_PLAYING){
        box(d,229,397,7,28,3,INK);box(d,244,397,7,28,3,INK);
    }else if(n->state==NE_BUFFER){
        for(int x=228;x<=252;x+=12)disk(d,x,411,3,text);
    }else lyric_triangle(d,244,411,1,16,INK);
    for(int y=401;y<=421;y+=10){
        disk(d,400,y,2,text);box(d,408,y-2,22,4,2,text);
    }
}

static mb_action_t ne_song_hit(const ne_view_t *n,int x,int y)
{
    if(n->prism)return ACT_BACK;
    if(y>=12 && y<76){
        if(x<86)return ACT_BACK;
        if(x>=373)return ACT_NE_PRISM;
    }
    if(y<371 || y>453)return ACT_NONE;
    if(x>=12 && x<111)return ACT_NE_MODE;
    if(x>=115 && x<193)return ACT_SONG_BACK;
    if(x>=198 && x<283 && n->state!=NE_BUFFER)return ACT_PLAY;
    if(x>=288 && x<367)return ACT_SONG_NEXT;
    if(x>=373 && x<461)return ACT_NE_QUEUE;
    return ACT_NONE;
}
