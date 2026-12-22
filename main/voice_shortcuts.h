#pragma once
#include "view.h"
#include <string.h>

/* Only direct requests from a current STT event. No substring or fuzzy matches. */
static inline mb_action_t mb_voice_shortcut(const char *text)
{
    if(!text || strlen(text)>96)return ACT_NONE;
    char phrase[97];size_t n=0;
    for(const char *p=text;*p;){
        if(*p==' ' || *p=='\t'){p++;continue;}
        if(n==strlen("小泽") && (!strncmp(p,"，",3) || *p==',')){
            p+=*p==','?1:3;continue;
        }
        phrase[n++]=*p++;
    }
    if(n && (phrase[n-1]=='.' || phrase[n-1]=='!'))n--;
    else if(n>=3 && (!memcmp(phrase+n-3,"。",3) || !memcmp(phrase+n-3,"！",3)))n-=3;
    phrase[n]=0;
    if(strncmp(phrase,"小泽",strlen("小泽")))return ACT_NONE;
    const char *cmd=phrase+strlen("小泽");
    if(!strcmp(cmd,"声音大一点") || !strcmp(cmd,"调大音量"))return ACT_VOL_UP;
    if(!strcmp(cmd,"声音小一点") || !strcmp(cmd,"调小音量"))return ACT_VOL_DN;
    if(!strcmp(cmd,"打开鱼缸") || !strcmp(cmd,"打开赛博鱼缸"))return ACT_APP_AQUARIUM;
    if(!strcmp(cmd,"打开在线音乐") || !strcmp(cmd,"打开音乐"))return ACT_NETEASE;
    if(!strcmp(cmd,"打开播客"))return ACT_NET_PODCASTS;
    if(!strcmp(cmd,"打开儿童音频"))return ACT_PODCAST;
#ifndef MB_COMMUNITY
    if(!strcmp(cmd,"打开网易云音乐"))return ACT_NETEASE;
    if(!strcmp(cmd,"打开网易云播客"))return ACT_NET_PODCASTS;
    if(!strcmp(cmd,"打开喜马拉雅"))return ACT_PODCAST;
#endif
    if(!strcmp(cmd,"回到桌面") || !strcmp(cmd,"返回桌面"))return ACT_DESKTOP;
    return ACT_NONE;
}
static inline bool mb_resume_after_tap(const mb_view_t *ui)
{
    return ui->page==HOME && ui->role.enabled && ui->online && ui->chat_active &&
        ui->pref.auto_listen && ui->pref.continuous && !ui->io_error && !ui->net.pending &&
        ui->net.wifi==VL_WIFI_UP && ui->net.host==VL_HOST_ENDPOINT &&
        !ui->chat_popup && !ui->binding[0];
}
