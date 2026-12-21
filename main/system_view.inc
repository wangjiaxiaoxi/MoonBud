/* System settings display public state only, never SSID, password, token,
 * host-provided address, or a log. Pairing code has its own transient panel. */
static void net_header(painter *d,unsigned title)
{
    btn(d,79,42,104,50,MB_DESK,BLUE,LIGHT);
    label(d,title,240,42,LIGHT);
    btn(d,397,42,112,49,MB_BACK,BLUE,LIGHT);
}
static void link_button(painter *d,int x,int y,unsigned id,bool active,bool primary)
{
    btn(d,x,y,198,54,id,active?(primary?MINT:BLUE):DARK,
        active?(primary?INK:LIGHT):SOFT);
}
static void net_setup(painter *d,const mb_view_t *v)
{
    net_header(d,MB_NET_TITLE);
    bool up=v->net.wifi==VL_WIFI_UP;
    bool disconnect=v->net.pending || v->net.wifi!=VL_WIFI_OFF;
    bool connect=mb_system_can_connect(v);
    box(d,30,86,420,120,26,DARK);
    label(d,MB_NET_WIFI,240,120,LIGHT);
    unsigned text=MB_NET_STATE_0+v->net.wifi;
    if(v->net.wifi==VL_WIFI_FAILED && v->wifi.issue>VL_LINK_NONE && v->wifi.issue<=VL_LINK_DRIVER)
        text=MB_WIFI_JOIN_FAIL+v->wifi.issue;
    if(v->net.wifi==VL_WIFI_STARTING && v->wifi.issue==VL_LINK_DHCP)text=MB_WIFI_IP_WAIT;
    label(d,v->net.pending?MB_NET_WORK:text,240,165,up?MINT:SOFT);
    if(!v->net.pending && (v->net.wifi==VL_WIFI_NO_CONFIG || v->net.wifi==VL_WIFI_BAD_CONFIG ||
       v->net.wifi==VL_WIFI_NO_CARD || v->net.wifi==VL_WIFI_READ_ERROR)){
        unsigned hint=v->net.wifi==VL_WIFI_NO_CONFIG?MB_WIFI_TF_MISSING:
            v->net.wifi==VL_WIFI_BAD_CONFIG?MB_WIFI_TF_FIELDS:MB_WIFI_TF_CARD;
        label(d,hint,240,190,HONEY);
    }
    if(connect){
        btn(d,240,249,416,60,MB_WIFI_SCAN,MINT,INK);
        btn(d,240,321,416,60,MB_WIFI_TF,BLUE,LIGHT);
    }else if(up && !v->net.save_error)label(d,v->net.saved_tf?MB_TF_AUTO:MB_WIFI_XZ_NEXT,240,258,SOFT);
    if(disconnect)link_button(d,131,411,MB_NET_DISCONNECT,true,false);
    if(disconnect || v->net.saved)link_button(d,349,411,MB_NET_FORGET,true,false);
    if(v->net.save_error)label(d,MB_NOSAVE,240,366,SUNSET);
}
static void xz_setup_screen(painter *d,const mb_view_t *v)
{
    net_header(d,MB_XZ_TITLE);
    box(d,30,83,420,140,26,DARK);
    label(d,MB_NET_HOST_NAME,106,112,LIGHT);
    bool remembered=v->net.host_saved && (v->net.host==VL_HOST_OFF || v->net.host==VL_HOST_NEEDS_BIND);
    label(d,remembered?MB_XZ_REMEMBERED:MB_HOST_STATE_0+v->net.host,304,112,v->net.host==VL_HOST_ENDPOINT?MINT:SOFT);
    bool on=v->net.host_saved || v->net.host>=VL_HOST_NEEDS_BIND;
    bool wifi=v->net.wifi==VL_WIFI_UP;
    link_button(d,131,167,on?MB_NET_HOST_OFF:MB_NET_HOST_ON,on || (wifi && !v->net.pending),false);
    bool busy=v->bind_seconds!=0;
    bool probe=v->issue==VL_CHAT_CONNECT;
    unsigned action=(remembered || v->net.host==VL_HOST_ENDPOINT || v->net.host==VL_HOST_BIND_FAILED)?MB_CHAT_CHECK:MB_NET_BIND;
    link_button(d,349,167,busy?(probe?MB_BIND_STOP:MB_BIND_CANCEL):action,busy || mb_system_can_bind(v),!busy);
    bool problem=on && !v->net.pending && v->issue>VL_CHAT_OK && v->issue<=VL_CHAT_ACTIVATE;
    if(busy){
        label(d,probe?MB_BIND_PROBE:MB_BIND_FETCH,215,205,SOFT);
        study_number(d,v->bind_seconds,328,205,HONEY);
    }else label(d,v->bind_timeout?MB_BIND_TIMEOUT:problem?MB_CHAT_ISSUE_0+v->issue:
        v->net.pending?MB_NET_WORK:wifi?MB_NET_PORTAL:MB_XZ_NEED_WIFI,
        240,205,(problem || v->bind_timeout)?SUNSET:SOFT);
    const unsigned labels[]={MB_CHAT_AUTO,MB_CHAT_CONT,MB_CAPTION_PREF};
    const bool enabled[]={v->pref.auto_listen,v->pref.continuous,v->caption_enabled};
    for(unsigned i=0;i<3;i++){
        int y=255+60*(int)i;
        box(d,30,y-27,420,54,19,DARK);
        label(d,labels[i],148,y,LIGHT);
        btn(d,372,y,110,42,enabled[i]?MB_ON:MB_OFF,enabled[i]?MINT:BLUE,enabled[i]?INK:LIGHT);
    }
    if(v->prefs_error)label(d,MB_NOSAVE,240,409,SUNSET);
    link_button(d,131,433,MB_ROLE_PICK,true,false);
    link_button(d,349,433,MB_SYS_HELP,true,false);
}
static void net_confirm(painter *d,const mb_view_t *v)
{
    net_header(d,MB_NET_PARENT);
    bool forget=v->net_confirm==VL_NET_FORGET;
    bool disconnect=v->net_confirm==VL_NET_DISCONNECT;
    box(d,32,105,416,238,32,DARK);
    label(d,forget?MB_NET_FORGET:disconnect?MB_NET_DISCONNECT:MB_NET_HOST_ON,240,147,LIGHT);
    if(!disconnect)label(d,forget?MB_NET_FORGET_HELP:MB_NET_CONSENT_ONE,240,199,SOFT);
    if(!disconnect)label(d,forget?MB_NET_FORGET_FILE:MB_NET_CONSENT_TWO,240,241,SOFT);
    if(disconnect && v->net.saved)label(d,MB_NET_REBOOT,240,283,HONEY);
    if(!forget && !disconnect)label(d,MB_NET_CONSENT_THREE,240,283,HONEY);
    link_button(d,134,407,MB_BACK,true,false);
    link_button(d,345,407,MB_NET_CONFIRM,true,true);
}
static void system_help(painter *d)
{
    net_header(d,MB_SYS_HELP);
    box(d,31,88,418,96,23,DARK);
    label(d,MB_NET_HELP_NET,240,111,MINT);
    label(d,MB_WIFI_HELP_PICK,240,143,LIGHT);
    label(d,MB_WIFI_HELP_TF,240,168,SOFT);
    box(d,31,199,418,119,27,DARK);
    label(d,MB_NET_HELP_SOUND,240,224,MINT);
    label(d,MB_NET_HELP_HINT,240,261,LIGHT);
    label(d,MB_NET_HELP_TEXT,240,291,SOFT);
    box(d,31,332,418,113,27,DARK);
    label(d,MB_NET_HELP_OPTIC,240,358,MINT);
    label(d,MB_NET_HELP_EXIT,240,394,LIGHT);
    label(d,MB_NET_HELP_WAKE,240,422,SOFT);
}
