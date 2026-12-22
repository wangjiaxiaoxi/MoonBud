static void pet_views(void)
{
    mb_actor_t a={0};
    v=(mb_view_t){.page=HOME,.status=ST_OFFLINE,.pref=mb_defaults()};
    v.role.selected=MB_ROLE_FACE;
    mb_role_enter(&a,&v,1000000);
    assert(mb_hit(&v,397,42)==ACT_PET_MENU && !mb_pet_wake_allowed(&v,false));
    v.page=PET_MENU;v.role.bond=65;
    assert(mb_hit(&v,397,42)==ACT_BACK && mb_hit(&v,350,235)==ACT_PET_FEED);
#ifdef MB_COMMUNITY
    assert(mb_hit(&v,372,330)==ACT_NONE);
#else
    assert(mb_hit(&v,372,330)==ACT_PET_WAKE);
#endif
    redraw();snapshot("pet_menu");
    assert(mb_pet_feed(&a,&v,2000000) && v.page==HOME && v.role.bond==70);
    mb_role_tick(&a,&v,2300000,0,false,false);
    assert(v.role.feeding && v.role.full && !a.guard_armed);
    redraw();snapshot("pet_feed");
    v.page=PET_MENU;
    assert(mb_hit(&v,350,235)==ACT_NONE && !mb_pet_feed(&a,&v,3000000));
    v.role.bond=99;
    mb_role_tick(&a,&v,32000000,0,false,false);
    assert(!v.role.full && mb_pet_feed(&a,&v,32000000) && v.role.bond==100);

    v.role.bond=65;
    mb_role_enter(&a,&v,35000000);
    unsigned invitations=0,gestures=0;
    for(int i=0;i<240;i++){
        mb_role_tick(&a,&v,35000000+i*100000,0,false,false);
        assert(!v.role.preparing && !a.guard_armed);
        if(v.role.asking){
            assert(v.role.mask_pose==MASK_HEART && !v.role.controls);
            if(!invitations){redraw();snapshot("pet_ask");}
            invitations++;
        }else if(v.role.mask_pose>=MASK_CURIOUS)gestures++;
    }
    assert(invitations==31 && gestures==12 && v.role.bond==65);
    mb_role_enter(&a,&v,60000000);a.idle_seed=0;
    mb_role_tick(&a,&v,77000000,0,false,false);
    assert(v.role.asking);
    mb_mask_touch(&a,&v,240,110,77100000);
    assert(v.role.bond==68);
    v.role.wake_enabled=true;
#ifdef MB_COMMUNITY
    assert(!mb_pet_wake_allowed(&v,false));
    puts("PASS community: wake detector unavailable");
#else
    assert(mb_pet_wake_allowed(&v,false) && !mb_pet_wake_allowed(&v,true));
    v.role.preparing=true;assert(!mb_pet_wake_allowed(&v,false));v.role.preparing=false;
    v.chat_popup=true;assert(!mb_pet_wake_allowed(&v,false));v.chat_popup=false;
    v.status=ST_THINKING;assert(!mb_pet_wake_allowed(&v,false));
    v.status=ST_SPEAKING;assert(!mb_pet_wake_allowed(&v,false));
    v.status=ST_LISTENING;assert(!mb_pet_wake_allowed(&v,false));
    v.status=ST_READY;
    for(int i=PLAYER;i<=PET_MENU;i++){
        v.page=(mb_page_t)i;
        assert(!mb_pet_wake_allowed(&v,false));
    }
    v.page=HOME;
    mb_role_tick(&a,&v,140000000,0,false,true);
    assert(mb_pet_wake_allowed(&v,false));
    mb_pet_greet(&a,&v,141000000);
    mb_role_tick(&a,&v,141100000,0,false,false);
    assert(v.role.greeting && v.role.controls && !mb_pet_wake_allowed(&v,false));
    assert(!a.guard_armed && !a.guard_sent && !v.role.preparing);
    redraw();snapshot("pet_wake");
    mb_role_tick(&a,&v,143000000,0,false,false);
    assert(!v.role.greeting && mb_pet_wake_allowed(&v,false));
    v.role.wake_active=true;redraw();snapshot("pet_indicator");
#endif
    v.role.selected=0;
    mb_role_enter(&a,&v,150000000);a.idle_seed=0;
    mb_role_tick(&a,&v,167000000,0,false,false);
    assert(v.role.asking && mb_hit(&v,397,42)==ACT_PET_MENU);
    mb_role_request(&a,&v,ACT_ROLE_HELLO,167100000);
    assert(v.role.bond==71);
#ifdef MB_COMMUNITY
    bool asking_before=v.role.asking;
    mb_pet_greet(&a,&v,167200000);
    assert(v.role.bond==71 && v.role.asking==asking_before && !v.role.greeting);
    puts("PASS community: no wake greeting or bonding change");
#else
    mb_pet_greet(&a,&v,167200000);
    assert(v.role.bond==71 && !v.role.asking);
    puts("PASS pet invitations, gesture timing, bonding, cooldown, wake eligibility and local-only greeting");
#endif
}
