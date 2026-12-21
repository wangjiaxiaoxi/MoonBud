#include "mb_tv_wire.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>

int tv_request(char *dst,size_t cap,const char *target,unsigned channel)
{
    if(!dst || !target || !channel || channel>8 || !*target || strspn(target,".0123456789:")!=strlen(target))return 0;
    int size=snprintf(dst,cap,"GET /moon/%u HTTP/1.0\r\nHost: %s\r\nAccept: application/x-moontv\r\nConnection: close\r\n\r\n",channel,target);
    return size>0 && (size_t)size<cap?size:0;
}

tv_http_t tv_reply(tv_exact_t get, void *ctx)
{
    char line[384];
    unsigned used=0, lines=0;
    bool correct_type=false;
    for(unsigned n=0;n<2048;n++){
        uint8_t b;
        if(!get(ctx,&b,1) || !b || b>=127 || (b<32 && b!='\t' && b!='\r' && b!='\n'))return TV_HTTP_INVALID;
        if(b!='\n'){
            if(used>=sizeof(line)-1 || (used && line[used-1]=='\r'))return TV_HTTP_INVALID;
            line[used++]=(char)b;continue;
        }
        if(!used || line[used-1]!='\r')return TV_HTTP_INVALID;
        line[--used]=0;
        if(!lines++){
            if(used<12 || (strncmp(line,"HTTP/1.0 ",9) && strncmp(line,"HTTP/1.1 ",9)) ||
               (used>12 && line[12]!=' '))return TV_HTTP_INVALID;
            if(!memcmp(line+9,"404",3))return TV_HTTP_NO_CHANNEL;
            if(memcmp(line+9,"200",3))return TV_HTTP_INVALID;
        } else if(!used) return correct_type?TV_HTTP_OK:TV_HTTP_INVALID;
        else {
            char *value=strchr(line,':');
            if(!value || value==line || strcspn(line," \t")<(size_t)(value-line))return TV_HTTP_INVALID;
            *value++=0;
            while(*value==' ' || *value=='\t')value++;
            if(!strcasecmp(line,"Content-Type")){
                if(correct_type || strcasecmp(value,"application/x-moontv"))return TV_HTTP_INVALID;
                correct_type=true;
            }
            if(!strcasecmp(line,"Content-Length") || !strcasecmp(line,"Transfer-Encoding") ||
               !strcasecmp(line,"Content-Encoding"))return TV_HTTP_INVALID;
        }
        used=0;
    }
    return TV_HTTP_INVALID;
}

static uint32_t le32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

static bool header(tv_exact_t get,void *ctx,char kind,uint32_t pts,uint32_t *size)
{
    uint8_t h[16];
    if(!get(ctx,h,sizeof(h)) || memcmp(h,"MTV1",4) || h[4]!=kind ||
       h[5] || h[6] || h[7] || le32(h+8)!=pts)return false;
    *size=le32(h+12);
    return true;
}

static unsigned be16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}

/* Keep JPEG handed to the target codec in the narrow, single-scan
 * 420 profile used by the bridge. Check segment bodies, referenced tables
 * and all marker lengths before relying on the library's entropy decoder. */
static bool table_groups(const uint8_t *p,size_t n,bool q,uint8_t *tables)
{
    if(!n)return false;
    while(n){
        unsigned tag=*p++;n--;
        unsigned id=tag&15u, mode=tag>>4;
        if(id>3 || mode>(q?0u:1u))return false;
        unsigned bit=1u<<(id+4*mode);
        if(*tables&bit)return false;
        if(q){
            if(n<64)return false;
            for(unsigned j=0;j<64;j++)if(!p[j])return false;
            p+=64;n-=64;
        }else{
            if(n<16)return false;
            unsigned symbols=0,space=1;
            for(unsigned j=0;j<16;j++){
                space*=2;
                if(p[j]>space)return false;
                space-=p[j];symbols+=p[j];
            }
            if(!symbols || symbols>256 || n-16<symbols)return false;
            p+=16;n-=16;
            uint8_t seen[32]={0};
            for(unsigned j=0;j<symbols;j++){
                unsigned x=p[j], low=x&15u, bit=1u<<(x&7u);
                if((mode==0 && x>11) ||
                   (mode==1 && x && x!=240 && (!low || low>10)) ||
                   (seen[x>>3]&bit))return false;
                seen[x>>3]|=bit;
            }
            p+=symbols;n-=symbols;
        }
        *tables|=bit;
    }
    return true;
}
bool tv_baseline(const uint8_t *p,size_t n)
{
    if(!p || n<40 || n>TV_JPEG_MAX || p[0]!=255 || p[1]!=216 || p[n-2]!=255 || p[n-1]!=217)return false;
    size_t i=2;
    bool sof=false;
    uint8_t q=0,h=0,need=0;
    while(i+4<=n-2){
        if(p[i++]!=255)return false;
        uint8_t m=p[i++];
        unsigned k=be16(p+i);
        if(k<2 || k>n-2-i)return false;
        if(m==0xc0){
            if(sof || k!=17 || p[i+2]!=8 || be16(p+i+3)!=TV_HEIGHT ||
               be16(p+i+5)!=TV_WIDTH || p[i+7]!=3)return false;
            for(unsigned c=0;c<3;c++){
                const uint8_t *x=p+i+8+3*c;
                if(x[0]!=c+1 || x[1]!=(c?0x11:0x22) || x[2]>3)return false;
                need|=(uint8_t)(1u<<x[2]);
            }
            sof=true;
        }else if(m==0xdb){
            if(!table_groups(p+i+2,k-2,true,&q))return false;
        }else if(m==0xc4){
            if(!table_groups(p+i+2,k-2,false,&h))return false;
        }else if(m==0xda){
            if(!sof || (q&need)!=need || k!=12 || p[i+2]!=3 || i+k>=n-2 ||
               p[i+9]!=0 || p[i+10]!=63 || p[i+11]!=0)return false;
            for(unsigned c=0;c<3;c++){
                const uint8_t *x=p+i+3+2*c;
                unsigned dc=x[1]>>4,ac=x[1]&15u;
                if(x[0]!=c+1 || dc>3 || ac>3 || !(h&(1u<<dc)) || !(h&(16u<<ac)))return false;
            }
            i+=k;
            while(i<n-2){
                if(p[i++]!=255)continue;
                if(i>=n-2)return false;
                uint8_t x=p[i++];
                if(x!=0 && !(x>=0xd0 && x<=0xd7))return false;
            }
            return i==n-2;
        }else if(m==0xdd){
            if(k!=4)return false;
        }else if(m!=0xfe && (m<0xe0 || m>0xef))return false;
        i+=k;
    }
    return false;
}

bool tv_packet(tv_exact_t get,void *ctx,uint32_t pts,tv_bundle_t *b)
{
    uint32_t n;
    if(!header(get,ctx,'V',pts,&n) || n>TV_JPEG_MAX || n<40 ||
       !get(ctx,b->video,n) || !tv_baseline(b->video,n))return false;
    b->size=n;
    b->pts=pts;
    for(unsigned half=0;half<2;half++){
        if(!header(get,ctx,'A',pts+50*half,&n) || n!=TV_BYTES/2 ||
           !get(ctx,b->pcm+half*(TV_BYTES/2),n))return false;
    }
    return true;
}

bool tv_playable(bool playing,unsigned queued)
{
    return queued>=(playing?1u:TV_START);
}

