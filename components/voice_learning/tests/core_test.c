#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../vl_core.h"
#include "game_audio.h"

int main(void)
{
    assert(VL_CARD_COUNT == 120);
    assert(VL_GAME_BASE==VL_CARD_COUNT+8);
    assert(GAME_CLIP_COUNT==13 && VL_CLIP_COUNT==VL_GAME_BASE+GAME_CLIP_COUNT);
    assert(strcmp(vl_cards[0].glyph, "\xe6\x9c\x88")==0);
    FILE *f=fopen("assets/voicebank.bin","rb");
    assert(f);
    assert(fseek(f,0,SEEK_END)==0);
    assert(ftell(f)==(long)vl_clip_offsets[VL_CLIP_COUNT]);
    rewind(f);
    unsigned long total=0;
    for (unsigned i=0;i<VL_CLIP_COUNT;++i) {
        vl_ima_t s={0};
        int peak=0;
        for (uint32_t p=vl_clip_offsets[i]; p<vl_clip_offsets[i+1]; ++p) {
            int b=fgetc(f); assert(b!=EOF);
            for (int k=0;k<2;++k) {
                int v=vl_decode_sample(&s,(unsigned)(b >> (k*4)) & 15);
                if (abs(v)>peak) peak=abs(v);
                assert(s.index>=0 && s.index<89);
                ++total;
            }
        }
        assert(peak>1000 && peak<32000);
    }
    assert(fgetc(f)==EOF);
    fclose(f);
    vl_lesson_t l={0};
    uint8_t req[VL_REQUEST_SIZE];
    assert(!vl_make_request(req,0,l));
    assert(!vl_make_request(req,VL_MAX_SAMPLES+1,l));
    assert(vl_make_request(req,VL_MAX_SAMPLES,l));
    assert(!memcmp(req,"MBQ1\0\2\xee\0\0\0",VL_REQUEST_SIZE));
    uint8_t response[VL_REPLY_SIZE]={'M','B','R','1',VL_TEACH,22};
    vl_reply_t r;
    assert(!vl_parse_reply(response,5,&r));
    assert(vl_parse_reply(response,6,&r));
    assert(vl_lesson_turn(&l,r).ids[0]==22);
    r.action=VL_ASK; assert(vl_lesson_turn(&l,r).ids[0]==CLIP_QUIZ && l.quiz);
    r.action=VL_AGAIN; assert(vl_lesson_turn(&l,r).ids[0]==CLIP_REPEAT && l.quiz);
    r.action=VL_IDENTIFIED;
    vl_sequence_t a=vl_lesson_turn(&l,r);
    assert(a.count==2 && a.ids[0]==CLIP_PRAISE && a.ids[1]==22 && !l.quiz);
    response[5]=VL_CARD_COUNT-1;assert(vl_parse_reply(response,6,&r));
    response[5]=VL_CARD_COUNT; assert(!vl_parse_reply(response,6,&r));
    response[5]=0;response[4]=VL_ACTIONS; assert(!vl_parse_reply(response,6,&r));
    response[4]=0;response[0]='?'; assert(!vl_parse_reply(response,6,&r));
    printf("OK: %d cards, %d clips, %lu PCM16 samples, packet bounds and quiz turns.\n",VL_CARD_COUNT,VL_CLIP_COUNT,total);
    return 0;
}
