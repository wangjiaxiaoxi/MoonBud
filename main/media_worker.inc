/* Serialized with NetEase so there is exactly one network audio writer.
 * No NetEase session or redirects are shared with public stations. */
static mb_episode_t *episodes;
static unsigned episode_count,episode_feed;
static void media_discard(void)
{
    free(episodes);episodes=NULL;episode_count=0;
}
static void media_show(const ne_view_t *n)
{
    taskENTER_CRITICAL(&lock);
    if(ne_active(&client))shared.view=*n;
    taskEXIT_CRITICAL(&lock);
}
static void media_run(operation_t op,unsigned channel,unsigned pick)
{
    bool radio=op==RADIO_PLAY;
    ne_client_t pub={.generation=&generation,.current=client.current,.radio=radio,.podcast=!radio};
    ne_view_t screen={.source=channel,.state=NE_FAIL};
    if(channel>=(radio?MEDIA_CHANNELS:XM_TOTAL) || !ne_active(&pub))return;
    if(op==POD_LOAD){
        episode_feed=channel;
#ifdef ESP_PLATFORM
        episodes=heap_caps_calloc(NE_ROWS,sizeof(*episodes),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
        episodes=calloc(NE_ROWS,sizeof(*episodes));
#endif
        if(episodes)episode_count=media_feed(&pub,channel,episodes);
    }
    if(!radio && (!episodes || channel!=episode_feed || !episode_count)){
        media_show(&screen);return;
    }
    if(op==POD_LOAD || op==POD_LIST){
        screen.state=NE_LISTS;screen.count=episode_count;
        for(unsigned i=0;i<episode_count;i++)memcpy(screen.rows[i],episodes[i].name,NE_NAME);
        media_show(&screen);return;
    }
    if(!radio && pick>=episode_count){media_show(&screen);return;}
    screen.state=NE_BUFFER;screen.index=radio?channel:pick;
    screen.count=radio?MEDIA_CHANNELS:episode_count;
    if(!radio){
        memcpy(screen.title,episodes[pick].name,NE_NAME);
        screen.duration=episodes[pick].duration;
    }
    media_show(&screen);
    const char *url=radio?radio_url(channel):episodes[pick].url;
    recent_item_t item={.owner=radio?RADIO:PODCAST,.source=channel,.id=channel+1};
    if(!radio){
        item.id=episode_key(&episodes[pick]);item.album=episodes[pick].album;
        item.duration=screen.duration;memcpy(item.title,screen.title,NE_NAME);
    }
    unsigned resume=recent_begin(item);
    if(!radio){
        pub.seek=&pod_seek;
        if(resume)pod_jump(&pub.cursor,resume);
#ifdef ESP_PLATFORM
        pub.cursor.history=heap_caps_malloc(POD_HISTORY*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#endif
    }
    bool ok;
    unsigned retry=0;
    do{
        pub.cursor.reopen=false;
        ok=ne_audio(&pub,url,&paused,&stop,progress);
        if(radio && !ok && ne_active(&pub) && retry++==0){
            pub.radio_tls=true;
            media_show(&screen);
            pub.cursor.reopen=true;
        }
    }while(pub.cursor.reopen && ne_active(&pub));
    free(pub.cursor.history);
    if(ok && ne_active(&pub))recent_complete();
    taskENTER_CRITICAL(&lock);
    if(ne_active(&pub))shared.view.state=ok?NE_END:NE_INTERRUPTED;
    taskEXIT_CRITICAL(&lock);
}
