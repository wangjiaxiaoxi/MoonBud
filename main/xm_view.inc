static void xm_text(painter *d,const char *s,int x,int right,int y)
{
    display_name(d,x,right,y,s,DARK,64);
}
static void xm_button(painter *d,int x,int y,int w,const char *text,int offset)
{
    box(d,x-w/2,y-22,w,44,16,BLUE);
    xm_text(d,text,x-offset,x+w/2,y);
}
static void xm_screen(painter *d,const mb_view_t *v)
{
    const xm_view_t *x=&v->xm;
    const ne_view_t *n=&v->ne;
    if(x->mode==XM_SCAN){
        if(!n->side || n->side>NE_QR_SIDE)return;
        int step=280/(n->side+8),start=240-step*n->side/2;
        box(d,96,78,288,288,15,WHITE);
        for(int j=0;j<n->side;j++)for(int i=0;i<n->side;i++){
            int bit=j*n->side+i;
            if(n->modules[bit/8]&(1u<<(bit%8)))
                box(d,start+i*step,start-18+j*step,step,step,0,0);
        }
        xm_text(d,"同一 Wi-Fi 下用手机扫码",125,435,395);
        char t[40];snprintf(t,sizeof t,"%u 秒后关闭",x->seconds);xm_text(d,t,181,389,437);
        return;
    }
    xm_text(d,"我的专辑",198,345,101);
    if(x->mode==XM_MINE){
        unsigned rows=0;
        for(unsigned i=0;i<XM_SLOTS;i++){
            if(!x->items[i].id[0])continue;
            int y=163+rows++*64;
            box(d,28,y-28,315,56,16,DARK);
            xm_text(d,x->items[i].name,46,334,y);
            xm_button(d,400,y,100,"移除",21);
        }
        if(!rows)xm_text(d,"扫码添加喜马拉雅公开专辑",114,435,240);
        if(rows<XM_SLOTS)xm_button(d,240,425,225,"手机扫码添加",63);
        else xm_text(d,"已满，移除后可添加",145,422,426);
        return;
    }
    if(x->mode==XM_ERROR){
        xm_text(d,"操作失败或超时，请返回重试",103,430,236);return;
    }
    box(d,27,144,426,141,22,DARK);
    xm_text(d,x->pending.name,52,428,190);
    char id[40];snprintf(id,sizeof id,"ID  %s",x->pending.id);xm_text(d,id,52,428,243);
    xm_text(d,x->mode==XM_REMOVE?"仅从本机移除":"仅公开节目可播放",159,435,331);
    xm_button(d,240,412,212,x->mode==XM_REMOVE?"确认移除":
        x->items[x->slot].id[0]?"更新名称":"确认保存",42);
}
static mb_action_t xm_hit(const xm_view_t *x,int px,int py)
{
    if(x->mode==XM_MINE){
        int row=0;
        for(int i=0;i<XM_SLOTS;i++){
            if(!x->items[i].id[0])continue;
            int y=163+row++*64;
            if(px>=28 && px<343 && py>=y-28 && py<y+28)return (mb_action_t)(ACT_NE_ROW_0+i);
            if(px>=350 && px<450 && py>=y-22 && py<y+22)return (mb_action_t)(ACT_XM_DELETE+i);
        }
        if(row<XM_SLOTS && px>=128 && px<353 && py>=403 && py<447)return ACT_XM_ADD;
    }
    if((x->mode==XM_CONFIRM || x->mode==XM_REMOVE) &&
       px>=134 && px<346 && py>=390 && py<434)return ACT_XM_SAVE;
    return ACT_NONE;
}
