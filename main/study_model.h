#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { MB_STUDY_TOTAL=1000, MB_STUDY_RICH=120, MB_STUDY_DAILY=120,
       MB_STUDY_BANDS=10, MB_STUDY_PAGE=20, MB_STUDY_EPOCH=1 };
typedef struct {
    uint16_t card, saved;          /* immutable 0-based catalog IDs; never text */
    uint8_t band, grid;
    bool hint, enabled, has_saved, dirty, failed;
} mb_study_t;

static inline unsigned mb_study_band_start(unsigned b)
{
    return b<2?b*MB_STUDY_RICH:
           b<MB_STUDY_BANDS?MB_STUDY_RICH+MB_STUDY_DAILY+100*(b-2):MB_STUDY_TOTAL;
}
static inline unsigned mb_study_pages(unsigned b)
{
    if(b>=MB_STUDY_BANDS)return 0;
    return (mb_study_band_start(b+1)-mb_study_band_start(b)+MB_STUDY_PAGE-1)/MB_STUDY_PAGE;
}
static inline unsigned mb_study_slot(unsigned b,unsigned p,unsigned i)
{
    if(p>=mb_study_pages(b) || i>=MB_STUDY_PAGE)return MB_STUDY_TOTAL;
    unsigned id=mb_study_band_start(b)+p*MB_STUDY_PAGE+i;
    return id<mb_study_band_start(b+1)?id:MB_STUDY_TOTAL;
}
static inline unsigned mb_study_band_for(unsigned id)
{
    return id<MB_STUDY_RICH?0:id<MB_STUDY_RICH+MB_STUDY_DAILY?1:2+(id-240)/100;
}
