#pragma once
#include <stdint.h>
#include <stddef.h>

// Keep the existing low-volume curve. Above 50% use the rest of the
// ES8311's normal range, reaching 0 dB at the last step.
static inline unsigned mb_codec_volume(unsigned percent)
{
    if(percent>=100)return 100;
    return percent<=50?(percent*88+50)/100:44+((percent-50)*56+25)/50;
}
// Q12 gain. At the top of the slider, lift quiet material by up to 6 dB.
// Look ahead over the complete output block before scaling any sample.
// Reduce immediately for peaks and recover over roughly 200 ms at 16 kHz.
static inline unsigned mb_block_gain(const int16_t *pcm,size_t count,unsigned percent,unsigned previous)
{
    if(percent<=75 || !count)return 4096;
    unsigned peak=0;
    for(size_t i=0;i<count;i++){
        int s=pcm[i];
        unsigned a=(unsigned)(s<0?-s:s);
        if(a>peak)peak=a;
    }
    unsigned target=4096+(percent>=100?4096:(percent-75)*4096/25);
    if(peak>0){
        unsigned limit=32767u*4096/peak;
        if(limit<4096)limit=4096;
        if(target>limit)target=limit;
    }
    unsigned release=previous+(unsigned)count*4096/3200+1;
    return target<release?target:release;
}
static inline int16_t mb_output_sample(int16_t sample,unsigned percent,unsigned scale)
{
    return percent?(int16_t)((int32_t)sample*(int32_t)scale/4096):0;
}

// Exclude quiet padding between words from the lip movement signal.
static inline int mb_voice_audible(const int16_t *samples,size_t count)
{
    uint64_t magnitude=0;
    for(size_t i=0;i<count;i+=8){
        int sample=samples[i];
        magnitude+=sample<0?-sample:sample;
    }
    return magnitude>96*((count+7)/8);
}
