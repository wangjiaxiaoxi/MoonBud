#include "vl_codec_lane.h"
#include "vl_voice_diag.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#if !CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM || !CONFIG_SPIRAM_USE_MALLOC
#error "The supervised Opus lane requires an ESP-IDF PSRAM-capable task stack"
#endif
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#else
#include "codec_lane_host.h"  /* a synchronous scheduler only in the host fixture */
#endif

typedef enum { E_OPEN,E_SIZES,E_PROCESS,E_CLOSE,D_OPEN,D_PROCESS,D_CLOSE } kind_t;
typedef struct {
    kind_t kind;
    void *a,*b,*c,*d;
    esp_audio_err_t result;
} job_t;

static struct {
    TaskHandle_t owner,task;
    QueueHandle_t jobs;
    SemaphoreHandle_t finished;
} lane;

/* This PSRAM execution lane accepts a closed set of codec operations,
 * never arbitrary function pointers. All networking, logging, configuration,
 * flash/NVS and board callbacks remain in the internal-stack owner. A host
 * build check also audits the compiled lane's symbol dependencies. */
static void dispatch(job_t *j)
{
    switch(j->kind){
    case E_OPEN:j->result=esp_opus_enc_open(j->a,sizeof(esp_opus_enc_config_t),j->b);break;
    case E_SIZES:j->result=esp_opus_enc_get_frame_size(j->a,j->b,j->c);break;
    case E_PROCESS:j->result=esp_opus_enc_process(j->a,j->b,j->c);break;
    case E_CLOSE:esp_opus_enc_close(j->a);j->result=ESP_AUDIO_ERR_OK;break;
    case D_OPEN:j->result=esp_opus_dec_open(j->a,sizeof(esp_opus_dec_cfg_t),j->b);break;
    case D_PROCESS:j->result=esp_opus_dec_decode(j->a,j->b,j->c,j->d);break;
    case D_CLOSE:j->result=esp_opus_dec_close(j->a);break;
    }
}

static void codec_task(void *unused)
{
    (void)unused;
    for(;;){
        job_t *j=NULL;
        if(xQueueReceive(lane.jobs,&j,portMAX_DELAY)==pdTRUE){
            if(!j){
                /* The owner sends this stop token only after joining the
                 * preceding job. Suspend before deletion, including on SMP. */
                vTaskSuspend(NULL);
                continue;
            }
            dispatch(j);
            /* The owner may release j once the semaphore is given. */
            j=NULL;
            xSemaphoreGive(lane.finished);
        }
    }
}

bool vl_codec_begin(void)
{
    if(lane.owner)return false;
    lane.owner=xTaskGetCurrentTaskHandle();
    lane.jobs=xQueueCreate(1,sizeof(job_t *));
    if(lane.jobs)lane.finished=xSemaphoreCreateBinary();
    if(!lane.jobs || !lane.finished ||
       xTaskCreateWithCaps(codec_task,"vl_opus",VL_CODEC_STACK,NULL,5,&lane.task,
                           MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS){
        vl_codec_end();
        return false;
    }
    if(!esp_ptr_external_ram(pxTaskGetStackStart(lane.task))){
        vl_codec_end();
        return false;
    }
    return true;
}

bool vl_codec_margin(void)
{
    return lane.task && lane.owner==xTaskGetCurrentTaskHandle() &&
           uxTaskGetStackHighWaterMark(lane.task)>=VL_STACK_RESERVE;
}

void vl_codec_end(void)
{
    if(!lane.owner || lane.owner!=xTaskGetCurrentTaskHandle())return;
    /* The only producer always joins jobs synchronously; it cannot delete
     * a running codec call or leave buffers referenced by a new session. */
    if(lane.task){
        job_t *stop=NULL;
        /* A freshly created worker may not even have started yet.
         * The queue is private, length one, with no outstanding call. */
        if(xQueueSend(lane.jobs,&stop,portMAX_DELAY)==pdTRUE){
            while(eTaskGetState(lane.task)!=eSuspended)vTaskDelay(1);
        }
        ESP_LOGI("vl.trace","Codec space=%u",(unsigned)uxTaskGetStackHighWaterMark(lane.task));
        vTaskDeleteWithCaps(lane.task);
    }
    if(lane.finished)vSemaphoreDelete(lane.finished);
    if(lane.jobs)vQueueDelete(lane.jobs);
    lane.task=NULL;lane.owner=NULL;lane.jobs=NULL;lane.finished=NULL;
}

static esp_audio_err_t call(kind_t kind,void *a,void *b,void *c,void *d)
{
    if(!lane.task || lane.owner!=xTaskGetCurrentTaskHandle())return ESP_AUDIO_ERR_FAIL;
    /* Close cannot allocate codec work and must run even when a frame used
     * up the safe minimum; the owner will then release the entire lane. */
    if(kind!=E_CLOSE && kind!=D_CLOSE && !vl_codec_margin())return ESP_AUDIO_ERR_FAIL;
    job_t job={kind,a,b,c,d,ESP_AUDIO_ERR_FAIL};
    job_t *p=&job;
    if(xQueueSend(lane.jobs,&p,portMAX_DELAY)!=pdTRUE)return ESP_AUDIO_ERR_FAIL;
    if(xSemaphoreTake(lane.finished,portMAX_DELAY)!=pdTRUE)return ESP_AUDIO_ERR_FAIL;
    return job.result;
}

esp_audio_err_t vl_enc_open(esp_opus_enc_config_t *cfg,void **h){return call(E_OPEN,cfg,h,NULL,NULL);}
esp_audio_err_t vl_enc_sizes(void *h,int *in,int *out){return call(E_SIZES,h,in,out,NULL);}
esp_audio_err_t vl_encode(void *h,esp_audio_enc_in_frame_t *i,esp_audio_enc_out_frame_t *o){return call(E_PROCESS,h,i,o,NULL);}
void vl_enc_close(void *h){(void)call(E_CLOSE,h,NULL,NULL,NULL);}
esp_audio_err_t vl_dec_open(esp_opus_dec_cfg_t *cfg,void **h){return call(D_OPEN,cfg,h,NULL,NULL);}
esp_audio_err_t vl_decode(void *h,esp_audio_dec_in_raw_t *i,esp_audio_dec_out_frame_t *o,esp_audio_dec_info_t *info){return call(D_PROCESS,h,i,o,info);}
void vl_dec_close(void *h){(void)call(D_CLOSE,h,NULL,NULL,NULL);}
