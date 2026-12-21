static void version_corner(painter *d)
{
    lyric_row(d,"v" MB_VERSION,387,460,118,18,1,d->court?COCOA:SOFT,NULL);
}
static void update_entry(painter *d)
{
    panel(d,155,17,170,50,24,d->court?IVORY:BLUE);
    lyric_row(d,"系统更新",229,42,120,21,1,d->court?COCOA:LIGHT,NULL);
    ep_arrow(d,301,42,1,d->court?JADE:MINT);
}
static mb_action_t update_hit(mb_update_state_t state,int x,int y)
{
    if(x>=25 && x<139 && y>=14 && y<70 && (!mb_up_busy(state) || mb_up_cancel(state)))return ACT_BACK;
    if(x>=91 && x<389 && y>=363 && y<435 && !mb_up_busy(state) && state!=UP_LEGACY)return ACT_UPDATE_RUN;
    return ACT_NONE;
}
static void update_draw(painter *d,const mb_update_t *u)
{
    static const char *const message[]={
        "","通过 Wi-Fi 检查新版本","正在检查更新","发现新版本","已是最新版本",
        "正在下载","正在校验，请勿断电","更新完成，即将重启","网络连接失败","还没有可用的更新包",
        "更新包校验失败","写入失败","请先通过 USB 升级分区","电量不足，请先充电",
        "设备忙，请停止播放后重试","请先连接 Wi-Fi","正在取消"
    };
    d->warm_ui=false;
    uint16_t ink=d->court?COCOA:LIGHT,accent=d->court?JADE:MINT,sub=d->court?WALNUT:SOFT;
    if(!d->court)box(d,0,0,480,480,0,INK);
    else glass(d,240,265,430,364,37,IVORY);
    mb_update_state_t s=u->state;
    bool busy=mb_up_busy(s),offer=s==UP_OFFER;
    if(!busy || mb_up_cancel(s)){
        panel(d,27,18,106,48,22,d->court?IVORY:BLUE);
        lyric_row(d,busy?"取消":"返回",80,42,93,21,1,ink,NULL);
    }
    lyric_row(d,"系统更新",240,42,186,24,1,ink,NULL);
    char line[72];
    bool upgrading=offer || s==UP_WRITE || s==UP_COMMIT || s==UP_DONE;
    snprintf(line,sizeof line,"MoonBud  %s",upgrading?u->target:MB_VERSION);
    lyric_row(d,line,240,150,398,33,1,ink,NULL);
    if(upgrading)snprintf(line,sizeof line,"当前 " MB_VERSION "    %u.%u MB",u->bytes/1000000,u->bytes/100000%10);
    else snprintf(line,sizeof line,"%s   ESP32-S3   2.16",OTA_CHANNEL?"社区版":"标准版");
    lyric_row(d,line,240,197,394,19,1,sub,NULL);
    lyric_row(d,message[s],240,263,396,22,1,ink,NULL);
    if(s==UP_WRITE){
        panel(d,70,310,260,8,4,d->court?RGB(0xD0BDA8):BLUE);
        if(u->percent)box(d,70,310,260*u->percent/100,8,3,accent);
        snprintf(line,sizeof line,"%u%%",u->percent);
        lyric_row(d,line,374,314,85,20,1,accent,NULL);
    }
    if(upgrading)lyric_row(d,"保持供电，更新后自动重启",240,offer?313:395,383,18,1,sub,NULL);
    else if(busy)lyric_row(d,"返回可取消检查",240,314,383,18,1,sub,NULL);
    else if(s!=UP_LEGACY)lyric_row(d,s==UP_IDLE?"仅检查，不会自动安装":"当前系统未更改",240,309,384,18,1,sub,NULL);
    if(!busy && s!=UP_LEGACY){
        panel(d,92,367,296,64,32,accent);
        lyric_row(d,offer?"安装并重启":"检查更新",240,399,266,23,1,d->court?WHITE:INK,NULL);
    }
}
