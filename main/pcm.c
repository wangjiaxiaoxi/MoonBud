#include "pcm.h"
#include <string.h>
#include <limits.h>

static uint16_t u16(const uint8_t *p) {return (uint16_t)(p[0] | ((uint16_t)p[1]<<8));}
static uint32_t u32(const uint8_t *p) {return u16(p) | ((uint32_t)u16(p+2)<<16);}

static bool read_frame(mb_pcm_t *p, int16_t *sample)
{
    if (!p->remaining) return false;
    uint32_t width = 2u * p->channels;
    if (p->cursor == p->buffered) {
        uint32_t n = p->remaining < sizeof(p->data) ? p->remaining : sizeof(p->data);
        p->cursor = 0;
        p->buffered = fread(p->data,1,n,p->file);
        if (p->buffered != n) {p->failed=true; p->remaining=0; return false;}
    }
    const uint8_t *frame = p->data + p->cursor;
    int s=(int16_t)u16(frame);
    if (p->channels == 2) s=(s+(int16_t)u16(frame+2))/2;
    p->cursor += width;
    p->remaining -= width;
    *sample = (int16_t)s;
    return true;
}

bool mb_pcm_open(mb_pcm_t *p, FILE *f)
{
    if (!f || !p) return false;
    *p=(mb_pcm_t){.file=f,.finished=true};
    uint8_t h[16];
    if (fseek(f,0,SEEK_END)) return false;
    long bytes=ftell(f);
    if (bytes < 44 || fseek(f,0,SEEK_SET) || fread(h,1,12,f)!=12 ||
        memcmp(h,"RIFF",4) || memcmp(h+8,"WAVE",4)) return false;
    uint64_t end=8ull+u32(h+4);
    if (end > (uint64_t)bytes || end < 44 || end > INT32_MAX) return false;
    uint64_t at=12;
    for (int chunks=0;chunks<128 && at+8<=end;chunks++) {
        if (fseek(f,(long)at,SEEK_SET) || fread(h,1,8,f)!=8) return false;
        uint32_t n=u32(h+4);
        at += 8;
        if (at+(uint64_t)n > end) return false;
        if (!memcmp(h,"fmt ",4)) {
            if (n<16 || fread(h,1,16,f)!=16 || u16(h)!=1 || u16(h+14)!=16) return false;
            unsigned ch=u16(h+2), hz=u32(h+4);
            if ((ch!=1 && ch!=2) || hz<8000 || hz>48000 ||
                u16(h+12)!=ch*2 || u32(h+8)!=hz*ch*2) return false;
            p->channels=(uint8_t)ch; p->hz=hz;
        } else if (!memcmp(h,"data",4)) {
            if (!p->hz || n == 0 || n % (2*p->channels)) return false;
            p->remaining=n;
            if (!read_frame(p,&p->prev)) return false;
            if (!read_frame(p,&p->next)) {
                if (p->failed) return false;
                p->next=p->prev; p->buffered=0;
            }
            p->finished=false;
            return true;
        }
        at+=n+(n&1u);
    }
    return false;
}

/* Linear rational resampling. No per-frame fseek or heap allocation. */
size_t mb_pcm_pull(mb_pcm_t *p, int16_t *mono, size_t count)
{
    if (!p || !mono || !p->hz) return 0;
    size_t i=0;
    while(i<count && !p->finished) {
        mono[i++]=(int16_t)(p->prev+((int32_t)p->next-p->prev)*(int32_t)p->phase/MB_HZ);
        p->phase+=p->hz;
        while(p->phase>=MB_HZ) {
            p->phase-=MB_HZ;
            if (p->buffered == 0) {p->finished=true;break;}
            p->prev=p->next;
            if (!read_frame(p,&p->next)) {
                p->next=p->prev;
                p->buffered=0;
                if (p->failed) {p->finished=true;break;}
            }
        }
    }
    return i;
}

/* Original, softly articulated bell phrase. No external assets, no SD required. */
size_t mb_tune_pull(uint32_t *cursor, int16_t *mono, size_t count)
{
    static const uint16_t notes[]={
        392,494,587,740,659,0,587,494,440,494,587,0,392,440,494,0,
        330,392,494,587,554,0,494,440,392,494,440,330,294,0,392,0,
        494,587,784,740,587,0,659,494,440,587,554,0,494,392,440,0,
        330,392,440,494,587,0,494,440,392,0,294,330,392,0,0,0};
    const unsigned step=5600;
    const size_t n=sizeof(notes)/sizeof(notes[0]);
    size_t i=0;
    for(;i<count && *cursor<n*step;(*cursor)++,i++){
        uint32_t t=*cursor%step;
        uint32_t hz=notes[*cursor/step];
        if (!hz) {mono[i]=0;continue;}
        int x=(int)((t*hz)%MB_HZ);
        int a=(x<4000?x:(x<12000?8000-x:x-16000));
        unsigned env=t<128 ? t*32 : (step-t)*4096/(step-128);
        mono[i]=(int16_t)(a*2*(int)env/4096);
    }
    return i;
}
