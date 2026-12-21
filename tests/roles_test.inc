static uint64_t role_digest(int left,int top,int right,int bottom)
{
    uint64_t h=1469598103934665603ULL;
    for(int y=top;y<bottom;y++)for(int x=left;x<right;x++)h=(h^pixels[y*MB_W+x])*1099511628211ULL;
    return h;
}
static void role_frames(void)
{
    mb_actor_t a={0};mb_input_t in={.wake=active};
    uint64_t silhouettes[MB_ROLE_ANIMALS]={0};
    v=(mb_view_t){.page=HOME,.status=ST_OFFLINE,.pref=mb_defaults(),.card=0};
    mb_role_enter(&a,&v,1000000);
    assert(mb_hit(&v,240,425)==ACT_NONE && mb_hit(&v,79,42)==ACT_DESKTOP);
    assert(mb_hit(&v,210,208)==ACT_ROLE_PLAY);
    assert(mb_hit(&v,388,425)==ACT_NONE && mb_hit(&v,90,425)==ACT_NONE);
    redraw();snapshot("animal_offline");
    assert(mb_touch(&in,&v,true,215,199,100)==ACT_NONE);
    assert(mb_touch(&in,&v,false,315,200,200)==ACT_NONE); // not ordered to read or record
    v.page=ROLE_PICKER;redraw();snapshot("role_picker");
    assert(mb_hit(&v,240,440)==ACT_ROLE_REDUCE && mb_hit(&v,397,42)==ACT_BACK);
    for(int i=0;i<MB_ROLE_ANIMALS;i++){
        assert((int)mb_hit(&v,96+(i%3)*144,210+(i/3)*134)==ACT_ROLE_SLOT_0+i);
    }
    assert(mb_hit(&v,240,110)==ACT_ROLE_SLOT_6);
    for(unsigned id=0;id<MB_ROLE_ANIMALS;id++){
        const int64_t now=2000000+id*3000000;
        v.role.selected=id;v.page=HOME;
        mb_role_enter(&a,&v,now);
        redraw();silhouettes[id]=role_digest(48,91,436,367);
        for(unsigned j=0;j<id;j++)assert(silhouettes[j]!=silhouettes[id]);
        memcpy(normal,pixels,sizeof normal);
        unsigned duration=mb_role_duration(id);
        assert(duration>=800 && duration<=1500);
        mb_role_request(&a,&v,ACT_ROLE_PLAY,now);
        uint64_t prior=0;unsigned changes=0,whole_body=0;
        for(unsigned f=0;f<14;f++){
            int64_t time=now+(int64_t)f*100000;
            mb_role_tick(&a,&v,time,0,false,false);
            assert(v.role.ms%MB_ROLE_FPS_MS==0);
            if(f*100<duration)assert(v.role.motion==ROLE_PLAY);
            else assert(v.role.motion==ROLE_IDLE);
            redraw();
            uint64_t h=role_digest(44,88,437,375);
            changes+=h!=prior;prior=h;
            unsigned difference=0;
            for(int y=267;y<360;y++)for(int x=65;x<408;x++)
                if(pixels[y*MB_W+x]!=normal[y*MB_W+x])difference++;
            whole_body+=difference>100;
            char key[36];snprintf(key,sizeof key,"role_%u_%u",id,f);snapshot(key);
        }
        assert(changes>=6 && whole_body>=3);
    }
    v.role.selected=0;v.role.reduced=true;
    mb_role_enter(&a,&v,25000000);
    mb_role_request(&a,&v,ACT_ROLE_CHEER,25000000);
    mb_role_tick(&a,&v,25100000,0,false,false);assert(v.role.motion==ROLE_CHEER);
    redraw();memcpy(normal,pixels,sizeof normal);snapshot("role_reduced");
    mb_role_tick(&a,&v,25400000,0,false,false);redraw();assert(!memcmp(normal,pixels,sizeof normal));
    v.role.reduced=false;
    mb_role_enter(&a,&v,26000000);
    mb_role_request(&a,&v,ACT_ROLE_HELLO,26000000);
    assert(a.local==ROLE_HELLO);
    v.status=ST_LISTENING;v.online=true;
    mb_role_tick(&a,&v,26010000,0,false,false);
    assert(v.role.motion==ROLE_HEAR && a.local==ROLE_IDLE && !v.role.mouthing);
    assert(mb_hit(&v,210,208)==ACT_NONE);redraw();snapshot("role_listening");
    v.status=ST_THINKING;mb_role_tick(&a,&v,26200000,0,false,false);assert(v.role.motion==ROLE_THINK);
    mb_role_tick(&a,&v,26600000,0,false,false);redraw();snapshot("role_thinking");
    v.status=ST_SPEAKING;mb_role_tick(&a,&v,26800000,2,false,false);
    assert(v.role.motion==ROLE_SPEAK && v.role.mouthing);redraw();snapshot("role_speaking");
    mb_role_tick(&a,&v,27200000,0,false,false);assert(!v.role.mouthing);
    v.pref.volume=0;mb_role_tick(&a,&v,27210000,2,false,false);assert(!v.role.mouthing);
    v.pref.volume=3;
    v.chat_popup=true;v.popup_card=1;v.study.card=321;v.study.saved=314;v.study.has_saved=true;
    mb_role_tick(&a,&v,27220000,2,false,false);
    assert(!mb_role_visible(&v) && !v.role.mouthing && v.card==0);
    assert(mb_hit(&v,240,425)==ACT_POPUP_CLOSE && mb_hit(&v,79,42)==ACT_DESKTOP);
    assert(!mb_begin(&in,&v,2) && !in.owner);redraw();snapshot("role_teaching");
    assert(v.study.card==321 && v.study.saved==314 && !v.study.dirty && v.card==0);
    v.popup_card=MB_DECK;
    assert(!mb_draw(pixels,data,sizeof data,&v));
    v.page=DESKTOP;redraw();memcpy(normal,pixels,sizeof normal);
    v.chat_popup=false;redraw();assert(!memcmp(normal,pixels,sizeof normal));
    v.page=HOME;
    mb_role_enter(&a,&v,28000000);v.status=ST_READY;strcpy(v.binding,"12345");
    mb_role_request(&a,&v,ACT_ROLE_PLAY,28000000);
    mb_role_tick(&a,&v,28100000,0,false,false);
    assert(a.local==ROLE_IDLE && !v.role.mouthing && !mb_role_visible(&v));
    redraw();snapshot("role_binding");memset(v.binding,0,sizeof v.binding);
    mb_role_request(&a,&v,ACT_ROLE_PLAY,28200000);
    mb_role_tick(&a,&v,28300000,0,false,true);
    assert(v.role.motion==ROLE_IDLE && v.role.ms==0);
    v.page=ROLE_PICKER;redraw();
    assert(mb_key(&in,&v,true,10)==ACT_NONE && mb_key(&in,&v,true,600000)==ACT_NONE);
    v.page=HOME;assert(mb_key(&in,&v,true,700000)==ACT_NONE && mb_key(&in,&v,false,800000)==ACT_NONE);
    assert(mb_touch(&in,&v,true,240,425,810000)==ACT_PTT);
    assert(mb_touch(&in,&v,false,240,425,820000)==ACT_PTT_STOP);
    v.page=DESKTOP;mb_role_tick(&a,&v,29000000,2,false,false);
    assert(!mb_role_visible(&v) && v.role.motion==ROLE_IDLE && !v.role.ms && !v.role.mouthing);
    puts("PASS six unique whole-body RGB565 figures and 84 bounded frames, three local actions, reduced motion, voice timing/priority, no animations outside AI, unchanged PTT input");
}
