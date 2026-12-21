static void xm_return(mb_view_t *v)
{
    xm_close();
    v->ne=(ne_view_t){.state=NE_ENTRY,.source=v->xm.group};
    v->xm.mode=XM_MINE;
}
static bool xm_control(mb_view_t *v,mb_action_t act)
{
    xm_view_t *x=&v->xm;
    if(act==ACT_BACK && x->mode!=XM_HOME){
        if(x->mode==XM_MINE)x->mode=XM_HOME;
        else xm_return(v);
        return true;
    }
    if(act==ACT_XM_MINE && x->mode==XM_HOME){
        x->group=v->ne.source;
        for(unsigned i=0;i<XM_SLOTS;i++)
            if(!xm_read(i,&x->items[i]))x->items[i]=(xm_album_t){0};
        x->mode=XM_MINE;
        return true;
    }
    if(act==ACT_XM_ADD && x->mode==XM_MINE){
        char link[96];
        if(!xm_open(link) || !ne_make_qr(&v->ne,link)){
            xm_return(v);x->mode=XM_ERROR;
        }else{
            v->ne.state=NE_ENTRY;
            x->mode=XM_SCAN;x->seconds=120;
        }
        return true;
    }
    if(act>=ACT_XM_DELETE && act<=ACT_XM_LAST && x->mode==XM_MINE){
        x->slot=act-ACT_XM_DELETE;x->pending=x->items[x->slot];
        x->mode=XM_REMOVE;return true;
    }
    if(act==ACT_XM_SAVE && (x->mode==XM_REMOVE || x->mode==XM_CONFIRM)){
        bool remove=x->mode==XM_REMOVE;
        if(x->slot>=XM_SLOTS || !xm_write(x->slot,remove?NULL:&x->pending)){
            x->mode=XM_ERROR;return true;
        }
        x->items[x->slot]=remove?(xm_album_t){0}:x->pending;
        x->mode=XM_MINE;return true;
    }
    return false;
}
static void xm_tick(mb_view_t *v)
{
    xm_view_t *x=&v->xm;
    int result=v->net.wifi==VL_WIFI_UP?xm_poll(&x->pending,&x->seconds):-1;
    if(!result)return;
    xm_return(v);
    if(result<0){x->mode=XM_ERROR;return;}
    x->slot=xm_slot(x,x->pending.id);
    x->mode=x->slot<XM_SLOTS?XM_CONFIRM:XM_ERROR;
}
