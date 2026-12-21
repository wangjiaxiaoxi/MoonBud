static void report_issue(vl_chat_issue_t issue)
{
    if(dev.io && dev.io->issue && dev.active && dev.active())dev.io->issue(issue);
}
static void clear_endpoint(void)
{
    scrub(dev.cfg.token,sizeof dev.cfg.token);
    scrub(dev.cfg.url,sizeof dev.cfg.url);
}

/* A recheck is a silent hello on the same verified endpoint. A transient
 * failure must not silently force a second parent activation. */
static bool verify_endpoint(bool recheck)
{
    report_issue(VL_CHAT_CONNECT);
    config_trace(XZ_CFG_PROBE,0,0,0,0,0);
    dev.issue=VL_CHAT_CONNECT;
    bool ok=dev.active() && xz_stream(&dev,NULL,0,0) && dev.active();
    config_trace(XZ_CFG_PROBE_RESULT,(int)dev.issue,0,0,0,0);
    if(!ok && (!recheck || dev.issue==VL_CHAT_AUTH))clear_endpoint();
    report_issue(dev.issue);
    return ok;
}

// One discovery and one silent hello. No activation polling, pairing code,
// microphone, or replay of a previous turn on the automatic path.
bool xz_resume_verified(void)
{
    if(!configured || !dev.active || !dev.active() || !dev.cfg.ota[0])return false;
    if(xz_bound())return true;
    report_issue(VL_CHAT_CONFIG);
    if((!dev.address[0] || !dev.client_id[0]) && !identity())return false;
    if(!dev.active())return false;
    http_body_t *response=malloc(sizeof *response);
    if(!response)return false;
    char code[XZ_MAX_BINDING+1]={0};
    bool poll=false;
    int status=post(false,response);
    xz_step_t step=XZ_INVALID;
    if(dev.active() && status==200)
        step=xz_ota(&dev.cfg,response->data,response->n,code,&poll);
    scrub(code,sizeof code);
    scrub(response,sizeof *response);
    free(response);
    if(!dev.active() || step!=XZ_BOUND){
        clear_endpoint();
        if(step==XZ_PENDING)report_issue(VL_CHAT_ACTIVATE);
        else if(status==401 || status==403)report_issue(VL_CHAT_AUTH);
        return false;
    }
    return verify_endpoint(false);
}

/* Explicit Bind action only. Firmware URLs are never read or applied. */
bool xz_pair(void)
{
    if (!configured || !dev.active || !dev.active() || !dev.cfg.ota[0]) return false;
    if(xz_bound())return verify_endpoint(true);
    clear_endpoint();
    report_issue(VL_CHAT_CONFIG);
    config_trace(XZ_CFG_ENTER,0,0,0,0,0);
    if ((!dev.address[0] || !dev.client_id[0]) && !identity()){
        config_trace(XZ_CFG_IDENTITY,-1,0,0,0,0);return false;
    }
    if(!dev.active())return false;
    http_body_t *response=malloc(sizeof(*response));
    if (!response){config_trace(XZ_CFG_RESPONSE_MEM,-1,0,0,0,0);return false;}
    int64_t deadline=esp_timer_get_time()+20000000LL;
    bool poll=false;
    bool waiting=false;
    int64_t rediscover=0;
    unsigned errors=0;
    char code[XZ_MAX_BINDING+1]={0}, previous[XZ_MAX_BINDING+1]={0};
    while (dev.active() && esp_timer_get_time()<deadline) {
        // A challenge may keep returning 202 even after phone activation.
        // Re-read discovery periodically without extending the code lifetime.
        if(poll && esp_timer_get_time()>=rediscover)poll=false;
        int status=post(poll,response);
        if (!dev.active() || esp_timer_get_time()>=deadline) break;
        // Keep a visible code during a short outage. Never retry a denial
        // or extend the original 120-second window.
        if(waiting && (status<0 || (status>=500 && status<=599))){
            if(++errors>=3)break;
        }else if(poll){
            if(status==200){poll=false;errors=0;continue;}
            if(status!=202)break;
            errors=0;
        }else{
            if(status!=200)break;
            errors=0;
            xz_step_t step=xz_ota(&dev.cfg,response->data,response->n,code,&poll);
            config_trace(XZ_CFG_PARSE,(int)step,0,0,status,0);
            if (step!=XZ_PENDING || !dev.io->binding_code) break;
            if(!waiting)deadline=esp_timer_get_time()+120000000LL;
            rediscover=esp_timer_get_time()+30000000LL;
            waiting=true;
            if (strcmp(previous,code)) {
                dev.io->binding_code(code);
                memcpy(previous,code,sizeof(previous));
            }
        }
        for (int i=0;i<30 && dev.active();++i) vTaskDelay(pdMS_TO_TICKS(100));
    }
    if(dev.active() && esp_timer_get_time()>=deadline) config_trace(XZ_CFG_DEADLINE,0,0,0,0,0);
    if (dev.io->binding_code) dev.io->binding_code("");
    scrub(response,sizeof(*response)); free(response);
    scrub(code,sizeof(code)); scrub(previous,sizeof(previous));
    if(!xz_bound() || !dev.active()){
        if(waiting)report_issue(VL_CHAT_ACTIVATE);
        clear_endpoint();
        return false;
    }
    return verify_endpoint(false);
}

bool xz_turn(int16_t *pcm, size_t samples, size_t capacity)
{
    if (!xz_bound() || samples<VL_MIN_SAMPLES || samples>capacity || capacity>VL_DIALOG_SAMPLES) return false;
    bool ok=xz_stream(&dev,pcm,samples,capacity);
    // Only explicit authorization rejection invalidates a verified endpoint.
    // Never replay recorded speech when retrying a connection.
    if(!ok && dev.active() && dev.issue==VL_CHAT_AUTH)clear_endpoint();
    report_issue(dev.issue);
    return ok;
}
