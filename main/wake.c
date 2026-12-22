#include "sound.h"
#ifdef MB_COMMUNITY
bool mb_wake_start(void) { return false; }
void mb_wake_stop(void) {}
mb_wake_result_t mb_wake_result(void) { return MB_WAKE_IDLE; }
#else
#include "pcm.h"
#include "esp_wn_models.h"
#include "model_path.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdlib.h>

extern const uint8_t wake_data[] asm("_binary_wake_bin_start");
static TaskHandle_t worker;
static SemaphoreHandle_t stopped;
static atomic_bool requested;
static atomic_int result;
static bool running;  // Only the UI task starts and stops the worker.

// Wake audio is consumed here. Neither the dialogue queue nor the network
// receives samples from this detector.
static mb_wake_result_t detect(const esp_wn_iface_t *net,model_iface_data_t *model)
{
    int samples=net->get_samp_chunksize(model);
    if(samples<=0 || samples>4096 || net->get_samp_rate(model)!=MB_HZ ||
       (net->get_channel_num && net->get_channel_num(model)!=1))return MB_WAKE_FAILED;
    int16_t *frame=calloc(samples,sizeof(*frame));
    if(!frame)return MB_WAKE_FAILED;
    mb_wake_result_t state=MB_WAKE_IDLE;
    int filled=0;
    while(atomic_load(&requested)){
        int count=mb_listen(frame+filled,samples-filled);
        if(count<=0 || count>samples-filled){
            state=MB_WAKE_FAILED;
            break;
        }
        filled+=count;
        if(filled<samples)continue;
        if(net->detect(model,frame)==WAKENET_DETECTED){
            state=MB_WAKE_HIT;
            break;
        }
        filled=0;
    }
    mb_mic_close();
    for(int i=0;i<samples;i++)((volatile int16_t *)frame)[i]=0;
    free(frame);
    return state;
}

static void wake_task(void *unused)
{
    (void)unused;
    srmodel_list_t *models=srmodel_load(wake_data);
    char *name=models?esp_srmodel_filter(models,ESP_WN_PREFIX,"nihaoxiaozhi"):NULL;
    const esp_wn_iface_t *net=name?esp_wn_handle_from_name(name):NULL;
    for(;;){
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        mb_wake_result_t state=MB_WAKE_FAILED;
        model_iface_data_t *model=net?net->create(name,DET_MODE_90):NULL;
        if(model){
            state=detect(net,model);
            net->destroy(model);
        }
        atomic_store(&result,state);
        xSemaphoreGive(stopped);
    }
}

bool mb_wake_start(void)
{
    if(running)return true;
    if(!stopped)stopped=xSemaphoreCreateBinary();
    if(!stopped)return false;
    if(!worker && xTaskCreate(wake_task,"pet_wake",8192,NULL,4,&worker)!=pdPASS)return false;
    running=true;
    atomic_store(&result,MB_WAKE_IDLE);
    atomic_store(&requested,true);
    xTaskNotifyGive(worker);
    return true;
}

void mb_wake_stop(void)
{
    if(!running)return;
    atomic_store(&requested,false);
    // Finish the in-flight codec read and close the mic before handing it to PTT.
    xSemaphoreTake(stopped,portMAX_DELAY);
    running=false;
    atomic_store(&result,MB_WAKE_IDLE);
}

mb_wake_result_t mb_wake_result(void)
{
    return atomic_load(&result);
}

#endif
