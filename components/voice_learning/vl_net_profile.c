#include <stddef.h>
#include <errno.h>
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#include <stdio.h>
#include <string.h>
#include "vl_net_profile.h"
#include "xz_protocol.h"

enum { PROFILE_MAX=1024 };
void vl_secret_clear(void *p,size_t n)
{
    volatile unsigned char *w=p;
    while(n--)*w++=0;
}
static bool enabled_ascii(const char *s,size_t low,size_t high,bool nonascii)
{
    size_t n=strlen(s);
    if(n<low || n>high)return false;
    for(const unsigned char *p=(const unsigned char *)s;*p;p++)
        if(*p<32 || *p==127 || (!nonascii && *p>126))return false;
    return true;
}
static void wipe_values(cJSON *node)
{
    for(cJSON *p=node;p;p=p->next){
        if(cJSON_IsString(p) && p->valuestring)vl_secret_clear(p->valuestring,strlen(p->valuestring));
        if(p->child)wipe_values(p->child);
    }
}
bool vl_profile_parse(vl_profile_t *out,const char *buffer,size_t n)
{
    if(!out)return false;
    vl_secret_clear(out,sizeof(*out));
    if(!buffer || !n || n>PROFILE_MAX)return false;
    if(n>=3 && !memcmp(buffer,"\xef\xbb\xbf",3)){buffer+=3;n-=3;}
    cJSON *obj=xz_json(buffer,n);
    if(!obj)return false;
    unsigned seen=0;
    bool ok=true;
    for(cJSON *it=obj->child;it && ok;it=it->next){
        const char *key=it->string?it->string:"";
        const char *s=cJSON_IsString(it)?it->valuestring:"";
        unsigned tag=!strcmp(key,"wifi_ssid")?1:!strcmp(key,"wifi_password")?2:
                     !strcmp(key,"xiaozhi_enabled")?4:!strcmp(key,"ota_url")?8:0;
        if(!tag || (seen&tag)){ok=false;break;}
        seen|=tag;
        switch(tag){
        case 1:
            ok=enabled_ascii(s,1,32,true);
            if(ok)strcpy(out->ssid,s);
            break;
        case 2:
            ok=enabled_ascii(s,8,63,false);
            if(ok)strcpy(out->password,s);
            break;
        case 4:ok=cJSON_IsBool(it);break; /* legacy opt-in is deliberately not consent */
        case 8:ok=!strcmp(s,XZ_DEFAULT_OTA);break; /* old example accepted, no custom host */
        default:ok=false;break;
        }
    }
    ok=ok && (seen&3)==3;
    wipe_values(obj);cJSON_Delete(obj);
    if(!ok)vl_secret_clear(out,sizeof(*out));
    return ok;
}
vl_sta_start_t vl_profile_load(vl_profile_t *out)
{
    vl_secret_clear(out,sizeof(*out));
#ifdef ESP_PLATFORM
    FILE *f=fopen(CONFIG_BSP_SD_MOUNT_POINT "/moonbud.json","rb");
#else
    FILE *f=fopen("tests/.local/fixture-moonbud.json","rb");
#endif
    if(!f)return errno==ENOENT?VL_STA_MISSING:VL_STA_READ_ERROR;
    char bytes[PROFILE_MAX+1];
    size_t n=fread(bytes,1,sizeof(bytes),f);
    bool read_error=ferror(f)!=0;
    bool ok=!read_error && vl_profile_parse(out,bytes,n);
    fclose(f);
    vl_secret_clear(bytes,sizeof(bytes));
    return read_error?VL_STA_READ_ERROR:ok?VL_STA_STARTED:VL_STA_INVALID;
}
