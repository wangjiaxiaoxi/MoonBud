/* Public sources use the same finite operation generation as the music box. */
void media_close(mb_view_t *ui)
{
    if(worker && ui->ne.state!=NE_ENTRY){
        command(STOP,0,false,0,NULL);
        mb_tv_audio_fence();
    }
    ui->ne=(ne_view_t){.state=NE_ENTRY};
    ui->listening=(pod_session_t){0};
}
void media_control(mb_view_t *ui,mb_action_t action)
{
    ne_view_t *v=&ui->ne;
    bool radio=(ui->mini.owner?ui->mini.owner:ui->page)==RADIO;
    pod_session_t *session=&ui->listening;
    if(action==ACT_BACK || action==ACT_MEDIA_LIST){
        if(!radio && session->setup){session->setup=false;return;}
        *session=(pod_session_t){0};
        if(!radio && v->state>=NE_READY && v->count){
            command(POD_LIST,0,false,v->source,NULL);
            mb_tv_audio_fence();
        }else{
            unsigned source=v->source;
            media_close(ui);
            if(!radio)v->source=source>=POD_ALBUMS?ui->xm.group:pod_start(pod_group(source));
        }
        return;
    }
    if(ui->net.wifi!=VL_WIFI_UP)return;
    if(radio && action==ACT_RADIO_TIMER && v->state==NE_PLAYING){
        if(session->until && session->timer==2)*session=(pod_session_t){0};
        else{
            session->timer=session->until?session->timer+1:0;
            session->remaining=900u<<session->timer;
            session->until=esp_timer_get_time()+1000000LL*session->remaining;
        }
        return;
    }
    if(!radio && v->state==NE_LISTS && v->count){
        if(action==ACT_IMMERSE){
            *session=(pod_session_t){.setup=true,.mode=POD_LOOP};
            return;
        }
        if(session->setup){
            if(action>=ACT_IMMERSE_MODE && action<ACT_IMMERSE_MIN)session->mode=action-ACT_IMMERSE_MODE;
            else if(action>=ACT_IMMERSE_MIN && action<=ACT_IMMERSE_LAST)session->timer=action-ACT_IMMERSE_MIN;
            else if(action==ACT_IMMERSE_PICK)session->first=(session->first+1)%v->count;
            else if(action==ACT_IMMERSE_START && session->first<v->count){
                session->setup=false;
                session->remaining=900u<<session->timer;
                session->until=esp_timer_get_time()+1000000LL*session->remaining;
                command(POD_PLAY,session->first,false,v->source,NULL);
                v->state=NE_BUFFER;
            }
            return;
        }
        session->finished=false;
    }
    if(!radio && v->state==NE_ENTRY && (action==ACT_POD_GROUP_PREV || action==ACT_POD_GROUP_NEXT)){
        unsigned group=pod_group(v->source);
        v->source=pod_start((group+(action==ACT_POD_GROUP_NEXT?1:POD_GROUPS-1))%POD_GROUPS);
        return;
    }
    if(!radio && v->state==NE_ENTRY && action>=ACT_NE_ROW_0 && action<=ACT_NE_ROW_4){
        unsigned slot=action-ACT_NE_ROW_0;
        if(ui->xm.mode==XM_MINE){
            if(slot>=XM_SLOTS || !ui->xm.items[slot].id[0])return;
            v->source=POD_ALBUMS+slot;
        }else{
            unsigned group=pod_group(v->source),album=pod_start(group)+slot;
            if(album>=pod_start(group+1))return;
            v->source=album;
        }
    }
    if(!ensure_media_worker()){
        if(radio && action>=ACT_NE_ROW_0 && action<=ACT_NE_ROW_4)v->source=action-ACT_NE_ROW_0;
        v->state=NE_FAIL;return;
    }
    unsigned channel=v->source,pick=v->index;
    if(!radio && (action==ACT_POD_BACK || action==ACT_POD_FORWARD)){
        taskENTER_CRITICAL(&lock);
        ne_view_t *s=&shared.view;
        if(s->state==NE_PLAYING && s->source==channel && s->index==pick){
            unsigned limit=s->duration?s->duration-1:86399;
            unsigned pos=action==ACT_POD_FORWARD?s->seconds+15:(s->seconds>15?s->seconds-15:0);
            s->seconds=v->seconds=pos>limit?limit:pos;
            atomic_store(&pod_seek,s->seconds+1);
        }
        taskEXIT_CRITICAL(&lock);
        return;
    }
    if(radio && action==ACT_RADIO_LAST && v->state==NE_ENTRY){
        channel=MEDIA_CHANNELS-1;pick=0;
    }else if(action>=ACT_NE_ROW_0 && action<=ACT_NE_ROW_4){
        unsigned row=action-ACT_NE_ROW_0;
        if(v->state==NE_ENTRY){if(radio)channel=row;pick=0;}
        else if(v->state==NE_LISTS && row<v->count)pick=row;
        else return;
    }else if(action==ACT_PLAY && (v->state==NE_PLAYING || v->state==NE_PAUSED)){
        if(radio)media_close(ui);
        else atomic_store(&paused,v->state==NE_PLAYING);
        return;
    }else if(action==ACT_SONG_NEXT || action==ACT_SONG_BACK){
        int delta=action==ACT_SONG_NEXT?1:-1;
        if(radio)channel=(channel+MEDIA_CHANNELS+delta)%MEDIA_CHANNELS;
        else if(v->count)pick=(pick+v->count+delta)%v->count;
        else return;
    }else if(action!=ACT_PLAY && action!=ACT_NE_RETRY)return;
    operation_t op=radio?RADIO_PLAY:(v->state==NE_ENTRY || v->state==NE_FAIL)?POD_LOAD:POD_PLAY;
    command(op,pick,false,channel,NULL);
    if(radio)v->source=channel;
    v->state=op==POD_LOAD?NE_FETCH:NE_BUFFER;
}
