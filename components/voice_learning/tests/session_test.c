/* Exercise the same pairing and conversation lifecycle as the ESP task,
 * using synthetic configuration and a transport with controllable failures. */
#include "../xiaozhi.h"
#include "../xz_config_diag.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static xz_device_t dev;
static bool configured=true,live=true;
static unsigned posts,probes,turns,codes;
static int64_t now;
static int post_error;
static unsigned cfg_seen;
static bool malformed,id_failure;
static bool challenge,forever,cancel_probe;
static unsigned activations,discoveries;
static int poll_error;
static unsigned failures;
static void config_trace(xz_config_stage_t stage,int rc,int tls,int flags,int http,int err)
{
    assert(stage>0 && stage<=XZ_CFG_PROBE_RESULT);
    assert(!tls && !flags && !err);
    if(stage==XZ_CFG_PARSE)assert(http==200 && rc>=0);
    cfg_seen|=1u<<stage;
}
static vl_chat_issue_t fault,issue;
typedef struct {size_t n;char data[XZ_MAX_JSON+1];} http_body_t;
int64_t esp_timer_get_time(void){return now;}
static void vTaskDelay(unsigned ms){now+=1000LL*ms;}
static bool identity(void){
    if(id_failure)return false;
    strcpy(dev.address,"fictional");strcpy(dev.client_id,"fixture");
    return true;
}
static bool active(void){return live;}
static void scrub(void *p,size_t n){memset(p,0,n);}
static void problem(vl_chat_issue_t state){issue=state;}
static void code(const char *value){if(*value){assert(!strcmp(value,"123456"));codes++;}}
bool xz_bound(void){return configured && *dev.cfg.url;}
static int post(bool poll,http_body_t *r)
{
    if(challenge && poll){
        activations++;
        if(failures){failures--;return poll_error;}
        return 202;
    }
    assert(!poll);
    if(challenge && (++discoveries==1 || forever)){
        const char *pending="{\"activation\":{\"code\":\"123456\",\"challenge\":\"fixture\"}}";
        strcpy(r->data,pending);r->n=strlen(pending);return 200;
    }
    if(post_error)return post_error;
    const char *json=malformed?"{":posts++?
        "{\"websocket\":{\"url\":\"wss://api.tenclass.net/xiaozhi/v1/\",\"token\":\"fixture\"}}":
        "{\"activation\":{\"code\":\"123456\"}}";
    strcpy(r->data,json);r->n=strlen(json);return 200;
}
bool xz_stream(xz_device_t *d,int16_t *pcm,size_t n,size_t capacity)
{
    assert(d==&dev && xz_bound() && !strcmp(d->cfg.token,"fixture"));
    if(!pcm){assert(!n && !capacity);probes++;if(cancel_probe)live=false;}
    else{assert(n==VL_MIN_SAMPLES && capacity==VL_MAX_SAMPLES);turns++;}
    d->issue=fault;
    return fault==VL_CHAT_OK;
}
#include "../xz_session.inc"

int main(void)
{
    vl_io_t io={.binding_code=code,.issue=problem};
    dev.active=active;dev.io=&io;strcpy(dev.cfg.ota,XZ_DEFAULT_OTA);
    id_failure=true;
    assert(!xz_pair() && issue==VL_CHAT_CONFIG && !probes && !posts);
    assert(cfg_seen==(1u<<XZ_CFG_ENTER | 1u<<XZ_CFG_IDENTITY));
    id_failure=false;
    post_error=-1;cfg_seen=0;
    assert(!xz_pair() && issue==VL_CHAT_CONFIG && !probes && !posts);
    assert(cfg_seen==1u<<XZ_CFG_ENTER);
    post_error=503;cfg_seen=0;
    assert(!xz_pair() && issue==VL_CHAT_CONFIG && !probes && !posts);
    assert(cfg_seen==1u<<XZ_CFG_ENTER);
    post_error=0;malformed=true;cfg_seen=0;
    assert(!xz_pair() && issue==VL_CHAT_CONFIG && !probes && !posts);
    assert(cfg_seen==(1u<<XZ_CFG_ENTER | 1u<<XZ_CFG_PARSE));
    malformed=false;cfg_seen=0;
    fault=VL_CHAT_HELLO;
    assert(!xz_pair() && !xz_bound() && probes==1 && !turns && codes==1);
    assert(issue==VL_CHAT_HELLO && !*dev.cfg.token);
    assert(cfg_seen==(1u<<XZ_CFG_ENTER | 1u<<XZ_CFG_PARSE | 1u<<XZ_CFG_PROBE | 1u<<XZ_CFG_PROBE_RESULT));
    fault=VL_CHAT_OK;
    assert(xz_pair() && xz_bound() && probes==2 && !turns && codes==1);
    static int16_t pcm[VL_MAX_SAMPLES];
    const vl_chat_issue_t transient[]={VL_CHAT_CONNECT,VL_CHAT_HELLO,VL_CHAT_SEND,VL_CHAT_REPLY,VL_CHAT_PLAY,VL_CHAT_MIC};
    for(size_t i=0;i<sizeof transient/sizeof transient[0];i++){
        unsigned previous=turns;
        fault=transient[i];
        assert(!xz_turn(pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES));
        assert(issue==fault && xz_bound() && !strcmp(dev.cfg.token,"fixture") && turns==previous+1);
    }
    fault=VL_CHAT_OK;
    assert(xz_turn(pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && probes==2 && issue==VL_CHAT_OK);
    fault=VL_CHAT_AUTH;
    assert(!xz_turn(pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES));
    assert(!xz_bound() && issue==VL_CHAT_AUTH && !*dev.cfg.token && codes==1);
    assert(!xz_turn(pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES));
    fault=VL_CHAT_OK;
    assert(xz_pair() && xz_bound() && probes==3 && codes==1);
    unsigned old_posts=posts;
    fault=VL_CHAT_HELLO;
    assert(!xz_pair() && xz_bound() && issue==VL_CHAT_HELLO && posts==old_posts);
    cancel_probe=true;
    assert(!xz_pair() && xz_bound() && posts==old_posts && !live);
    cancel_probe=false;live=true;fault=VL_CHAT_OK;
    assert(xz_pair() && xz_bound() && posts==old_posts);
    fault=VL_CHAT_AUTH;
    assert(!xz_pair() && !xz_bound() && !*dev.cfg.token && issue==VL_CHAT_AUTH);
    puts("PASS verified recheck: no rediscovery, cancel and transport error preserve the previous endpoint, rejection clears it");
    challenge=true;fault=VL_CHAT_OK;now=0;
    failures=2;poll_error=503;
    assert(xz_pair() && xz_bound() && discoveries==2 && activations>0 && codes==2);
    assert(now>=30000000 && now<=33000000);
    clear_endpoint();forever=true;now=0;discoveries=activations=0;
    assert(!xz_pair() && !xz_bound() && issue==VL_CHAT_ACTIVATE && codes==3);
    assert(now==120000000 && discoveries==4 && activations>0);
    failures=5;poll_error=-1;now=0;discoveries=activations=0;
    assert(!xz_pair() && !xz_bound() && activations==3 && now==9000000);
    failures=5;poll_error=403;now=0;discoveries=activations=0;
    assert(!xz_pair() && !xz_bound() && activations==1 && now==3000000);
    puts("PASS activation: tolerate two transient errors, stop on third failure or first refusal");
    puts("PASS pending activation: server 202, discovery refresh after 30s, single code and bounded 120s deadline");
    challenge=false;forever=false;posts=0;live=true;fault=VL_CHAT_OK;
    unsigned prior_codes=codes,prior_turns=turns,prior_activations=activations;
    assert(!xz_resume_verified() && issue==VL_CHAT_ACTIVATE && !xz_bound());
    assert(prior_codes==codes && prior_activations==activations);
    assert(xz_resume_verified() && xz_bound() && prior_turns==turns);
    clear_endpoint();cancel_probe=true;
    assert(!xz_resume_verified() && !xz_bound() && !*dev.cfg.token);
    cancel_probe=false;live=true;fault=VL_CHAT_AUTH;
    assert(!xz_resume_verified() && !xz_bound() && issue==VL_CHAT_AUTH);
    assert(codes==prior_codes && turns==prior_turns && prior_activations==activations);
    puts("PASS saved authorization: silent discovery, no activation, cancellation and rejection");
    puts("PASS hosted session: activation, hello-only verification, transient errors retain endpoint, no speech replay, rejected auth and explicit recheck");
}
