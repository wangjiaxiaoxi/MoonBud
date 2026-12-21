#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "version.h"
#ifdef MB_COMMUNITY
#define OTA_SUFFIX "-community"
#define OTA_CHANNEL 1
#else
#define OTA_SUFFIX ""
#define OTA_CHANNEL 0
#endif
#define OTA_ASSET "MoonBud-S3-216" OTA_SUFFIX "-ota"
#define OTA_REPO "https://github.com/wangjiaxiaoxi/MoonBud/releases/"
enum { OTA_META=51, OTA_LIMIT=0x7e0000 };
typedef enum {
    UP_CLOSED,UP_IDLE,UP_CHECK,UP_OFFER,UP_CURRENT,UP_WRITE,UP_COMMIT,UP_DONE,
    UP_NETWORK,UP_MISSING,UP_INVALID,UP_STORAGE,UP_LEGACY,UP_LOW,UP_BUSY,UP_OFFLINE,UP_CANCEL
} mb_update_state_t;
typedef struct {
    mb_update_state_t state;
    char target[16];
    unsigned bytes,percent;
} mb_update_t;
static inline bool mb_up_busy(mb_update_state_t s)
{
    return s==UP_CHECK || s==UP_WRITE || s==UP_CANCEL || s==UP_COMMIT || s==UP_DONE;
}
static inline bool mb_up_cancel(mb_update_state_t s){return s==UP_CHECK || s==UP_WRITE;}
static inline uint32_t mb_u16(const uint8_t *p){return p[0]+((uint32_t)p[1]<<8);}
static inline mb_update_state_t mb_up_parse(const uint8_t *p,size_t size,mb_update_t *out)
{
    if(size<OTA_META+8 || size>OTA_META+72 || memcmp(p,"MB216AB1",8) || p[8]!=OTA_CHANNEL)return UP_INVALID;
    unsigned a=mb_u16(p+9),b=mb_u16(p+11),c=mb_u16(p+13);
    unsigned len=mb_u16(p+15)+(mb_u16(p+17)<<16);
    if(a>9999 || b>9999 || c>9999 || len<65536 || len>OTA_LIMIT)return UP_INVALID;
    unsigned x,y,z;
    if(sscanf(MB_VERSION,"%u.%u.%u",&x,&y,&z)!=3)return UP_INVALID;
    if(a<x || (a==x && (b<y || (b==y && c<=z))))return UP_CURRENT;
    snprintf(out->target,sizeof out->target,"%u.%u.%u",a,b,c);
    out->bytes=len;
    return UP_OFFER;
}
static inline bool mb_up_url(const char *url)
{
    static const char assets[]="https://release-assets.githubusercontent.com/";
    static const char path[]=OTA_REPO "download/";
    return !strncmp(url,assets,sizeof assets-1) || !strncmp(url,path,sizeof path-1);
}
static inline bool mb_up_header(const uint8_t *data,size_t n,const mb_update_t *meta)
{
    char expected[32];
    snprintf(expected,sizeof expected,"%s" OTA_SUFFIX,meta->target);
    return n>=112 && data[0]==0xe9 && mb_u16(data+12)==9 &&
           !memcmp(data+32,"\x32\x54\xcd\xab",4) &&
           !memcmp(data+48,expected,strlen(expected)+1) && !memcmp(data+80,"moonbud",8);
}
