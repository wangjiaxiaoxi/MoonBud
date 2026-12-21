#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Byte-bounded temporary display data, never part of settings or telemetry. */
enum { MB_CAPTION_BYTES=112, MB_CAPTION_USER=0, MB_CAPTION_BOT=1, MB_CAPTION_TOP=357 };
typedef struct { char line[2][MB_CAPTION_BYTES]; } mb_caption_lines_t;

static inline void mb_caption_wipe(void *data,size_t n)
{
    volatile unsigned char *p=data;
    while(n--)*p++=0;
}
static inline bool mb_caption_any(const mb_caption_lines_t *c)
{
    return c->line[MB_CAPTION_USER][0] || c->line[MB_CAPTION_BOT][0];
}

/* Accept only complete UTF-8, flatten whitespace, and drop formatting,
 * zero-width, bidi and control characters; never synthesize speech text. */
static inline bool mb_caption_text(char out[MB_CAPTION_BYTES],const char *text)
{
    mb_caption_wipe(out,MB_CAPTION_BYTES);
    if(!text)return false;
    const unsigned char *p=(const unsigned char *)text;
    size_t n=0,walked=0;bool space=false,clipped=false;
    while(*p && walked<384){
        unsigned first=*p;
        unsigned len=first<0x80?1:first>=0xc2 && first<=0xdf?2:
            first>=0xe0 && first<=0xef?3:first>=0xf0 && first<=0xf4?4:0;
        if(!len)goto invalid;
        uint32_t cp=len==1?first:first&(0x7f>>len);
        for(unsigned i=1;i<len;i++){
            if((p[i]&0xc0)!=0x80)goto invalid;
            cp=(cp<<6)|(p[i]&63);
        }
        if((len==3 && (cp<0x800 || (cp>=0xd800 && cp<=0xdfff))) ||
           (len==4 && (cp<0x10000 || cp>0x10ffff)))goto invalid;
        if(cp==32 || cp==9 || cp==10 || cp==13 || cp==0x3000 || cp==0xa0)space=n!=0;
        else if(cp>=33 && !(cp>=0x7f && cp<=0x9f) && !(cp>=0x200b && cp<=0x200f) &&
                !(cp>=0x2028 && cp<=0x202e) && !(cp>=0x2060 && cp<=0x206f) && cp!=0xfeff){
            if(n+len+(space?1:0)>MB_CAPTION_BYTES-4){clipped=true;break;}
            if(space)out[n++]=' ';
            memcpy(out+n,p,len);n+=len;space=false;
        }
        walked+=len;p+=len;
    }
    if(n && (clipped || *p))memcpy(out+n,"\xe2\x80\xa6",3);
    return n!=0;
invalid:
    mb_caption_wipe(out,MB_CAPTION_BYTES);
    return false;
}
