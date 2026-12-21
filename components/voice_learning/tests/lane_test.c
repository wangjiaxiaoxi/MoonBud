/* Deterministic scheduler fixture exercises the actual control and task
 * bodies, without an ESP device, real codec, audio or credentials. */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "../vl_codec_lane.c"

static int owner,other,worker,sem,enc,dec;
static uint8_t stack_base;
static TaskHandle_t active=&owner;
static bool q_live,sem_live,task_live,stopped,signalled;
static __typeof__(*lane.jobs) q;
static void (*entrypoint)(void *);
static unsigned margin=VL_CODEC_STACK,invocations;
static int fault;
static jmp_buf resume;
enum { QUEUE_FAIL=1, SEM_FAIL, STACK_FAIL, WRONG_CAP, PROCESS_FAIL };

TaskHandle_t xTaskGetCurrentTaskHandle(void){return active;}
int xTaskCreateWithCaps(void (*entry)(void*),const char *name,size_t size,
                       void *arg,int priority,TaskHandle_t *handle,unsigned caps){
    assert(!task_live&&q_live&&sem_live&&entry&&!arg&&priority>0);
    assert(size==48*1024&&caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    assert(!strcmp(name,"vl_opus"));
    if(fault==STACK_FAIL)return 0;
    entrypoint=entry;*handle=&worker;task_live=true;stopped=false;return pdPASS;
}
uint8_t *pxTaskGetStackStart(TaskHandle_t task){
    assert(task_live&&task==&worker);return &stack_base;
}
bool esp_ptr_external_ram(void *address){
    assert(address==&stack_base);return fault!=WRONG_CAP;
}
void vTaskSuspend(TaskHandle_t task){
    assert(!task&&active==&worker&&q.count==0&&!signalled);
    stopped=true;longjmp(resume,1);
}
int eTaskGetState(TaskHandle_t task){
    assert(task_live&&task==&worker);return stopped?eSuspended:eRunning;
}
void vTaskDelay(int ms){(void)ms;assert(0);}
void vTaskDeleteWithCaps(TaskHandle_t task){
    assert(active==&owner&&task==&worker&&task_live&&stopped);
    task_live=false;entrypoint=NULL;
}
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t task){
    assert(active==&owner&&task_live&&task==&worker);return margin;
}
QueueHandle_t xQueueCreate(size_t count,size_t size){
    assert(!q_live&&count==1&&size==sizeof(job_t*));
    if(fault==QUEUE_FAIL)return NULL;
    q_live=true;return &q;
}
void vQueueDelete(QueueHandle_t handle){
    assert(q_live&&handle==&q&&!q.count&&!task_live);q_live=false;
}
int xQueueSend(QueueHandle_t handle,void *p,int timeout){
    assert(q_live&&handle==&q&&!q.count&&active==&owner&&timeout==portMAX_DELAY);
    assert(!signalled&&task_live&&entrypoint&&!stopped);
    memcpy(&q.slots[0],p,sizeof(void*));q.count=1;
    active=&worker;
    if(setjmp(resume)==0)entrypoint(NULL);
    active=&owner;return pdTRUE;
}
int xQueueReceive(QueueHandle_t handle,void *p,int timeout){
    assert(q_live&&handle==&q&&q.count==1&&active==&worker&&timeout==portMAX_DELAY);
    memcpy(p,&q.slots[0],sizeof(void*));q.slots[0]=NULL;q.count=0;return pdTRUE;
}
SemaphoreHandle_t xSemaphoreCreateBinary(void){
    assert(q_live&&!sem_live);if(fault==SEM_FAIL)return NULL;
    sem_live=true;return &sem;
}
int xSemaphoreGive(SemaphoreHandle_t s){
    assert(sem_live&&s==&sem&&active==&worker&&!signalled);
    signalled=true;longjmp(resume,1);
}
int xSemaphoreTake(SemaphoreHandle_t s,int timeout){
    assert(sem_live&&s==&sem&&active==&owner&&signalled&&timeout==portMAX_DELAY);
    signalled=false;return pdTRUE;
}
void vSemaphoreDelete(SemaphoreHandle_t s){
    assert(sem_live&&s==&sem&&!task_live&&!signalled);sem_live=false;
}
#define CODEC_OP() do { assert(active==&worker&&task_live);invocations++; } while(0)
esp_audio_err_t esp_opus_enc_open(void *cfg,uint32_t size,void **out){
    CODEC_OP();assert(cfg&&size==sizeof(esp_opus_enc_config_t));*out=&enc;return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t esp_opus_enc_get_frame_size(void *h,int *in,int *out){
    CODEC_OP();assert(h==&enc);*in=1920;*out=500;return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t esp_opus_enc_process(void *h,esp_audio_enc_in_frame_t *in,esp_audio_enc_out_frame_t *out){
    CODEC_OP();assert(h==&enc&&in&&out);
    return fault==PROCESS_FAIL?ESP_AUDIO_ERR_FAIL:ESP_AUDIO_ERR_OK;
}
void esp_opus_enc_close(void *h){CODEC_OP();assert(h==&enc);}
esp_audio_err_t esp_opus_dec_open(void *cfg,uint32_t size,void **out){
    CODEC_OP();assert(cfg&&size==sizeof(esp_opus_dec_cfg_t));*out=&dec;return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t esp_opus_dec_decode(void *h,esp_audio_dec_in_raw_t *i,esp_audio_dec_out_frame_t *o,esp_audio_dec_info_t *info){
    CODEC_OP();assert(h==&dec&&i&&o&&info);return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t esp_opus_dec_close(void *h){CODEC_OP();assert(h==&dec);return ESP_AUDIO_ERR_OK;}
static void clean(void){
    assert(!lane.owner&&!lane.task&&!lane.jobs&&!lane.finished);
    assert(!q_live&&!sem_live&&!task_live&&!signalled&&!vl_codec_margin());
}
int main(void){
    clean();
    for(fault=QUEUE_FAIL;fault<=WRONG_CAP;fault++){
        assert(!vl_codec_begin());clean();
    }
    fault=0;
    for(int t=0;t<16;t++){
        margin=VL_CODEC_STACK;invocations=0;
        assert(vl_codec_begin()&&vl_codec_margin()&&!vl_codec_begin());
        esp_opus_enc_config_t c={0};esp_opus_dec_cfg_t d={0};
        esp_audio_enc_in_frame_t ei={0};esp_audio_enc_out_frame_t eo={0};
        esp_audio_dec_in_raw_t di={0};esp_audio_dec_out_frame_t dout={0};esp_audio_dec_info_t info={0};
        void *e=NULL,*de=NULL;int a=0,b=0;
        active=&other;vl_codec_end();
        assert(!vl_codec_margin()&&vl_enc_open(&c,&e)==ESP_AUDIO_ERR_FAIL&&!invocations);
        active=&owner;
        assert(vl_enc_open(&c,&e)==ESP_AUDIO_ERR_OK&&e==&enc);
        assert(vl_enc_sizes(e,&a,&b)==ESP_AUDIO_ERR_OK&&a==1920&&b==500);
        assert(vl_encode(e,&ei,&eo)==ESP_AUDIO_ERR_OK);
        fault=PROCESS_FAIL;assert(vl_encode(e,&ei,&eo)==ESP_AUDIO_ERR_FAIL);fault=0;
        vl_enc_close(e);
        assert(vl_dec_open(&d,&de)==ESP_AUDIO_ERR_OK&&de==&dec);
        margin=VL_STACK_RESERVE;assert(vl_decode(de,&di,&dout,&info)==ESP_AUDIO_ERR_OK);
        margin--;assert(!vl_codec_margin()&&vl_decode(de,&di,&dout,&info)==ESP_AUDIO_ERR_FAIL);
        vl_dec_close(de);
        assert(invocations==8);vl_codec_end();vl_codec_end();clean();
    }
    puts("PASS Opus-only PSRAM lane: 4 allocation/placement failures, owner checks, 16 turn lifetimes, margin and teardown");
}
