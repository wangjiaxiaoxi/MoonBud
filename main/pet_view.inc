static void pet_cookie(painter *d,int x,int y,int radius)
{
    disk(d,x,y+2,radius,RGB(0xB26D37));
    disk(d,x,y,radius,HONEY);
    static const int chips[][2]={{-5,-4},{4,-6},{1,1},{-5,5},{6,4}};
    for(unsigned i=0;i<5;i++)
        disk(d,x+chips[i][0]*radius/10,y+chips[i][1]*radius/10,max(1,radius/8),RGB(0x83412E));
}

static void pet_menu(painter *d,const mb_view_t *v)
{
    const mb_role_t *r=&v->role;
    label(d,MB_PET_TITLE,240,42,LIGHT);
    btn(d,397,42,112,49,MB_BACK,BLUE,LIGHT);
    box(d,30,83,420,95,24,DARK);
    mask_heart(d,78,126,24);
    label(d,MB_PET_BOND,166,115,LIGHT);
    if(r->bond_error)label(d,MB_NOSAVE,274,115,SUNSET);
    percent(d,r->bond,368,115);
    for(int i=0;i<10;i++){
        int x=129+i*29;
        box(d,x,141,24,10,5,BLUE);
        int filled=clamp((int)r->bond-10*i,0,10);
        if(filled)box(d,x,141,max(4,24*filled/10),10,2,RGB(0xFF839F));
    }
    box(d,30,190,420,91,24,DARK);
    pet_cookie(d,78,234,24);
    label(d,MB_PET_TREAT,165,235,LIGHT);
    btn(d,350,235,154,55,r->full?MB_PET_FULL:MB_PET_FEED,r->full?BLUE:HONEY,r->full?SOFT:INK);

    box(d,30,293,420,166,24,DARK);
#ifdef MB_COMMUNITY
    label(d,MB_CHAT_AUTO,190,338,LIGHT);
    label(d,v->pref.auto_listen?MB_ON:MB_OFF,370,338,MINT);
    label(d,MB_CHAT_CONT,190,405,LIGHT);
    label(d,v->pref.continuous?MB_ON:MB_OFF,370,405,MINT);
#else
    label(d,MB_PET_WAKE,110,330,LIGHT);
    btn(d,372,330,110,50,r->wake_enabled?MB_ON:MB_OFF,r->wake_enabled?MINT:BLUE,r->wake_enabled?INK:LIGHT);
    label(d,r->wake_error?MB_PET_FAIL:MB_PET_WORD,240,373,r->wake_error?SUNSET:MINT);
    label(d,MB_PET_NOTE,240,405,SOFT);
    label(d,MB_PET_PRIVACY,240,432,SOFT);
#endif
}

static void pet_overlay(painter *d,const mb_view_t *v)
{
    const mb_role_t *r=&v->role;
    bool recording=v->status==ST_LISTENING && !r->preparing;
    bool controls=r->selected!=MB_ROLE_FACE || r->controls || mb_ai_awake(v) || v->status==ST_ERROR;
    if(r->selected==MB_ROLE_FACE)btn(d,79,42,104,50,MB_BACK,RGB(0x183040),LIGHT);
    if(r->asking && r->selected==MB_ROLE_FACE)label(d,MB_PET_CUDDLE,240,367,MINT);
    uint16_t note=d->court?WALNUT:SOFT,alert=d->court?BRICK:SUNSET;
    if(controls){
        unsigned status=MB_COUNT;
        if(r->preparing)status=MB_MASK_PREPARE;
        else if(recording)status=MB_CAP_LISTEN;
        else if(v->status==ST_CONNECTING)status=MB_CHAT_CONNECTING;
        else if(v->status==ST_THINKING)status=MB_THINK;
        else if(v->status==ST_SPEAKING)status=MB_TALKING;
        else if(r->feeding)status=MB_PET_YUM;
        else if(r->greeting)status=MB_PET_HELLO;
        else if(r->asking && r->selected!=MB_ROLE_FACE)status=MB_PET_PLAY;
        else if(v->status==ST_ERROR)status=MB_ERROR;
        if(d->court && recording && !v->caption_enabled && !v->caption_visible){
            label(d,MB_GLASS_AI,240,42,COCOA);
            glass(d,240,419,166,54,26,IVORY);
            disk(d,182,419,6,BRICK);label(d,status,249,419,JADE);
        }else if(recording){
            box(d,152,15,176,54,25,RGB(0x503643));
            disk(d,176,42,6,SUNSET);
            label(d,status,244,42,LIGHT);
        }else if(status!=MB_COUNT)label(d,status,240,42,d->court?COCOA:LIGHT);
        else if(d->court && !r->wake_active)label(d,MB_GLASS_AI,240,42,COCOA);
        if(!v->chat_active && v->status==ST_ERROR && v->issue>VL_CHAT_OK && v->issue<=VL_CHAT_UNCLEAR)
            label(d,MB_CHAT_ISSUE_0+v->issue,240,365,alert);
        else if(!v->online && !r->asking && !r->wake_error && !r->feeding && !v->chat_active){
            if(v->net.wifi!=VL_WIFI_UP)
                label(d,v->net.wifi==VL_WIFI_STARTING?MB_NET_STATE_0+VL_WIFI_STARTING:MB_NE_OFF,240,365,note);
            else if(v->net.host!=VL_HOST_ENDPOINT)
                label(d,v->net.host==VL_HOST_BINDING?MB_BIND_PROBE:
                    v->net.host_saved && v->issue>VL_CHAT_OK && v->issue<=VL_CHAT_ACTIVATE?
                    MB_CHAT_ISSUE_0+v->issue:MB_CHAT_NOT_READY,240,365,note);
        }
        if(!v->chat_active && !v->caption_visible && v->online && mb_role_can_play(v) && !r->preparing)
            btn(d,240,425,148,68,mb_auto_dialog(v)?MB_CHAT_BEGIN:MB_TALK,MINT,INK);
    }
    if(controls && mb_role_can_play(v) && !r->preparing)
        btn(d,397,42,112,49,MB_PET_MENU,BLUE,LIGHT);
    if(r->wake_active){
        int x=controls?397:240;
        int y=controls?81:42;
        disk(d,x-47,y,5,SUNSET);
        label(d,MB_PET_LISTEN,x+5,y,alert);
    }else if(r->wake_error && controls && mb_role_can_play(v)){
            label(d,MB_PET_FAIL,240,366,alert);
    }
    if(r->feeding){
        int t=r->reduced?0:min(700,r->ms);
        if(t<700){
            int x=107+133*t/700;
            int y=355-85*t/700-t*(700-t)/2600;
            pet_cookie(d,x,y,23-t/45);
        }else{
            star(d,186,307,10,HONEY);
            star(d,296,285,13,HONEY);
        }
    }
}
