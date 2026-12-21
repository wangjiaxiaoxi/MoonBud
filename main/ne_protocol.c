#include "ne_protocol.h"
#include <string.h>
#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>

static const cJSON *field(const cJSON *doc,const char *key)
{
    return cJSON_GetObjectItemCaseSensitive(doc,key);
}
static const char *str(const cJSON *doc,const char *key)
{
    const cJSON *x=field(doc,key);
    return cJSON_IsString(x)?x->valuestring:"";
}
int ne_code(const cJSON *doc)
{
    const cJSON *code=field(doc,"code");
    return cJSON_IsNumber(code) && code->valuedouble==code->valueint?code->valueint:-1;
}
static uint64_t id_of(const cJSON *song)
{
    const cJSON *id=field(song,"id");
    if(!cJSON_IsNumber(id) || !(id->valuedouble>=1 && id->valuedouble<=9007199254740991.0))return 0;
    uint64_t n=(uint64_t)id->valuedouble;
    return (double)n==id->valuedouble?n:0;
}

/* Only accept known fields from the first name=value pair of a TLS API
 * Set-Cookie header. Never attach account cookies to a media request. */
void ne_cookie(ne_session_t *s,const char *line)
{
    if(!s || !line)return;
    char *dst=NULL;
    size_t cap=0;
    if(!strncmp(line,"MUSIC_U=",8)){dst=s->user;cap=sizeof s->user;line+=8;}
    else if(!strncmp(line,"__csrf=",7)){dst=s->csrf;cap=sizeof s->csrf;line+=7;}
    else if(!strncmp(line,"NMTID=",6)){dst=s->visitor;cap=sizeof s->visitor;line+=6;}
    else return;
    size_t len=strcspn(line,";");
    if(len>=cap)return;
    for(size_t i=0;i<len;i++)
        if(!isalnum((unsigned char)line[i]) && !strchr("+/=_-.%~",line[i]))return;
    memset(dst,0,cap);
    memcpy(dst,line,len);
}

/* Only the confirmed QR poll may supply a body cookie. Match a whole
 * cookie name and reuse the same limits and character rules as headers. */
bool ne_login_confirmed(ne_session_t *s,const cJSON *doc)
{
    if(!s || ne_code(doc)!=803)return false;
    if(*s->user)return true;
    const char *p=str(doc,"cookie");
    if(!*p)p=str(field(doc,"data"),"cookie");
    if(strlen(p)>4096 || strpbrk(p,"\r\n"))return false;
    const char *user=NULL;
    while(*p){
        while(*p==' ' || *p=='\t')p++;
        if(!strncmp(p,"MUSIC_U=",8)){
            if(user)return false;
            user=p;
        }
        p+=strcspn(p,";");
        if(*p)p++;
    }
    if(user)ne_cookie(s,user);
    return *s->user!=0;
}

bool ne_key(const cJSON *doc,char out[NE_KEY])
{
    const char *key=str(doc,"unikey");
    if(!*key)key=str(field(doc,"data"),"unikey");
    size_t n=strlen(key);
    if(ne_code(doc)!=200 || !n || n>=NE_KEY)return false;
    for(size_t i=0;i<n;i++)
        if(!isalnum((unsigned char)key[i]) && !strchr("_-.",key[i]))return false;
    memcpy(out,key,n+1);
    return true;
}

bool ne_qr_link(char out[NE_LINK],const char *key,const char *device,int64_t ms)
{
    if(!key || !*key || strlen(key)>=NE_KEY || !device || strlen(device)!=32 ||
       strspn(device,"0123456789abcdef")!=32 || ms<0)return false;
    for(const char *p=key;*p;p++)
        if(!isalnum((unsigned char)*p) && !strchr("_-.",*p))return false;
    int n=snprintf(out,NE_LINK,"https://music.163.com/login?codekey=%s",key);
    if(n<=0 || n>=NE_LINK)return false;
    int extra=snprintf(out+n,NE_LINK-n,"&chainId=v1_%s_pc_login_%" PRId64,device,ms);
    // Version 10-M holds 213 bytes in byte mode. Never truncate the key.
    if(extra<=0 || n+extra>=NE_LINK || n+extra>213)out[n]=0;
    return true;
}

static void caption(char dst[NE_NAME],const char *src)
{
    size_t n=strlen(src);
    if(n>=NE_NAME){
        n=NE_NAME-1;
        while(n && ((unsigned char)src[n]&0xc0)==0x80)n--;
    }
    memcpy(dst,src,n);dst[n]=0;
}
static uint64_t positive(const cJSON *num)
{
    if(!cJSON_IsNumber(num) || !(num->valuedouble>=1 && num->valuedouble<=9007199254740991.0))return 0;
    uint64_t n=(uint64_t)num->valuedouble;
    return (double)n==num->valuedouble?n:0;
}
uint64_t ne_account(const cJSON *doc)
{
    if(ne_code(doc)!=200)return 0;
    uint64_t id=positive(field(field(doc,"profile"),"userId"));
    return id?id:id_of(field(doc,"account"));
}
size_t ne_lists(const cJSON *doc,uint64_t uid,bool liked,ne_track_t *out)
{
    const cJSON *lists=field(doc,"playlist"),*item;
    if(!uid || !out || ne_code(doc)!=200 || !cJSON_IsArray(lists))return 0;
    size_t n=0;
    cJSON_ArrayForEach(item,lists){
        bool fav=positive(field(item,"userId"))==uid && positive(field(item,"specialType"))==5;
        if(fav!=liked || !id_of(item) || !*str(item,"name"))continue;
        out[n]=(ne_track_t){.id=id_of(item)};
        caption(out[n].title,str(item,"name"));
        if(++n==NE_MAX || liked)break;
    }
    return n;
}
bool ne_search_path(char path[160],const char *query)
{
    if(!query || !*query || strlen(query)>=NE_KEYWORD || !query[strspn(query," ")])return false;
    char encoded[NE_KEYWORD*3];size_t used=0;
    for(const unsigned char *p=(const unsigned char *)query;*p;p++){
        if(*p<32 || *p>126)return false;
        if(isalnum(*p))encoded[used++]=(char)*p;
        else {snprintf(encoded+used,4,"%%%02X",(unsigned)*p);used+=3;}
    }
    encoded[used]=0;
    int n=snprintf(path,160,"/api/cloudsearch/pc?s=%s&type=1&offset=0&limit=40",encoded);
    return n>0 && n<160;
}
static bool timestamp(const char **cursor,const char *end,uint32_t *ms)
{
    const char *p=*cursor;
    if(end-p<7 || *p++!='[')return false;
    unsigned m=0,s=0,f=0;
    if(!isdigit((unsigned char)*p))return false;
    while(p<end && isdigit((unsigned char)*p)){
        m=m*10+(*p++-'0');
        if(m>999)return false;
    }
    if(end-p<4 || *p++!=':' || !isdigit((unsigned char)p[0]) || !isdigit((unsigned char)p[1]))return false;
    s=(p[0]-'0')*10+p[1]-'0';p+=2;
    if(s>=60)return false;
    if(*p=='.'){
        p++;
        for(unsigned k=100;k && p<end && isdigit((unsigned char)*p);k/=10)f+=(*p++-'0')*k;
    }
    if(p>=end || *p++!=']')return false;
    *ms=(60*m+s)*1000+f;*cursor=p;return true;
}
void ne_lyrics(const cJSON *doc,ne_lyrics_t *out)
{
    out->count=0;
    if(ne_code(doc)!=200)return;
    const char *p=str(field(doc,"lrc"),"lyric");
    while(*p && out->count<NE_LINES){
        const char *end=p+strcspn(p,"\r\n"),*text=p;
        uint32_t ms;
        while(timestamp(&text,end,&ms)){}
        while(p<text && out->count<NE_LINES && timestamp(&p,end,&ms)){
            unsigned i=out->count++;
            while(i && out->row[i-1].ms>ms){out->row[i]=out->row[i-1];i--;}
            out->row[i].ms=ms;
            size_t n=(size_t)(end-text);
            if(n>=NE_NAME){
                n=NE_NAME-1;
                while(n && (text[n]&0xc0)==0x80)n--;
            }
            memcpy(out->row[i].text,text,n);out->row[i].text[n]=0;
        }
        p=end+strspn(end,"\r\n");
    }
}
size_t ne_tracks(const cJSON *doc,ne_track_t *songs)
{
    if(ne_code(doc)!=200 || !songs)return 0;
    const cJSON *list=field(field(doc,"data"),"dailySongs");
    if(!list)list=field(field(doc,"playlist"),"tracks");
    if(!list)list=field(field(doc,"result"),"songs");
    if(!list)list=field(doc,"data"); /* personal FM returns a data array */
    if(!cJSON_IsArray(list))return 0;
    size_t n=0;
    const cJSON *song;
    cJSON_ArrayForEach(song,list){
        uint64_t id=id_of(song);
        const char *title=str(song,"name");
        if(!id)continue;
        const cJSON *artists=field(song,"ar");
        if(!artists)artists=field(song,"artists");
        songs[n].id=id;
        const cJSON *album=field(song,"al");
        if(!album)album=field(song,"album");
        const char *picture=str(album,"picUrl");
        size_t length=strcspn(picture,"?");
        if(length>=sizeof songs[n].picture)length=0;
        memcpy(songs[n].picture,picture,length);
        songs[n].picture[length]=0;
        uint64_t duration=positive(field(song,"dt"));
        if(!duration)duration=positive(field(song,"duration"));
        songs[n].seconds=duration<86400000?(uint32_t)(duration/1000):0;
        /* Preserve a playable chart slot when the server omits its title. */
        if(title[strspn(title," \t\r\n")])caption(songs[n].title,title);
        else snprintf(songs[n].title,NE_NAME,"歌曲 #%" PRIu64,id);
        caption(songs[n].artist,str(cJSON_GetArrayItem(artists,0),"name"));
        if(++n==NE_MAX)break;
    }
    return n;
}

size_t ne_pod_items(const cJSON *doc,bool episodes,ne_track_t *out,bool *more,char art[NE_ART*NE_TILES])
{
    size_t limit=episodes?NE_BATCH:NE_TILES;
    *more=false;memset(art,0,NE_ART*NE_TILES);
    const cJSON *list=field(doc,episodes?"programs":"djRadios"),*item;
    if(ne_code(doc)!=200 || !cJSON_IsArray(list))return 0;
    size_t n=0;
    cJSON_ArrayForEach(item,list){
        if(!*str(item,"name"))continue;
        uint64_t id=episodes?id_of(field(item,"mainSong")):id_of(item);
        if(episodes && !id)id=positive(field(item,"mainTrackId"));
        if(!id)continue;
        out[n]=(ne_track_t){.id=id};
        caption(out[n].title,str(item,"name"));
        if(episodes){
            const cJSON *radio=field(item,"radio");
            const char *cover=str(radio,"picUrl");
            if(!*cover)cover=str(item,"coverUrl");
            if(!art[0] && strlen(cover)<NE_ART)strcpy(art,cover);
            caption(out[n].artist,str(radio,"name"));
            uint64_t ms=positive(field(item,"duration"));
            if(ms<86400000)out[n].seconds=ms/1000;
        }else{
            const char *pic=str(item,"picUrl");
            if(strlen(pic)<NE_ART)strcpy(art+n*NE_ART,pic);
        }
        if(++n==limit)break;
    }
    *more=cJSON_IsTrue(field(doc,"more")) || cJSON_GetArraySize(list)>(int)limit;
    return n;
}

bool ne_cdn(const char *url)
{
    if(!url || strncmp(url,"https://",8) || strlen(url)>=NE_URL)return false;
    const char *host=url+8,*slash=strchr(host,'/');
    if(!slash || !slash[1] || slash-host>253)return false;
    for(const char *p=host;*p;p++){
        if(*p<33 || *p>126 || *p=='\\' || *p=='#')return false;
        if(p<slash && !isalnum((unsigned char)*p) && *p!='-' && *p!='.')return false;
    }
    const char *zones[]={".music.126.net",".music.163.com"};
    for(unsigned i=0;i<sizeof zones/sizeof zones[0];i++){
        size_t n=strlen(zones[i]);
        if((size_t)(slash-host)>n && !memcmp(slash-n,zones[i],n))return true;
    }
    return false;
}
bool ne_media(const cJSON *doc,uint64_t expected,char out[NE_URL])
{
    const cJSON *data=field(doc,"data");
    if(ne_code(doc)!=200 || !expected || !cJSON_IsArray(data))return false;
    const cJSON *song=cJSON_GetArrayItem(data,0);
    if(id_of(song)!=expected || ne_code(song)!=200)return false;
    const cJSON *trial=field(song,"freeTrialInfo");
    if(trial && !cJSON_IsNull(trial))return false;
    const char *type=str(song,"type");
    if(strcmp(type,"mp3") && strcmp(type,"MP3"))return false;
    const char *url=str(song,"url");
    if(!strncmp(url,"http://",7)){
        if(strlen(url)+1>=NE_URL)return false;
        memcpy(out,"https:",6);strcpy(out+6,url+5);
    }else{
        if(!ne_cdn(url))return false;
        strcpy(out,url);
    }
    return ne_cdn(out);
}

/* The chip decoder accepts one complete Layer III frame, while HTTP
 * reads can stop anywhere. Reject free-format, reserved and sub-16 kHz. */
size_t ne_mp3_frame(const uint8_t *p,size_t len)
{
    if(len<4 || p[0]!=0xff || (p[1]&0xe6)!=0xe2)return 0;
    unsigned version=(p[1]>>3)&3,rate=(p[2]>>2)&3,br=p[2]>>4;
    if(version<2 || rate==3 || !br || br==15)return 0;
    static const unsigned hz[]={44100,48000,32000};
    static const unsigned kbps[2][15]={
        {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160},
        {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320}
    };
    // MPEG-2 halves both the frame duration coefficient and sample rate.
    return 144000*kbps[version-2][br]/hz[rate]+((p[2]>>1)&1);
}

/* Integrate the stereo average over each 16 kHz output interval. Keep the
 * fractional part across MP3 frames, including 44.1 kHz sources. */
size_t ne_mono(ne_resample_t *s,const int16_t *samples,size_t frames,
               unsigned channels,unsigned hz,int16_t *out)
{
    if(hz<16000 || hz>48000 || (channels!=1 && channels!=2))return 0;
    size_t count=0;
    for(size_t i=0;i<frames;i++){
        int x=channels==1?samples[i]:((int)samples[i*2]+samples[i*2+1])/2;
        unsigned left=hz-s->phase;
        if(left>16000){s->phase+=16000;s->sum+=x*16000;continue;}
        s->sum+=(int64_t)x*left;
        out[count++]=(int16_t)(s->sum/hz);
        s->phase=16000-left;
        s->sum=(int64_t)x*s->phase;
    }
    return count;
}
