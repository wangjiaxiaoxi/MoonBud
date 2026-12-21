#include "mb_tv.h"
#include "cJSON.h"
#include <string.h>

void mb_tv_wipe(void *p,size_t n)
{
    volatile unsigned char *b=p;
    while(n--)*b++=0;
}

/* Hosts are literals, never URLs or DNS. Inputs below are host byte order. */
bool mb_tv_same_lan(uint32_t self,uint32_t mask,uint32_t peer)
{
    if((peer>>24)!=10 && (peer>>20)!=0xac1u && (peer>>16)!=0xc0a8u)return false;
    if(!(peer&255u) || (peer&255u)==255u)return false;
    uint32_t suffix=~mask, bits=peer&suffix;
    if(!self || !mask || !bits || bits==suffix || self==peer || (suffix&(suffix+1)))return false;
    /* MoonTV sender binds one household /24; stricter DHCP masks still apply. */
    return ((self^peer)&(mask|0xffffff00u))==0;
}

static bool lan(const char *s)
{
    unsigned ip[4]={0};
    for(unsigned i=0;i<4;i++){
        if(*s<'0' || *s>'9')return false;
        if(*s=='0' && s[1]>='0' && s[1]<='9')return false;
        while(*s>='0' && *s<='9'){
            ip[i]=ip[i]*10+(unsigned)(*s++-'0');
            if(ip[i]>255)return false;
        }
        if(i!=3 && *s++!='.')return false;
    }
    if(*s || !ip[3] || ip[3]==255)return false;
    return ip[0]==10 || (ip[0]==192 && ip[1]==168) ||
           (ip[0]==172 && ip[1]>=16 && ip[1]<=31);
}

static bool copy_str(const cJSON *field,char *dst,size_t capacity,size_t min,bool ascii)
{
    if(!cJSON_IsString(field) || !field->valuestring)return false;
    const char *s=field->valuestring;
    size_t len=strlen(s);
    if(len<min || len>=capacity)return false;
    bool visible=false;
    for(size_t i=0;i<len;i++){
        unsigned char c=(unsigned char)s[i];
        if(c<32 || c==127 || (ascii && c>126))return false;
        if(c!=' ')visible=true;
    }
    if(!visible)return false;
    memcpy(dst,s,len+1);
    return true;
}

/* Before recursive cJSON, cap depth at root + one flat array. No embedded NULs. */
static bool simple(const char *s,size_t len)
{
    unsigned depth=0;
    bool quoted=false;
    for(size_t i=0;i<len;i++){
        char c=s[i];
        if(c=='\\' && quoted){
            if(++i>=len || (len-i>=5 && !memcmp(s+i,"u0000",5)))return false;
        } else if(c=='"')quoted=!quoted;
        else if(!quoted){
            if(c=='{' || c=='['){if(++depth>2)return false;}
            if(c=='}' || c==']'){if(!depth)return false;depth--;}
        }
    }
    return !quoted && !depth;
}

mb_tv_status_t mb_tv_parse(char *raw,size_t n,mb_tv_config_t *out)
{
    if(!out)return MBTV_HIDDEN;
    mb_tv_wipe(out,sizeof(*out));
    if(!raw || !n || n>MBTV_CFG_MAX || memchr(raw,0,n) || !simple(raw,n))return MBTV_HIDDEN;
    /* Caller supplies n+1 bytes; never let cJSON walk off the TF-card buffer. */
    raw[n]=0;
    const cJSON *fields[6]={0};
    static const char *keys[]={"wifi_ssid","wifi_password","host","port","channels","enabled"};
    cJSON *root=cJSON_ParseWithLengthOpts(raw,n+1,NULL,1);
    mb_tv_status_t ret=MBTV_HIDDEN;
    if(!cJSON_IsObject(root))goto done;
    cJSON *f;
    cJSON_ArrayForEach(f,root){
        unsigned j=0;while(j<6 && strcmp(f->string,keys[j]))j++;
        if(j==6 || fields[j])goto done;
        fields[j]=f;
    }
    /* Missing, false, "true", duplicate or unknown keys cannot opt in. */
    if(!cJSON_IsTrue(fields[5]))goto done;
    ret=MBTV_INVALID;
    if(!fields[4] || (cJSON_IsArray(fields[4]) && !cJSON_GetArraySize(fields[4]))){
        ret=MBTV_EMPTY;goto done;
    }
    if(!cJSON_IsArray(fields[4]) || cJSON_GetArraySize(fields[4])>MBTV_CHANNELS)goto done;
    if(!copy_str(fields[0],out->ssid,sizeof(out->ssid),1,false) ||
       !copy_str(fields[1],out->password,sizeof(out->password),8,false) ||
       !copy_str(fields[2],out->host,sizeof(out->host),7,true) || !lan(out->host))goto done;
    out->port=8754;
    if(fields[3]){
        if(!cJSON_IsNumber(fields[3]) || fields[3]->valueint<1024 || fields[3]->valueint>65535 ||
           fields[3]->valueint!=fields[3]->valuedouble)goto done;
        out->port=(uint16_t)fields[3]->valueint;
    }
    cJSON_ArrayForEach(f,fields[4]){
        if(!copy_str(f,out->names[out->count],MBTV_NAME+1,1,true))goto done;
        char *name=out->names[out->count];
        if(name[0]==' ' || name[strlen(name)-1]==' ')goto done;
        for(unsigned i=0;i<out->count;i++)if(!strcmp(name,out->names[i]))goto done;
        out->count++;
    }
    ret=MBTV_OFF;
done:
    if(cJSON_IsObject(root)){
        cJSON_ArrayForEach(f,root){
            if(cJSON_IsString(f) && f->valuestring)mb_tv_wipe(f->valuestring,strlen(f->valuestring));
        }
    }
    cJSON_Delete(root);
    if(ret!=MBTV_OFF)mb_tv_wipe(out,sizeof(*out));
    return ret;
}

bool mb_tv_running(const mb_tv_t *t)
{
    return t && t->state>=MBTV_WIFI && t->state<=MBTV_LIVE;
}
bool mb_tv_valid(const mb_tv_t *t)
{
    if(!t || t->state<=MBTV_HIDDEN || t->state>MBTV_RELOAD)return false;
    if(t->state==MBTV_EMPTY || t->state==MBTV_INVALID)return !t->count && !t->channel;
    return t->channel>0 && t->channel<=t->count && t->count<=MBTV_CHANNELS;
}
mb_action_t mb_tv_hit(const mb_tv_t *t,int x,int y)
{
    if(!mb_tv_valid(t) || !t->count)return ACT_NONE;
    if(t->state!=MBTV_RELOAD && y>=321 && y<381){
        if(x>=24 && x<155 && t->count>1)return ACT_TV_PREV;
        if(x>=167 && x<313)return ACT_TV_PLAY;
        if(x>=325 && x<456 && t->count>1)return ACT_TV_NEXT;
    }
    if(y>=396 && y<456){
        if(x>=24 && x<106)return ACT_VOL_DN;
        if(x>=374 && x<456)return ACT_VOL_UP;
        if(x>=119 && x<361)return ACT_MUTE;
    }
    return ACT_NONE;
}
int mb_tv_control(mb_tv_t *t,mb_action_t a)
{
    if(!mb_tv_valid(t) || !t->count)return -1;
    if(t->state==MBTV_RELOAD)return -1;
    bool next=mb_tv_running(t);
    if(a==ACT_DESKTOP)next=false;
    else if(a==ACT_TV_PLAY)next=!next;
    else if((a==ACT_TV_PREV || a==ACT_TV_NEXT) && t->count>1){
        t->channel=1+(t->channel-1+(a==ACT_TV_NEXT?1:t->count-1))%t->count;
    }else return -1;
    t->pixels=NULL;
    t->state=next?MBTV_WIFI:MBTV_OFF;
    return next?t->channel:0;
}
