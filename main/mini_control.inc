static bool player_page(mb_page_t p){return p==NETEASE || p==PODCAST || p==RADIO;}
static bool running(ne_state_t s){return s==NE_PLAYING || s==NE_PAUSED || s==NE_BUFFER;}
static void close_player(mb_view_t *v,mb_page_t owner)
{
    if(owner==NETEASE)ne_close(v,false);
    else media_close(v);
    if(owner==PODCAST)v->xm=(xm_view_t){0};
    v->mini.owner=0;
}
void mb_media_transition(mb_view_t *v,mb_page_t prior)
{
    if(player_page(prior)){
        if(v->page==DESKTOP && running(v->ne.state)){
            v->mini.owner=prior;v->ne.prism=false;
            if(prior==NETEASE && v->ne.queue)ne_control(v,ACT_NE_QUEUE);
            v->ne.queue=false;
        }else close_player(v,prior);
    }
    if(v->mini.owner && (v->page==HOME || v->page==LIVE_TV || v->page==PLAYER ||
       v->page==XZ_SETUP || mb_study_page(v->page) || v->page==PINYIN_CARD ||
       v->page==ROLE_PICKER || v->page==CHOOSER)){
        close_player(v,v->mini.owner);
    }
    if(v->page!=DESKTOP)v->mini.history=v->mini.confirm=false;
}
static void show_recent(mb_view_t *v)
{
    taskENTER_CRITICAL(&lock);
    history_screen=recent;
    taskEXIT_CRITICAL(&lock);
    v->mini.history=true;v->mini.list=&history_screen;v->mini.page=0;
    v->mini.confirm=v->mini.offline=false;v->mini.revision++;
}
bool mb_mini_action(mb_view_t *v,mb_action_t a)
{
    bool from_shade=v->shade && a>=ACT_MINI_OPEN && a<=ACT_MINI_STOP;
    if(v->page!=DESKTOP && !from_shade)return false;
    mini_t *m=&v->mini;
    mb_page_t owner=m->owner;
    if(a==ACT_RECENT){show_recent(v);return true;}
    if(m->history && !from_shade){
        if(a==ACT_BACK || a==ACT_DESKTOP){
            if(m->confirm)m->confirm=false;else m->history=false;
        }else if(a==ACT_RECENT_CLEAR){
            if(!m->confirm)m->confirm=true;
            else{
                if(owner)close_player(v,owner);
                recent_clear(false);show_recent(v);
            }
        }else if(!m->confirm && a==ACT_RECENT_PAGE)m->page^=1;
        else if(!m->confirm && a>=ACT_RECENT_ROW && a<=ACT_RECENT_LAST){
            recent_item_t item=history_screen.row[m->page*RECENT_ROWS+a-ACT_RECENT_ROW];
            if(!item.id)return true;
            if(v->net.wifi!=VL_WIFI_UP || !ensure_media_worker()){m->offline=true;return true;}
            if(owner)close_player(v,owner);
            m->history=false;
            v->page=(mb_page_t)item.owner;v->ne_desktop=true;
            v->ne_pod_home=ne_episodes(item.source) && v->page==NETEASE;
            v->ne=(ne_view_t){.state=NE_FETCH,.source=item.source};
            if(v->page==PODCAST && item.source>=POD_ALBUMS){
                v->xm.mode=XM_MINE;
#ifdef ESP_PLATFORM
                for(unsigned i=0;i<XM_SLOTS;i++)
                    if(!xm_read(i,&v->xm.items[i]))v->xm.items[i]=(xm_album_t){0};
#endif
            }
            taskENTER_CRITICAL(&lock);
            pending_replay=item;
            taskEXIT_CRITICAL(&lock);
            command(RECALL,0,false,item.source,NULL);
        }
        return true;
    }
    if(!owner)return false;
    bool same=owner==NETEASE?(ne_episodes(v->ne.source)?a==ACT_NET_PODCASTS:a==ACT_NETEASE):
        owner==PODCAST?a==ACT_PODCAST:a==ACT_RADIO;
    if(a==ACT_MINI_OPEN || same){
        v->page=owner;m->owner=0;v->shade=false;return true;
    }
    if(a==ACT_MINI_STOP){close_player(v,owner);return true;}
    if(a==ACT_MINI_PLAY || a==ACT_MINI_NEXT){
        mb_action_t key=a==ACT_MINI_NEXT?ACT_SONG_NEXT:ACT_PLAY;
        if(owner==NETEASE)ne_control(v,key);
        else if(owner==RADIO && key==ACT_PLAY){
            if(v->ne.state==NE_PAUSED || v->ne.state==NE_PLAYING)atomic_store(&paused,v->ne.state==NE_PLAYING);
            else command(RADIO_PLAY,0,false,v->ne.source,NULL);
        }else media_control(v,key);
        return true;
    }
    if(a==ACT_PODCAST || a==ACT_RADIO || a==ACT_NETEASE || a==ACT_NET_PODCASTS)
        close_player(v,owner);
    return false;
}
