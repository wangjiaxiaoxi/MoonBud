#pragma once
#include "ne_protocol.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "podcast_catalog.h"
enum { MEDIA_CHANNELS=6, MEDIA_URL=768 };
typedef struct {char name[NE_NAME],url[MEDIA_URL];uint32_t duration;uint64_t album;} mb_episode_t;
static inline const char *radio_url(unsigned index)
{
    static const char *urls[MEDIA_CHANNELS]={
        "http://lhttp.qingting.fm/live/4804/64k.mp3",
        "http://lhttp.qingting.fm/live/4915/64k.mp3",
        "http://lhttp.qingting.fm/live/20500149/64k.mp3",
        "http://lhttp.qingting.fm/live/1262/64k.mp3",
        "http://ice6.somafm.com/groovesalad-128-mp3",
        "http://lhttp.qingting.fm/live/276/64k.mp3"
    };
    return index<MEDIA_CHANNELS?urls[index]:NULL;
}
static inline bool podcast_url(const char *url)
{
    if(!url || strlen(url)>=MEDIA_URL || (strstr(url,"https://jt.ximalaya.com/")!=url &&
        strstr(url,"https://podcast.xmcdn.com/")!=url && strstr(url,"https://aod.cos.tx.xmcdn.com/")!=url))return false;
    for(const unsigned char *p=(const unsigned char *)url;*p;p++)
        if(*p<33 || *p>=127 || *p=='\\' || *p=='#')return false;
    return true;
}
static inline void rss_title(char *dst,const char *text,const char *end)
{
    if(end-text>=12 && !strncmp(text,"<![CDATA[",9) && !strncmp(end-3,"]]>",3)){text+=9;end-=3;}
    size_t n=0;
    while(text<end && n<NE_NAME-1){
        if(*text=='&'){
            const char *entities[]={"&amp;","&quot;","&apos;","&lt;","&gt;"};
            unsigned i=0;
            while(i<5 && strncmp(text,entities[i],strlen(entities[i])))i++;
            if(i<5){dst[n++]="&\"'<>"[i];text+=strlen(entities[i]);continue;}
        }
        unsigned b=(unsigned char)*text;
        size_t len=b<128?1:b<224?2:b<240?3:4;
        if((size_t)(end-text)<len || n+len>=NE_NAME)break;
        if(b>=32){memcpy(dst+n,text,len);n+=len;}
        text+=len;
    }
    dst[n]=0;
}
/* Only fixed children's albums. Require a clean rating on each episode.
 * Check the redirect target again before connecting. */
static inline unsigned rss_items(char *xml,mb_episode_t *out)
{
    unsigned n=0;
    char *p=xml;
    while(n<NE_ROWS && (p=strstr(p,"<item>"))){
        char *end=strstr(p,"</item>");
        if(!end)break;
        *end=0;
        char *title=strstr(p,"<title>"),*enc=strstr(p,"<enclosure"),*dur=strstr(p,"<itunes:duration>");
        bool clean=strstr(p,"<itunes:explicit>false</itunes:explicit>") ||
                   strstr(p,"<itunes:explicit>no</itunes:explicit>");
        p=end+7;
        if(!clean || !title || !enc || !strspn(enc+10," \t\r\n"))continue;
        title+=7;
        char *last=strstr(title,"</title>"),*url=strstr(enc,"url=\""),*close=strchr(enc,'>');
        if(!last || !url || !close || url>=close)continue;
        url+=5;
        char *stop=strchr(url,'"');
        if(!stop || stop>=close)continue;
        *stop=0;
        if(!podcast_url(url))continue;
        for(char *amp=url;(amp=strstr(amp,"&amp;"));amp++)
            memmove(amp+1,amp+5,strlen(amp+5)+1);
        mb_episode_t *e=&out[n];
        char *suffix=strstr(title,"｜儿童科普");
        if(!suffix || suffix>=last)suffix=strstr(title," | 亲亲");
        if(suffix && suffix>title && suffix<last){
            if(!strncmp(title,"<![CDATA[",9))title+=9;
            last=suffix;
        }
        rss_title(e->name,title,last);
        if(!e->name[0])continue;
        strcpy(e->url,url);e->duration=0;
        if(dur){
            unsigned a=0,b=0,c=0;
            int fields=sscanf(dur+17,"%3u:%2u:%2u",&a,&b,&c);
            if(fields==3 && a<24 && b<60 && c<60)e->duration=a*3600+b*60+c;
            else if(fields==2 && b<60)e->duration=a*60+b;
        }
        n++;
    }
    return n;
}
