/* Re-resolve temporary media URLs. Never play a changed feed by list position. */
static void recall_item(const recent_item_t *item)
{
    if(!ne_active(&client))return;
    if(item->owner==RADIO){
        media_run(RADIO_PLAY,item->source,0);return;
    }
    if(item->owner==PODCAST){
        media_run(POD_LOAD,item->source,0);
        if(!ne_active(&client))return;
        for(unsigned i=0;i<episode_count;i++){
            if(episodes[i].album==item->album && episode_key(&episodes[i])==item->id){
                media_run(POD_PLAY,item->source,i);return;
            }
        }
        ne_view_t missing={.state=NE_FAIL,.source=item->source};
        media_show(&missing);return;
    }
    if(!authenticated)authenticated=saved=ne_store_read(&client.auth);
    source=item->source;total=index_now=0;album_cover=0;has_more=false;
    if(!authenticated && !ne_public(source)){publish(NE_INVALID,NULL);return;}
    if(ne_episodes(source) && item->album){
        list_id=item->album;episode_batch=item->batch;sub_batch=0;
        select_source(source,NE_MAX+episode_batch,"");
        if(!ne_active(&client) || !total)return;
        for(unsigned i=0;i<total;i++)if(songs[i].id==item->id){
            taskENTER_CRITICAL(&lock);
            if(ne_active(&client))shared.view.queue=false;
            taskEXIT_CRITICAL(&lock);
            play_queue(i);return;
        }
        publish(NE_FAIL,NULL);return;
    }
    songs[0]=(ne_track_t){.id=item->id,.seconds=item->duration};
    memcpy(songs[0].title,item->title,sizeof item->title);
    memcpy(songs[0].artist,item->artist,sizeof item->artist);
    total=1;
    taskENTER_CRITICAL(&lock);
    memcpy(shared.names[0],item->title,sizeof item->title);
    taskEXIT_CRITICAL(&lock);
    play(0);
}
