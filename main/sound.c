#include "sound.h"
#include "audio_levels.h"
#include "pcm.h"
#include "voice_learning.h"
#include "bsp/esp-bsp.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define SONG_DIR BSP_SD_MOUNT_POINT "/music"
#define SONG_LIMIT 32
static const char *TAG="moon.sound";
static esp_codec_dev_handle_t speaker,mic;
static SemaphoreHandle_t audio_lock;
static bool opened;
static int16_t out[MB_AUDIO_FRAMES*2],in[MB_AUDIO_FRAMES*2];
static atomic_uint requested_volume;
static unsigned gain=MB_VOLUME_MAX+1,scale=4096;
static portMUX_TYPE playlist_lock=portMUX_INITIALIZER_UNLOCKED;
static struct {
    char paths[SONG_LIMIT][256];
    unsigned total, track, revision;
    bool run,bad,audio_error,active;
} play = {.total=1};

static esp_codec_dev_sample_info_t fmt(void)
{
    return (esp_codec_dev_sample_info_t){.sample_rate=MB_HZ,.channel=2,.bits_per_sample=16};
}
static bool apply_volume(void)
{
    unsigned value=atomic_load(&requested_volume);
    if(value==gain)return true;
    if(esp_codec_dev_set_out_vol(speaker,(int)mb_codec_volume(value))!=ESP_CODEC_DEV_OK ||
       esp_codec_dev_set_out_mute(speaker,!value)!=ESP_CODEC_DEV_OK)return false;
    // The codec wrapper can report success even after a failed I2C write.
    // Check the ES8311 DAC register and mute bits, not its cached UI value.
    int level=0,mute=0;
    if(esp_codec_dev_read_reg(speaker,0x32,&level)==ESP_CODEC_DEV_OK &&
       esp_codec_dev_read_reg(speaker,0x31,&mute)==ESP_CODEC_DEV_OK){
        ESP_LOGI(TAG,"Output %u%% DAC=%d mute=%d",value,level,(mute&0x60)!=0);
        if((value && (mute&0x60)) || (!value && !(mute&0x60)) ||
           (value==100 && level<191))return false;
    }else ESP_LOGW(TAG,"DAC readback unavailable");
    gain=value;
    return true;
}
void mb_volume(unsigned value)
{
    // A busy I2S write must not discard a slider change. The writer applies
    // the latest value under its existing lock before the next block.
    atomic_store(&requested_volume,value>MB_VOLUME_MAX?MB_VOLUME_MAX:value);
    if(!audio_lock || !speaker || xSemaphoreTake(audio_lock,0)!=pdTRUE)return;
    if(!apply_volume())ESP_LOGW(TAG,"Volume update deferred");
    xSemaphoreGive(audio_lock);
}
static int output(const int16_t *mono,size_t count,bool is_music,const atomic_bool *stop,
                  bool (*allow)(void *),void *context,mb_speech_slice_t *slice)
{
    if(!audio_lock || !speaker || !mono || !count) return -1;
    if(count>MB_AUDIO_FRAMES) count=MB_AUDIO_FRAMES;
    if(xSemaphoreTake(audio_lock,pdMS_TO_TICKS(100))!=pdTRUE) return -1;
    if((allow && !allow(context)) || (stop && atomic_load(stop)) ||
       ((is_music || stop) && vl_busy())){xSemaphoreGive(audio_lock);return 0;}
    if(!apply_volume()){xSemaphoreGive(audio_lock);return -1;}
    scale=mb_block_gain(mono,count,gain,scale);
    uint32_t magnitude=0;
    for(size_t i=0;i<count;i++) {
        int sample=mb_output_sample(mono[i],gain,scale);
        out[2*i]=out[2*i+1]=(int16_t)sample;
        if(slice)magnitude+=(uint32_t)(sample<0?-sample:sample);
    }
    int ret=esp_codec_dev_write(speaker,out,(int)count*4);
    if(slice && ret==ESP_CODEC_DEV_OK)
        *slice=(mb_speech_slice_t){.accepted=esp_timer_get_time(),.frames=(uint16_t)count,
                                  .level=(uint8_t)mb_speech_level(magnitude,count)};
    xSemaphoreGive(audio_lock);
    return ret==ESP_CODEC_DEV_OK?(int)count:-1;
}
int mb_say(const int16_t *mono,size_t count)
{
    return output(mono,count,false,NULL,NULL,NULL,NULL);
}
int mb_say_guarded(const int16_t *mono,size_t count,bool (*allow)(void *),void *context,
                   mb_speech_slice_t *slice)
{
    return output(mono,count,false,NULL,allow,context,slice);
}
int mb_tv_write(const int16_t *mono,size_t count,const atomic_bool *stop)
{
    return stop?output(mono,count,false,stop,NULL,NULL,NULL):-1;
}
void mb_tv_audio_fence(void)
{
    if(audio_lock && xSemaphoreTake(audio_lock,pdMS_TO_TICKS(100))==pdTRUE)
        xSemaphoreGive(audio_lock);
}
int mb_listen_guarded(int16_t *mono,size_t count,bool (*allow)(void *),void *context)
{
    if(!audio_lock || !speaker || !mono || !count)return -1;
    if(count>MB_AUDIO_FRAMES) count=MB_AUDIO_FRAMES;
    if(xSemaphoreTake(audio_lock,pdMS_TO_TICKS(120))!=pdTRUE)return -1;
    /* Check again inside the same mutex as close. An abandoned view
       cannot reopen the codec after the UI has closed it. */
    if(allow && !allow(context)){xSemaphoreGive(audio_lock);return -1;}
    int n=-1;
    if(!mic) mic=bsp_audio_codec_microphone_init();
    if(mic && !opened) {
        esp_codec_dev_sample_info_t fs=fmt();
        if(esp_codec_dev_open(mic,&fs)==ESP_CODEC_DEV_OK) {
            opened=true;
            esp_codec_dev_set_in_gain(mic,23.0f);
        } else {
            esp_codec_dev_close(mic);
        }
    }
    if(opened && esp_codec_dev_read(mic,in,(int)count*4)==ESP_CODEC_DEV_OK) {
        for(size_t i=0;i<count;i++) mono[i]=in[i*2];
        n=(int)count;
    }
    memset(in,0,sizeof(in));
    xSemaphoreGive(audio_lock);
    return n;
}
int mb_listen(int16_t *mono,size_t count){return mb_listen_guarded(mono,count,NULL,NULL);}
void mb_mic_close(void)
{
    if(!audio_lock || xSemaphoreTake(audio_lock,portMAX_DELAY)!=pdTRUE)return;
    if(opened) {esp_codec_dev_close(mic);opened=false;}
    xSemaphoreGive(audio_lock);
}
static int namecmp(const void *a,const void *b){return strcasecmp((const char *)a,(const char *)b);}
bool mb_mount(void)
{
    // ESP-IDF board option BSP_SD_FORMAT_ON_MOUNT_FAIL is forbidden here.
#ifdef CONFIG_BSP_SD_FORMAT_ON_MOUNT_FAIL
#error "MoonBud never formats a family's SD card"
#endif
    if(bsp_sdcard_mount()!=ESP_OK) {ESP_LOGW(TAG,"No mounted SD card; using built-in music");return false;}
    DIR *dir=opendir(SONG_DIR);
    if(!dir) return true;
    struct dirent *e;
    unsigned n=0;
    while(n<SONG_LIMIT && (e=readdir(dir))!=NULL){
        const char *name=e->d_name,*ext=strrchr(name,'.');
        if(!ext || name[0]=='.' || strcasecmp(ext,".wav") || e->d_type==DT_DIR ||
           strchr(name,'/') || strchr(name,'\\') || strlen(name)>=sizeof(play.paths[n])) continue;
        memcpy(play.paths[n++],name,strlen(name)+1);
    }
    closedir(dir);
    qsort(play.paths,n,sizeof(play.paths[0]),namecmp);
    taskENTER_CRITICAL(&playlist_lock);
    play.total=n+1;
    taskEXIT_CRITICAL(&playlist_lock);
    return true;
}
void mb_song(int change)
{
    vl_cancel();
    taskENTER_CRITICAL(&playlist_lock);
    play.track=(play.track+play.total+(change<0?-1:1))%play.total;
    play.revision++; play.bad=false; play.run=play.active;
    taskEXIT_CRITICAL(&playlist_lock);
}
void mb_toggle(void)
{
    vl_cancel();
    taskENTER_CRITICAL(&playlist_lock);
    play.run=play.active && !play.run;
    if(play.bad){play.bad=false;play.revision++;}
    taskEXIT_CRITICAL(&playlist_lock);
}
void mb_pause(void)
{
    taskENTER_CRITICAL(&playlist_lock);
    play.run=false;
    taskEXIT_CRITICAL(&playlist_lock);
}
void mb_read_player(mb_view_t *ui)
{
    taskENTER_CRITICAL(&playlist_lock);
    ui->track=play.track;ui->total=play.total;ui->playing=play.run;
    ui->bad_track=play.bad;ui->io_error=play.audio_error;
    taskEXIT_CRITICAL(&playlist_lock);
}
static void done(unsigned rev,bool bad,bool sound_error)
{
    taskENTER_CRITICAL(&playlist_lock);
    if(play.revision==rev) {
        play.run=false;
        play.bad=bad;
        play.audio_error=sound_error;
        play.revision++;
    }
    taskEXIT_CRITICAL(&playlist_lock);
}
static void music_task(void *arg)
{
    (void)arg;
    unsigned last=~0u;
    static mb_pcm_t reader;
    static int16_t mono[MB_AUDIO_FRAMES];
    FILE *fp=NULL; uint32_t cursor=0;
    for(;;){
        taskENTER_CRITICAL(&playlist_lock);
        unsigned rev=play.revision,track=play.track;
        bool run=play.run;
        taskEXIT_CRITICAL(&playlist_lock);
        if(rev!=last && fp){fclose(fp);fp=NULL;}
        if(!run || vl_busy()){vTaskDelay(pdMS_TO_TICKS(25));continue;}
        if(rev!=last) {
            last=rev;
            cursor=0;
            if(track){
                char path[sizeof(SONG_DIR)+258];
                int len=snprintf(path,sizeof(path),SONG_DIR "/%s",play.paths[track-1]);
                if(len<=0 || (size_t)len>=sizeof(path) || !(fp=fopen(path,"rb")) || !mb_pcm_open(&reader,fp)){
                    done(rev,true,false);
                    continue;
                }
            }
        }
        size_t n=track?mb_pcm_pull(&reader,mono,MB_AUDIO_FRAMES):mb_tune_pull(&cursor,mono,MB_AUDIO_FRAMES);
        if(!n){done(rev,track && reader.failed,false);continue;}
        if(output(mono,n,true,NULL,NULL,NULL,NULL)<0) done(rev,false,true);
    }
}
bool mb_sound_start(unsigned volume)
{
    bool ready=false;
    audio_lock=xSemaphoreCreateMutex();
    if(audio_lock && bsp_i2c_init()==ESP_OK){
        speaker=bsp_audio_codec_speaker_init();
        esp_codec_dev_sample_info_t fs=fmt();
        if(speaker && esp_codec_dev_open(speaker,&fs)==ESP_CODEC_DEV_OK) {
            mb_volume(volume);
            ready=xTaskCreate(music_task,"mb_tracks",5120,NULL,4,NULL)==pdPASS;
        }
    }
    taskENTER_CRITICAL(&playlist_lock);
    play.active=ready;play.audio_error=!ready;
    taskEXIT_CRITICAL(&playlist_lock);
    return ready;
}
