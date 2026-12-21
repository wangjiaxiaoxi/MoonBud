#pragma once
#include <stdbool.h>
#include <stdint.h>

// Redacted values only. No microphone data, account fields or network names.
typedef enum {
    VL_STEP_IDLE=0, VL_STEP_CAPTURE=1, VL_STEP_MIC_READ=2, VL_STEP_VAD=3,
    VL_STEP_STREAM=4, VL_STEP_HELLO=5, VL_STEP_ENCODE=6, VL_STEP_SENT=7,
    VL_STEP_DECODE=8, VL_STEP_SPEAKER=9, VL_STEP_FOLLOWUP=10,
    VL_STEP_CLOSE=11, VL_STEP_RESOURCE=12
} vl_voice_step_t;
enum { VL_CODEC_STACK=48*1024, VL_LOCAL_STACK=24*1024, VL_STACK_RESERVE=4096 };
_Static_assert(VL_CODEC_STACK>=40*1024+8192,"codec stack budget");
static inline uint32_t vl_stage_word(vl_voice_step_t step)
{
    return (unsigned)step<=VL_STEP_RESOURCE ? 0x564c2200u | (unsigned)step : 0;
}
static inline unsigned vl_stage_decode(uint32_t tag,uint32_t inverse)
{
    return ((tag^inverse)==UINT32_MAX && (tag&0xffffff00u)==0x564c2200u &&
            (tag&255u)<=VL_STEP_RESOURCE) ? tag&255u : 0u;
}
#if defined(ESP_PLATFORM) || defined(VL_TEST_DIAG)
void vl_voice_boot(void);
void vl_voice_stage(vl_voice_step_t step);
#else
static inline void vl_voice_boot(void){}
static inline void vl_voice_stage(vl_voice_step_t step){(void)step;}
#endif
