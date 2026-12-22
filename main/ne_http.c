#include "ne_http.h"
#include "xm_library.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_rom_md5.h"
#include "mbedtls/aes.h"
#include "mbedtls/platform_util.h"
#include "esp_mp3_dec.h"
#include "esp_audio_simple_dec.h"
#include "impl/esp_m4a_dec.h"
#include "esp_aac_dec.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sound.h"
#include <string.h>
#include <strings.h>
#include <inttypes.h>
#include <time.h>

static void hex(char *out,const uint8_t *in,size_t n,bool upper)
{
    const char *digits=upper?"0123456789ABCDEF":"0123456789abcdef";
    for(size_t i=0;i<n;i++){
        out[2*i]=digits[in[i]>>4];out[2*i+1]=digits[in[i]&15];
    }
    out[n*2]=0;
}

typedef struct {
    char text[4096],tmp[4608],form[9224],cookies[3072];
} request_t;

/* EAPI request format. The wire path uses /eapi/, the signed body /api/.
 * Only validated cookie values and device-generated IDs enter the JSON. */
int64_t ne_request_ms(void)
{
    int64_t now=time(NULL),uptime=esp_timer_get_time()/1000;
    // Before time sync this is a correlation id, never a TLS clock.
    return now>=1700000000LL?now*1000+uptime%1000:1700000000000LL+uptime;
}
static bool pack(request_t *r,ne_session_t *s,const char *path,const char *fields)
{
    if(!*s->device){
        uint8_t random[16];esp_fill_random(random,sizeof random);
        hex(s->device,random,sizeof random,false);
    }
    int n=snprintf(r->cookies,sizeof r->cookies,"os=pc; appver=3.1.17.204416; deviceId=%s%s%s%s%s%s%s",
        s->device,*s->user?"; MUSIC_U=":"",s->user,*s->csrf?"; __csrf=":"",s->csrf,
        *s->visitor?"; NMTID=":"",s->visitor);
    if(n<=0 || n>=(int)sizeof r->cookies)return false;
    int64_t ms=ne_request_ms();
    n=snprintf(r->text,sizeof r->text,
        "{%s,\"header\":{\"os\":\"pc\",\"appver\":\"3.1.17.204416\",\"deviceId\":\"%s\","
        "\"requestId\":\"%" PRId64 "_%04u\",\"__csrf\":\"%s\"%s%s%s},\"e_r\":false}",
        fields,s->device,ms,(unsigned)(esp_random()%10000),s->csrf,
        *s->user?",\"MUSIC_U\":\"":"",s->user,*s->user?"\"":"");
    if(n<=0 || n>=(int)sizeof r->text)return false;
    n=snprintf(r->tmp,sizeof r->tmp,"nobody%suse%smd5forencrypt",path,r->text);
    if(n<=0 || n>=(int)sizeof r->tmp)return false;
    md5_context_t md;uint8_t digest[16];char hash[33];
    esp_rom_md5_init(&md);
    esp_rom_md5_update(&md,(uint8_t *)r->tmp,n);
    esp_rom_md5_final(digest,&md);hex(hash,digest,16,false);
    n=snprintf(r->tmp,sizeof r->tmp,"%s-36cd479b6b5-%s-36cd479b6b5-%s",path,r->text,hash);
    if(n<=0 || n>(int)sizeof r->tmp-16)return false;
    int pad=16-n%16;
    memset(r->tmp+n,pad,pad);n+=pad;
    mbedtls_aes_context aes;mbedtls_aes_init(&aes);
    bool ok=mbedtls_aes_setkey_enc(&aes,(const uint8_t *)"e82ckenh8dichen8",128)==0;
    memcpy(r->form,"params=",7);
    for(int i=0;ok && i<n;i+=16){
        uint8_t block[16];
        ok=mbedtls_aes_crypt_ecb(&aes,MBEDTLS_AES_ENCRYPT,(uint8_t *)r->tmp+i,block)==0;
        if(ok)hex(r->form+7+2*i,block,16,true);
    }
    mbedtls_aes_free(&aes);
    return ok;
}
static esp_err_t headers(esp_http_client_event_t *ev)
{
    if(ev->event_id==HTTP_EVENT_ON_HEADER && ev->header_key && ev->header_value &&
       !strcasecmp(ev->header_key,"Set-Cookie"))ne_cookie(ev->user_data,ev->header_value);
    return ESP_OK;
}

static esp_http_client_handle_t connect_https(const char *url,ne_session_t *auth,request_t *r,bool post,int cap)
{
    esp_http_client_config_t cfg={
        .url=url,.timeout_ms=cap==32768?2000:6500,.crt_bundle_attach=esp_crt_bundle_attach,
        .buffer_size=8192,.buffer_size_tx=4096,.disable_auto_redirect=true,
        .event_handler=auth?headers:NULL,.user_data=auth,.user_agent="MoonBud/0.1.31",
        .method=post?HTTP_METHOD_POST:HTTP_METHOD_GET
    };
    esp_http_client_handle_t h=esp_http_client_init(&cfg);
    if(!h){ESP_LOGW("media","HTTP init failed");return NULL;}
    int len=post?(int)strlen(r->form):0;
    bool ok=esp_http_client_set_header(h,"Accept-Encoding","identity")==ESP_OK;
    if(auth)ok=ok && esp_http_client_set_header(h,"Cookie",r->cookies)==ESP_OK &&
        esp_http_client_set_header(h,"Referer","https://music.163.com/")==ESP_OK;
    if(post)ok=ok && esp_http_client_set_header(h,"Content-Type","application/x-www-form-urlencoded")==ESP_OK;
    esp_err_t result=ok?esp_http_client_open(h,len):ESP_ERR_INVALID_ARG;
    ok=result==ESP_OK;
    if(ok && post)ok=esp_http_client_write(h,r->form,len)==len;
    if(ok){
        int64_t size=esp_http_client_fetch_headers(h);
        int code=esp_http_client_get_status_code(h);
        ok=size>=0 && code==200 && size<=cap;
    }
    if(ok)return h;
    ESP_LOGW("media","request failed err=%d status=%d free=%u largest=%u",(int)result,
        esp_http_client_get_status_code(h),(unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL));
    esp_http_client_cleanup(h);
    return NULL;
}

#include "esp_jpeg_dec.h"
// Four grid thumbnails and one smaller player cover, in PSRAM.
static atomic_flag cover_lock=ATOMIC_FLAG_INIT;
static struct { uint32_t ticket; uint16_t *pixels; } covers[NE_TILES+1];
bool ne_cover_small(uint32_t ticket,uint16_t *pixels,unsigned stride)
{
    if(!ticket || atomic_flag_test_and_set(&cover_lock))return false;
    const uint16_t *src=covers[NE_TILES].pixels;
    bool ok=src && covers[NE_TILES].ticket==ticket;
    if(ok)for(unsigned y=0;y<36;y++)for(unsigned x=0;x<36;x++)
        pixels[y*stride+x]=src[(4*y+2)*NE_EP_ART+4*x+2];
    atomic_flag_clear(&cover_lock);
    return ok;
}
bool ne_cover_draw(uint32_t ticket,unsigned slot,uint16_t *pixels,unsigned stride)
{
    if(slot>NE_TILES || !ticket || atomic_flag_test_and_set(&cover_lock))return false;
    unsigned side=slot==NE_TILES?NE_EP_ART:96;
    bool found=covers[slot].ticket==ticket && covers[slot].pixels;
    if(found)for(unsigned i=0;i<side;i++)memcpy(pixels+i*stride,covers[slot].pixels+i*side,side*2);
    atomic_flag_clear(&cover_lock);
    return found;
}
bool ne_cover_fetch(ne_client_t *c,const char *url,uint32_t ticket,unsigned slot)
{
#ifdef MB_COMMUNITY
    return false; // Never fetch external cover graphics in community firmware.
#endif
    if(slot>NE_TILES || !url)return false;
    int side=slot==NE_TILES?NE_EP_ART:96,bytes=side*side*2;
    const char *host=strstr(url,"://");
    if(!host || (strncmp(url,"https://",8) && strncmp(url,"http://",7)))return false;
    host+=3;
    if(host[0]!='p' || host[1]<'1' || host[1]>'9' || strncmp(host+2,".music.126.net/",15))return false;
    char src[NE_ART+80];
    int len=snprintf(src,sizeof src,"https://%.*s?imageView&enlarge=1&thumbnail=%dy%d&type=jpg&quality=80",
        (int)strcspn(host,"?"),host,side,side);
    if(len<=0 || len>=(int)sizeof src)return false;
    if(!ne_cdn(src) || !ne_active(c))return false;
    esp_http_client_handle_t h=connect_https(src,NULL,NULL,false,32768);
    if(!h)return false;
    uint8_t *buf=heap_caps_malloc(32768,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    int used=0;
    while(buf && ne_active(c) && used<32768 && !esp_http_client_is_complete_data_received(h)){
        int n=esp_http_client_read(h,(char *)buf+used,32768-used);
        if(n<=0)break;
        used+=n;
    }
    bool ok=used>0 && esp_http_client_is_complete_data_received(h) && ne_active(c);
    esp_http_client_cleanup(h);
    jpeg_dec_config_t cfg=DEFAULT_JPEG_DEC_CONFIG();
    cfg.output_type=JPEG_PIXEL_FORMAT_RGB565_LE;
    jpeg_dec_handle_t decoder=NULL;
    jpeg_dec_io_t io={.inbuf=buf,.inbuf_len=used};
    jpeg_dec_header_info_t info={0};
    int size=0;
    uint16_t *tile=heap_caps_aligned_alloc(16,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    io.outbuf=(uint8_t *)tile;
    ok=ok && tile && jpeg_dec_open(&cfg,&decoder)==JPEG_ERR_OK &&
        jpeg_dec_parse_header(decoder,&io,&info)==JPEG_ERR_OK && info.width==side && info.height==side &&
        jpeg_dec_get_outbuf_len(decoder,&size)==JPEG_ERR_OK && size==bytes &&
        jpeg_dec_process(decoder,&io)==JPEG_ERR_OK && ne_active(c);
    if(decoder)jpeg_dec_close(decoder);
    free(buf);
    if(ok && !atomic_flag_test_and_set(&cover_lock)){
        if(!ne_active(c)){atomic_flag_clear(&cover_lock);free(tile);return false;}
        uint16_t *old=covers[slot].pixels;
        covers[slot].pixels=tile;covers[slot].ticket=ticket;
        atomic_flag_clear(&cover_lock);
        free(old);return true;
    }
    free(tile);return false;
}
cJSON *ne_query(ne_client_t *c,const char *path,const char *fields)
{
    if(!ne_active(c) || strncmp(path,"/api/",5))return NULL;
    char url[208];
    bool post=fields!=NULL;
    int n=snprintf(url,sizeof url,post?"https://interfacepc.music.163.com/eapi/%s":"https://music.163.com/api/%s",path+5);
    if(n<=0 || n>=(int)sizeof url)return NULL;
    request_t *r=heap_caps_calloc(1,sizeof(*r),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!r)return NULL;
    esp_http_client_handle_t h=NULL;
    if(!post && (strstr(path,"/api/song/lyric?")==path || strstr(path,"/api/cloudsearch/pc?")==path))
        h=connect_https(url,NULL,NULL,false,384*1024);
    else if(pack(r,&c->auth,path,post?fields:"\"limit\":30"))h=connect_https(url,&c->auth,r,post,384*1024);
    mbedtls_platform_zeroize(r,sizeof(*r));free(r);
    if(!h)return NULL;
    size_t cap=(!post || !strcmp(path,NE_DAILY_PATH))?384*1024:32768,used=0;
    char *buf=heap_caps_malloc(cap+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    int64_t deadline=esp_timer_get_time()+14000000;
    while(buf && ne_active(c) && used<cap && esp_timer_get_time()<deadline){
        int got=esp_http_client_read(h,buf+used,cap-used>4096?4096:(int)(cap-used));
        if(got<=0)break;
        used+=(size_t)got;
        if(esp_http_client_is_complete_data_received(h))break;
    }
    bool ok=used && ne_active(c) && esp_http_client_is_complete_data_received(h);
    esp_http_client_cleanup(h);
    cJSON *doc=NULL;
    if(ok){buf[used]=0;doc=cJSON_ParseWithLengthOpts(buf,used+1,NULL,true);}
    if(buf){mbedtls_platform_zeroize(buf,used);free(buf);}
    return doc;
}

typedef struct { char next[MEDIA_URL]; } media_redirect_t;
static esp_err_t media_header(esp_http_client_event_t *ev)
{
    if(ev->event_id==HTTP_EVENT_ON_HEADER && ev->header_key && ev->header_value &&
       !strcasecmp(ev->header_key,"Location") && podcast_url(ev->header_value))
        strcpy(((media_redirect_t *)ev->user_data)->next,ev->header_value);
    return ESP_OK;
}
/* No account callbacks, cookies, or generic redirects on public audio. */
static esp_http_client_handle_t public_stream(ne_client_t *c,const char *url,media_redirect_t *redirect)
{
    bool allowed=c->podcast && podcast_url(url);
    if(c->radio)for(unsigned i=0;i<MEDIA_CHANNELS;i++)if(!strcmp(url,radio_url(i)))allowed=true;
    if(!allowed)return NULL;
    /* Each radio attempt uses exactly one allowlisted station. */
    char backup[128];
    if(c->radio && c->radio_tls){
        if(strncmp(url,"http://",7) || strlen(url)+2>sizeof backup)return NULL;
        snprintf(backup,sizeof backup,"https://%s",url+7);
        url=backup;
    }
    for(int i=0;i<2 && ne_active(c);){
        esp_http_client_config_t cfg={
            .url=url,.timeout_ms=c->radio && !c->radio_tls?5500:10000,.crt_bundle_attach=esp_crt_bundle_attach,
            .buffer_size=8192,.disable_auto_redirect=true,.user_agent="MoonBud/0.1.31",
            .event_handler=media_header,.user_data=redirect
        };
        esp_http_client_handle_t h=esp_http_client_init(&cfg);
        if(!h)return NULL;
        redirect->next[0]=0;
        bool ok=esp_http_client_set_header(h,"Accept-Encoding","identity")==ESP_OK &&
            esp_http_client_open(h,0)==ESP_OK && esp_http_client_fetch_headers(h)>=0;
        int status=esp_http_client_get_status_code(h);
        if(ok && status==200)return h;
        esp_http_client_cleanup(h);
        if(c->radio){ESP_LOGW("radio","open failed status=%d",status);break;}
        if(!ok || !c->podcast || status<300 || status>=400 || !redirect->next[0])break;
        url=redirect->next;
        i++;
    }
    return NULL;
}
unsigned media_feed(ne_client_t *c,unsigned channel,mb_episode_t *out)
{
    if(channel>=XM_TOTAL || !ne_active(c) || !out)return 0;
    xm_album_t saved;
    const char *id=pod_feed(channel);
    if(!id){
        if(!xm_read(channel-POD_ALBUMS,&saved))return 0;
        id=saved.id;
    }
    char url[96];
    snprintf(url,sizeof url,"https://www.ximalaya.com/album/%s.xml",id);
    esp_http_client_handle_t h=connect_https(url,NULL,NULL,false,24*1024*1024);
    if(!h)return 0;
    const size_t cap=256*1024;
    char *buf=heap_caps_malloc(cap+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    unsigned n=0;
    size_t used=0,scan=0,items=0;
    int64_t until=esp_timer_get_time()+16000000LL;
    while(buf && ne_active(c) && used<cap && items<NE_ROWS && esp_timer_get_time()<until){
        int got=esp_http_client_read(h,buf+used,cap-used<4096?(int)(cap-used):4096);
        if(got<=0)break;
        used+=got;buf[used]=0;
        char *end;
        while((end=strstr(buf+scan,"</item>"))){items++;scan=(size_t)(end-buf)+7;}
        if(esp_http_client_is_complete_data_received(h))break;
    }
    if(buf && used && ne_active(c))n=rss_items(buf,out);
    for(unsigned i=0;i<n;i++)out[i].album=strtoull(id,NULL,10);
    free(buf);esp_http_client_cleanup(h);
    return n;
}
typedef struct {
    uint8_t bytes[16384];
    int16_t decoded[4096],mono[2048];
    ne_resample_t filter;
} audio_t;

static bool playable(ne_client_t *c,const atomic_bool *paused)
{
    while(ne_active(c) && atomic_load(paused))vTaskDelay(pdMS_TO_TICKS(35));
    return ne_active(c);
}

#include "podcast_output.inc"

/* Children's feeds mix MP3 and fast-start M4A. Select by container bytes,
 * never by the URL suffix. Registration happens only on this worker. */
static bool play_m4a(ne_client_t *c,esp_http_client_handle_t h,audio_t *a,size_t used,
                     const atomic_bool *paused,const atomic_bool *stop,
                     void (*progress)(ne_client_t *,uint32_t))
{
    static bool aac,m4a;
    if(!aac)aac=esp_aac_dec_register()==ESP_AUDIO_ERR_OK;
    if(!m4a)m4a=esp_m4a_dec_register()==ESP_AUDIO_ERR_OK;
    if(!aac || !m4a)return false;
    esp_m4a_dec_cfg_t opts={.aac_plus_enable=true};
    esp_audio_simple_dec_cfg_t cfg={.dec_type=ESP_AUDIO_SIMPLE_DEC_TYPE_M4A,.dec_cfg=&opts,.cfg_size=sizeof opts};
    esp_audio_simple_dec_handle_t dec=NULL;
    if(esp_audio_simple_dec_open(&cfg,&dec)!=ESP_AUDIO_ERR_OK || !dec)return false;
    esp_audio_simple_dec_info_t info={0};
    uint32_t played=0,next=0;
    size_t received=used;
    bool ok=true,eof=false;
    unsigned stalled=0;
    while(ok && playable(c,paused)){
        eof=esp_http_client_is_complete_data_received(h);
        esp_audio_simple_dec_raw_t raw={.buffer=a->bytes,.len=used,.eos=eof};
        while(raw.len && ok && playable(c,paused)){
            raw.consumed=0;
            esp_audio_simple_dec_out_t out={.buffer=(uint8_t *)a->decoded,.len=sizeof a->decoded};
            if(esp_audio_simple_dec_process(dec,&raw,&out)!=ESP_AUDIO_ERR_OK ||
               raw.consumed>raw.len || out.decoded_size>sizeof a->decoded){ok=false;break;}
            if(!raw.consumed){
                if(!out.decoded_size || ++stalled>32){ok=false;break;}
            }else stalled=0;
            raw.buffer+=raw.consumed;raw.len-=raw.consumed;
            if(!out.decoded_size)continue;
            if(!info.sample_rate && esp_audio_simple_dec_get_info(dec,&info)!=ESP_AUDIO_ERR_OK){ok=false;break;}
            if(info.bits_per_sample!=16 || (info.channel!=1 && info.channel!=2) ||
               info.sample_rate<16000 || info.sample_rate>48000 || out.decoded_size%(2*info.channel)){
                ok=false;break;
            }
            size_t frames=out.decoded_size/(2*info.channel);
            if(frames>2048){ok=false;break;}
            size_t count=ne_mono(&a->filter,a->decoded,frames,info.channel,info.sample_rate,a->mono);
            ok=pod_output(c,a->mono,count,paused,stop,&next,progress);
            played=c->cursor.decoded;
        }
        if(eof || !ok || !ne_active(c))break;
        int got=esp_http_client_read(h,(char *)a->bytes,8192);
        if(got<=0 || (received+=(size_t)got)>128*1024*1024){ok=false;break;}
        used=(size_t)got;
    }
    esp_audio_simple_dec_close(dec);
    return ok && played && eof && ne_active(c);
}
bool ne_audio(ne_client_t *c,const char *url,const atomic_bool *paused,const atomic_bool *stop,
              void (*progress)(ne_client_t *,uint32_t))
{
    bool broadcast=c->radio || c->podcast;
    if(!ne_active(c) || (!broadcast && !ne_cdn(url)))return false;
    media_redirect_t redirect={0};
    esp_http_client_handle_t h=broadcast?public_stream(c,url,&redirect):connect_https(url,NULL,NULL,false,(c->seek?512:24)*1024*1024);
    if(!h)return false;
    audio_t *a=heap_caps_calloc(1,sizeof(*a),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    void *decoder=NULL;
    bool ok=a && esp_mp3_dec_open(NULL,0,&decoder)==ESP_AUDIO_ERR_OK;
    size_t used=0,offset=0,skip=0,received=0,discarded=0;
    unsigned bad=0,stalls=0;
    bool eof=false,first=true,heard=false;
    uint32_t played=0,next=0;
    unsigned hz=0;
    while(ok && playable(c,paused)){
        if(!eof && used<4096){
            if(used && offset)memmove(a->bytes,a->bytes+offset,used);
            offset=0;
            int got=esp_http_client_read(h,(char *)a->bytes+used,c->radio?1024:8192);
            if(got<0){ok=false;break;}
            received+=(size_t)got;
            if(!c->radio && received>(c->seek?512:24)*1024*1024){ok=false;break;}
            used+=(size_t)got;
            eof=!c->radio && esp_http_client_is_complete_data_received(h);
            if(!got && !eof){ok=false;break;}
            if(first && used>=10){
                first=false;
                if(c->podcast && !memcmp(a->bytes+4,"ftyp",4)){
                    esp_mp3_dec_close(decoder);decoder=NULL;
                    ok=play_m4a(c,h,a,used,paused,stop,progress);
                    heard=eof=ok;
                    break;
                }
                if(!memcmp(a->bytes,"ID3",3)){
                    for(int i=6;i<10;i++)skip=skip*128+(a->bytes[i]&127);
                    skip+=10;
                    if(skip>2*1024*1024){ok=false;break;}
                }
            }
            if(skip){
                size_t take=skip<used?skip:used;
                offset+=take;used-=take;skip-=take;
                continue;
            }
        }
        if(!used)break;
        if(!eof && used<2048)continue;
        if(eof && heard && used==128 && !memcmp(a->bytes+offset,"TAG",3))break;
        size_t frame=ne_mp3_frame(a->bytes+offset,used);
        if(c->radio && (!frame || frame>used || (!heard && !ne_mp3_frame(a->bytes+offset+frame,used-frame)))){
            if(++discarded>32768){ok=false;break;}
            offset++;used--;continue;
        }
        if(!frame || frame>used){ok=false;break;}
        esp_audio_dec_in_raw_t in={.buffer=a->bytes+offset,.len=frame};
        esp_audio_dec_out_frame_t out={.buffer=(uint8_t *)a->decoded,.len=sizeof a->decoded};
        esp_audio_dec_info_t info={0};
        esp_audio_err_t rc=esp_mp3_dec_decode(decoder,&in,&out,&info);
        /* Live joins can lack the bit reservoir referenced by the first
         * frames. Keep the decoder warm and skip only a bounded run. */
        if(c->radio && (rc==ESP_AUDIO_ERR_FAIL || rc==ESP_AUDIO_ERR_HEADER_PARSE ||
            ((rc==ESP_AUDIO_ERR_DATA_LACK || rc==ESP_AUDIO_ERR_CONTINUE) && !in.consumed))){
            if(++bad>16){ok=false;break;}
            offset+=frame;used-=frame;continue;
        }
        if(in.consumed!=frame){ok=false;break;}
        offset+=in.consumed;used-=in.consumed;
        if(rc!=ESP_AUDIO_ERR_OK && rc!=ESP_AUDIO_ERR_CONTINUE && rc!=ESP_AUDIO_ERR_DATA_LACK){
            ok=false;break;
        }
        if(c->radio && !out.decoded_size && ++bad>16){ok=false;break;}
        if(!out.decoded_size)continue;
        bad=0;discarded=0;
        if(info.bits_per_sample!=16 || (info.channel!=1 && info.channel!=2) ||
           info.sample_rate<16000 || info.sample_rate>48000 || (hz && hz!=info.sample_rate) ||
           out.decoded_size>sizeof a->decoded || out.decoded_size%(2*info.channel)){
            ok=false;break;
        }
        hz=info.sample_rate;
        size_t frames=out.decoded_size/(2*info.channel);
        if(frames>1152){ok=false;break;}
        size_t count=ne_mono(&a->filter,a->decoded,frames,info.channel,hz,a->mono);
        if(c->seek){
            ok=pod_output(c,a->mono,count,paused,stop,&next,progress);
            heard=c->cursor.decoded!=0;
            continue;
        }
        for(size_t i=0;i<count && playable(c,paused);){
            int wrote=mb_tv_write(a->mono+i,count-i,stop);
            if(wrote<0){ok=false;break;}
            if(!wrote){
                if(c->radio && ++stalls>100){ok=false;break;}
                vTaskDelay(pdMS_TO_TICKS(15));
            }else stalls=0;
            i+=(size_t)wrote;
            played+=(uint32_t)wrote;
            if(wrote && played>=next && ne_active(c)){
                progress(c,played/16); /* 16 kHz mono, only accepted PCM */
                heard=true;next=played+(broadcast?4000:960);
            }
        }
    }
    if(c->radio && ne_active(c))ESP_LOGW("radio","stream ended rx=%u pcm=%u rate=%u skipped=%u errors=%u",
        (unsigned)received,(unsigned)played,hz,(unsigned)discarded,bad);
    if(decoder)esp_mp3_dec_close(decoder);
    if(a){mbedtls_platform_zeroize(a,sizeof(*a));free(a);}
    esp_http_client_cleanup(h);
    return ok && heard && eof && ne_active(c);
}
