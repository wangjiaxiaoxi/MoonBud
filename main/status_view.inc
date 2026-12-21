static void status_parts(painter *d,const mb_view_t *v,int x,int battery_x,int y)
{
    int h=v->minutes/60,m=v->minutes%60;
    int digits[]={h/10,h%10,m/10,m%10};
    for(int i=0;i<4;i++){
        int px=x-56+13*i+(i>1?8:0);
        if(v->clock_valid)label(d,MB_NUM_0+digits[i],px,y,d->court?COCOA:LIGHT);
        else box(d,px-4,y-1,9,3,1,d->court?COCOA:SOFT);
    }
    disk(d,x-32,y-4,2,d->court?COCOA:MINT);disk(d,x-32,y+4,2,d->court?COCOA:MINT);
    x=battery_x;
    uint16_t tone=!v->battery_valid?SOFT:v->battery<=15?SUNSET:MINT;
    if(d->court)tone=v->battery_valid && v->battery<=15?BRICK:COCOA;
    panel(d,x+8,y-14,51,28,7,tone);
    panel(d,x+60,y-5,4,10,2,tone);
    panel(d,x+10,y-12,47,24,5,d->court?IVORY:INK);
    if(v->battery_valid){
        if(v->battery==100)label(d,MB_NUM_0+1,x+19,y,tone);
        number(d,v->battery,x+(v->battery==100?40:33),y,tone);
    }else box(d,x+27,y-1,13,3,1,SOFT);
}
static void shade_screen(painter *d,const mb_view_t *v)
{
    if(!d->court)box(d,0,0,480,480,0,INK);
    status_parts(d,v,91,97,48);
    if(mb_can_lock(v)){
        uint16_t ink=d->court?COCOA:MINT;
        ep_lock_label(d,ink);
    }else label(d,MB_PANEL_TITLE,240,48,d->court?COCOA:LIGHT);
    btn(d,393,48,110,48,MB_BACK,BLUE,LIGHT);
    setting_level(d,MB_VOL,133,v->pref.volume,0,MB_VOLUME_MAX);
    setting_level(d,MB_SCREEN_BRIGHT,233,v->pref.brightness,MB_BRIGHT_MIN,MB_BRIGHT_MAX);
    if(d->court){
        glass(d,240,337,420,108,30,IVORY);
        label(d,MB_LINK_TITLE,91,313,COCOA);
        label(d,MB_NET_STATE_0+v->net.wifi,320,313,v->net.wifi==VL_WIFI_UP?JADE:WALNUT);
        row(d,55,337,370,WHITE);
        label(d,MB_POWER_TITLE,91,362,COCOA);
        if(v->battery_valid)level_value(d,v->battery,320,362,v->battery<=15?BRICK:COCOA);
        else label(d,MB_BAT_NONE,320,362,WALNUT);
        if(v->mini.owner){mini_draw(d,v);return;}
        label(d,MB_SHADE_CLOSE,240,422,COCOA);
        panel(d,199,449,82,5,2,WALNUT);return;
    }
    label(d,MB_LINK_TITLE,75,312,SOFT);
    label(d,MB_NET_STATE_0+v->net.wifi,320,312,v->net.wifi==VL_WIFI_UP?MINT:LIGHT);
    row(d,51,338,378,BLUE);
    label(d,MB_POWER_TITLE,75,364,SOFT);
    if(v->battery_valid)level_value(d,v->battery,320,364,v->battery<=15?SUNSET:LIGHT);
    else label(d,MB_BAT_NONE,320,364,SOFT);
    if(v->mini.owner){mini_draw(d,v);return;}
    label(d,MB_SHADE_CLOSE,240,420,SOFT);
    panel(d,199,449,82,5,2,SOFT);
}
