/* One hello and session for all utterances. The caller owns the PCM
 * allocation and wipes the full capacity when this conversation ends. */
static bool stream_active(void *context)
{
    stream_t *s=context;
    return s->dev->active() && !atomic_load(&s->fault);
}

static bool run_turns(stream_t *s,int16_t *pcm,size_t n,size_t capacity)
{
    const vl_io_t *io=s->dev->io;
    bool answered=false;
    while(stream_active(s)){
        s->tts=s->heard=s->stop=false;s->last_play=0;
        stream_status(s,VL_THINKING);
        s->dev->issue=VL_CHAT_SEND;
        if(n<VL_MIN_SAMPLES || n>capacity || !upload(s,pcm,n))return false;
        s->dev->issue=VL_CHAT_REPLY;
        if(!wait_for_reply(s)){
            // Don't turn an empty follow-up after a real answer into a failed chat.
            if(answered && s->dev->issue==VL_CHAT_UNCLEAR && stream_active(s)){
                s->dev->issue=VL_CHAT_OK;
                return true;
            }
            // Surface the ended state before blocking transport teardown.
            if(s->dev->active()){
                if(io->issue)io->issue(s->dev->issue);
                stream_status(s,VL_ERROR);
            }
            return false;
        }
        answered=true;
        if(io->hosted_drain && s->dev->active())io->hosted_drain();
        if(!io->followup || !stream_active(s))return true;
        if(!vl_codec_margin()){vl_voice_stage(VL_STEP_RESOURCE);return false;}
        vl_voice_stage(VL_STEP_FOLLOWUP);
        s->dev->issue=VL_CHAT_MIC;
        int next=io->followup(pcm,capacity,stream_active,s,false);
        if(next<=0)return next==0;
        n=(size_t)next;
    }
    return false;
}

#ifdef ESP_PLATFORM
/* Streaming counterpart used by the automatic dialog path. For the first
 * turn the helper was started before the WSS connect; every follow-up starts
 * a fresh helper after the previous reply's speaker tail has drained. */
static bool run_turns_live(stream_t *s,int16_t *pcm,size_t capacity)
{
    const vl_io_t *io=s->dev->io;
    bool first=true;
    while(stream_active(s)){
        if(!first){
            if(!io->followup)return true;
            if(!vl_codec_margin()){vl_voice_stage(VL_STEP_RESOURCE);return false;}
            vl_voice_stage(VL_STEP_FOLLOWUP);
            s->dev->issue=VL_CHAT_MIC;
            if(!live_spawn(s->dev,pcm,capacity,false))return false;
        }
        s->tts=s->heard=s->stop=false;s->last_play=0;
        s->dev->issue=VL_CHAT_SEND;
        if(!upload_live(s,pcm,capacity)){
            bool natural=atomic_load_explicit(&live.ended,memory_order_acquire);
            int result=atomic_load_explicit(&live.result,memory_order_acquire);
            if(!natural)live_abort_join();
            else live_join();
            if(natural && result==0){s->dev->issue=VL_CHAT_OK;return true;}
            if(result<0 && s->dev->active())s->dev->issue=VL_CHAT_MIC;
            return false;
        }
        live_join();
        s->dev->issue=VL_CHAT_REPLY;
        if(!wait_for_reply(s)){
            if(s->dev->active()){
                if(io->issue)io->issue(s->dev->issue);
                stream_status(s,VL_ERROR);
            }
            return false;
        }
        if(io->hosted_drain && s->dev->active())io->hosted_drain();
        if(!io->followup || !stream_active(s))return true;
        first=false;
    }
    return false;
}
#endif
