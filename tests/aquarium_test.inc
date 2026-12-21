#include "aquarium.h"
#include "aquarium_data.h"

static bool clear_probe(const mb_view_t *s)
{
    return !s->aq.food && !s->aq.ripple && !s->aq.cooldown && !s->aq.frame;
}
static unsigned aq_wakes;
static bool wake_water(int64_t now){(void)now;aq_wakes++;return false;}
static void aq_ok_tap(mb_input_t *p,mb_view_t *s,int64_t t,mb_action_t out)
{
    assert(mb_key(p,s,true,t)==ACT_NONE);
    assert(mb_key(p,s,true,t+30000)==ACT_NONE);
    assert(mb_key(p,s,false,t+60000)==ACT_NONE);
    assert(mb_key(p,s,false,t+90000)==out);
}
static void aquarium_input(void)
{
    mb_input_t p={.wake=wake_water};
    v=(mb_view_t){.page=AQ_PRISM,.status=ST_READY,.online=true,.pref=mb_defaults()};
    memcpy(v.binding,"12345",6);   // a late pairing indicator must not change aquarium input
    assert(mb_touch(&p,&v,true,80,42,1)==ACT_NONE &&
           mb_touch(&p,&v,false,80,42,2)==ACT_NONE && !aq_wakes);
    memset(v.binding,0,sizeof v.binding);
    assert(mb_key(&p,&v,false,50000)==ACT_NONE);
    aq_ok_tap(&p,&v,100000,ACT_NONE);
    assert(aq_wakes==1 && mb_key(&p,&v,false,490000)==ACT_NONE);
    assert(mb_key(&p,&v,false,490001)==ACT_AQ_FEED);
    assert(mb_key(&p,&v,false,610000)==ACT_NONE);
    aq_ok_tap(&p,&v,800000,ACT_NONE);
    // Raw second press before the expiry; its debounce and release are later.
    aq_ok_tap(&p,&v,1185000,ACT_DESKTOP);
    assert(!p.single && !p.prism_pair && mb_key(&p,&v,false,1570000)==ACT_NONE);
    // A bounce shorter than debounce cannot eat the first physical click.
    aq_ok_tap(&p,&v,1700000,ACT_NONE);
    assert(mb_key(&p,&v,true,2070000)==ACT_NONE);
    assert(mb_key(&p,&v,false,2078000)==ACT_NONE);
    assert(mb_key(&p,&v,false,2090001)==ACT_AQ_FEED);
    assert(mb_key(&p,&v,true,2200000)==ACT_NONE);
    assert(mb_key(&p,&v,true,2230000)==ACT_NONE);
    assert(mb_key(&p,&v,true,2700000)==ACT_NONE);
    assert(mb_key(&p,&v,false,2730000)==ACT_NONE);
    assert(mb_key(&p,&v,false,2760000)==ACT_NONE &&
           mb_key(&p,&v,false,3090000)==ACT_NONE && !p.owner);
    // Holding across app transition cannot feed or become a talk press.
    v.page=AQ_SETUP;
    assert(mb_key(&p,&v,true,3200000)==ACT_NONE);
    v.page=AQ_PRISM;
    assert(mb_key(&p,&v,true,3700000)==ACT_NONE && mb_key(&p,&v,false,3800000)==ACT_NONE);
    assert(mb_key(&p,&v,false,4150000)==ACT_NONE);
    p.wake=asleep;
    aq_ok_tap(&p,&v,4300000,ACT_NONE);
    assert(mb_key(&p,&v,false,4800000)==ACT_NONE);
    puts("PASS aquarium physical OK deferred once, near-boundary double cancel/exit, bounce/long/held-through/sleep, no optical touch or microphone");
}
static void aquarium_clock(void)
{
    mb_aq_clock_t c={0};
    v=(mb_view_t){.page=DESKTOP,.status=ST_READY,.online=true,.pref=mb_defaults()};
    v.desk_second=false;
    assert(mb_hit(&v,386,244)==ACT_APP_AQUARIUM);
    assert(mb_apps_action(&v,ACT_APP_AQUARIUM) && v.page==AQUARIUM && clear_probe(&v));
    assert(mb_hit(&v,79,42)==ACT_DESKTOP && mb_hit(&v,393,42)==ACT_AQ_SETUP);
    assert(mb_hit(&v,211,172)==ACT_AQ_RIPPLE && mb_aq_action(&v,ACT_AQ_RIPPLE,211,172));
    assert(v.aq.ripple==1 && v.aq.ripple_x==211 && v.aq.ripple_y==172 && !v.aq.food);
    assert(mb_hit(&v,240,425)==ACT_AQ_FEED && mb_aq_action(&v,ACT_AQ_FEED,240,425));
    assert(v.aq.food==1 && v.aq.cooldown==10);
    mb_aq_tick(&c,&v,100000,false);mb_aq_tick(&c,&v,199999,false);assert(!v.aq.frame);
    mb_aq_tick(&c,&v,200000,false);assert(v.aq.frame==1 && v.aq.food==2 && v.aq.cooldown==9);
    assert(mb_hit(&v,240,425)==ACT_NONE && mb_aq_action(&v,ACT_AQ_FEED,240,425) && v.aq.food==2);
    mb_aq_tick(&c,&v,1080000,false);assert(v.aq.frame==2); // skip catch-up
    for(int i=1;i<=19;i++)mb_aq_tick(&c,&v,1080000+i*100000,false);
    assert(!v.aq.food && !v.aq.cooldown && !v.aq.ripple);
    assert(mb_hit(&v,90,427)==ACT_AQ_PAUSE && mb_aq_action(&v,ACT_AQ_PAUSE,90,427));
    assert(v.aq.paused && mb_hit(&v,211,172)==ACT_NONE);
    mb_aq_t still=v.aq;
    mb_aq_tick(&c,&v,3100000,false);mb_aq_tick(&c,&v,3300000,true);
    assert(!memcmp(&still,&v.aq,sizeof still) && !c.due);
    assert(mb_aq_action(&v,ACT_AQ_PAUSE,90,427) && !v.aq.paused);
    assert(mb_aq_action(&v,ACT_AQ_CALM,390,427) && v.aq.calm && mb_hit(&v,211,172)==ACT_NONE);
    assert(mb_aq_action(&v,ACT_AQ_SETUP,393,42) && v.page==AQ_SETUP);
    assert(mb_hit(&v,397,42)==ACT_BACK && mb_aq_action(&v,ACT_BACK,397,42) && v.page==AQUARIUM);
    assert(mb_aq_action(&v,ACT_AQ_SETUP,393,42) && v.page==AQ_SETUP);
    assert(mb_hit(&v,240,429)==ACT_AQ_PRISM && mb_aq_action(&v,ACT_AQ_PRISM,240,429) && v.page==AQ_PRISM);
    assert(mb_aq_action(&v,ACT_AQ_FEED,0,0) && v.aq.food==1);
    assert(mb_apps_action(&v,ACT_DESKTOP) && v.page==DESKTOP && clear_probe(&v));
    mb_aq_tick(&c,&v,5000000,false);assert(!c.due && clear_probe(&v));
    assert(mb_apps_action(&v,ACT_APP_AQUARIUM) && v.page==AQUARIUM && !v.aq.calm);
    mb_input_t pen={.wake=wake_water};
    assert(mb_hit(&v,240,42)==ACT_AQ_DRAW && mb_aq_action(&v,ACT_AQ_DRAW,240,42));
    assert(mb_hit(&v,380,424)==ACT_NONE);
    int path[][2]={{3,5},{11,9},{16,5},{23,5},{28,10},{23,15},{16,15},{11,11},{3,15},{3,5}};
    for(unsigned i=0;i<sizeof path/sizeof path[0];i++){
        int x=54+12*path[i][0],y=126+12*path[i][1];
        mb_action_t a=mb_touch(&pen,&v,true,x,y,6000000+i*30000);
        assert(a==ACT_AQ_INK && mb_aq_action(&v,a,x,y));
    }
    assert(mb_touch(&pen,&v,true,455,375,6400000)==ACT_AQ_LIFT);
    mb_aq_action(&v,ACT_AQ_LIFT,0,0);
    assert(mb_touch(&pen,&v,false,380,424,6500000)==ACT_AQ_LIFT);
    mb_aq_action(&v,ACT_AQ_INK,330,234);
    assert(v.aq.draft.row[9]&(1u<<23));
    assert(!(v.aq.draft.row[9]&(1u<<17)));
    mb_aq_action(&v,ACT_AQ_COLOR,214,424);
    redraw();snapshot("aq_drawing");
    assert(mb_hit(&v,380,424)==ACT_AQ_RELEASE && mb_aq_action(&v,ACT_AQ_RELEASE,380,424));
    assert(v.fish.marked && v.fish.color==1 && !v.aq.drawing);
    redraw();snapshot("aq_custom");
    uint64_t before=role_digest(190,236,290,316);
    mb_aq_action(&v,ACT_AQ_RIPPLE,240,280);
    v.aq.ripple=0;redraw();assert(before!=role_digest(190,236,290,316));
    mb_aq_action(&v,ACT_AQ_DRAW,240,42);mb_aq_action(&v,ACT_AQ_CLEAR,73,424);
    assert(!v.aq.draft.marked && mb_hit(&v,380,424)==ACT_NONE);
    mb_aq_action(&v,ACT_BACK,393,42);assert(v.fish.marked && !v.aq.drawing);
    assert(mb_hit(&v,388,110)==ACT_AQ_BETTA && mb_aq_action(&v,ACT_AQ_BETTA,388,110));
    assert(v.betta && v.fish.marked);
    redraw();snapshot("aq_betta");
    assert(mb_hit(&v,92,110)==ACT_AQ_SCENE);
    for(int scene=1;scene<=3;scene++){
        mb_aq_action(&v,ACT_AQ_SCENE,92,110);
        assert(v.aquarium_scene==scene%3 && v.betta && v.fish.marked);
        redraw();
        if(scene<3){
            snapshot(scene==1?"aq_reef":"aq_summer");
            v.betta=false;redraw();snapshot(scene==1?"reef_school":"summer_school");v.betta=true;
        }
    }
    for(unsigned f=0;f<160;f++){
        v.aq.frame=f;
        char path[32];snprintf(path,sizeof path,"betta_%02u",f);
        redraw();snapshot(path);
    }
    v.aq.frame=0;redraw();
    uint64_t idle=role_digest(100,130,380,328);
    mb_aq_action(&v,ACT_AQ_RIPPLE,240,230);v.aq.dart=4;v.aq.ripple=0;
    redraw();assert(idle!=role_digest(100,130,380,328));
    mb_aq_action(&v,ACT_AQ_FEED,240,427);assert(v.aq.food);
    v.aquarium_scene=2;
    mb_aq_action(&v,ACT_AQ_SETUP,393,42);mb_aq_action(&v,ACT_AQ_PRISM,240,429);
    redraw();assert(v.betta && !pixels[0] && !pixels[110*480+388]);
    uint64_t projected=role_digest(0,0,480,480);
    v.aquarium_scene=0;redraw();assert(projected==role_digest(0,0,480,480));
    assert(mb_apps_action(&v,ACT_DESKTOP) && mb_apps_action(&v,ACT_APP_AQUARIUM) && v.betta);
    mb_aq_action(&v,ACT_AQ_BETTA,388,110);assert(!v.betta && v.fish.marked);
    puts("PASS solitary betta, flare, feed, prism and return to custom school");
    puts("PASS aquarium draw, interpolate, lift, recolor, release, dodge and cancel");
    puts("PASS aquarium desktop/normal/water/food/expiry/cooldown/quiet/pause/setup/prism/home, ≤10 Hz and hidden/off no animation");
}
static bool aq_prism_colour(uint16_t color)
{
    if(!color || color==AQ_PELLET_PRISM)return true;
    for(unsigned i=0;i<aq_profiles[1].n;i++){
        aq_species_t f=aq_species[aq_profiles[1].id[i]];
        for(unsigned j=0;j<f.n;j++)
            if(color==aq_shapes[f.shape+j].prism)return true;
    }
    return false;
}
static void aquarium_frames(void)
{
    (void)aq_points;
    v=(mb_view_t){.page=AQUARIUM,.status=ST_OFFLINE,.pref=mb_defaults()};
    uint64_t prev[2]={0};unsigned changed[2]={0};
    for(unsigned optical=0;optical<2;optical++){
        v.page=optical?AQ_PRISM:AQUARIUM;
        v.aq=(mb_aq_t){0};
        mb_aq_clock_t c={0};
        for(unsigned frame=0;frame<24;frame++){
            if(frame==4 || frame==15)mb_aq_action(&v,ACT_AQ_FEED,240,428);
            if(frame==9 && !optical)mb_aq_action(&v,ACT_AQ_RIPPLE,200,193);
            mb_aq_tick(&c,&v,100000+100000*frame,false);
            redraw();
            uint64_t sum=role_digest(0,0,480,480);
            if(frame && sum!=prev[optical])changed[optical]++;
            prev[optical]=sum;
            unsigned active=0,food=0;
            for(int j=0;j<MB_W*MB_H;j++){
                if(optical)assert(aq_prism_colour(pixels[j]));
                active+=pixels[j]!=0;food+=pixels[j]==AQ_PELLET_PRISM;
            }
            if(optical){
                assert(active>1000 && active<14000 && food<120);
                if(frame==0)assert(!food);
                if(frame==4)assert(food>=10);
                assert(!pixels[42*MB_W+79] && !pixels[427*MB_W+240] && !pixels[0]);
                for(int y=0;y<MB_H;y+=17)for(int x=0;x<MB_W;x+=17)assert(mb_hit(&v,x,y)==ACT_NONE);
            }
            char key[30];snprintf(key,sizeof key,"aq_%s_%u",optical?"black":"normal",frame);snapshot(key);
        }
        assert(changed[optical]>=21);
    }
    v.page=AQ_SETUP;redraw();snapshot("aq_setup");
    const int expected[4][2]={{101,204},{275,101},{378,275},{204,378}};
    v.page=AQ_PRISM;
    for(int rotate=0;rotate<4;rotate++)for(int mirror=0;mirror<=1;mirror++){
        v.pref=(mb_settings_t){.span=460,.rotation=rotate,.mirror=mirror,.brightness=1};
        int x=101,y=204;
        mb_aq_project(&x,&y,v.pref);
        int u=mirror?479-expected[rotate][0]:expected[rotate][0];
        assert(x==10+(2*u+1)*460/960 && y==10+(2*expected[rotate][1]+1)*460/960);
        redraw();
        for(int y0=0;y0<480;y0++)for(int x0=0;x0<480;x0++)
            if(x0<10 || y0<10 || x0>=470 || y0>=470)assert(!pixels[y0*480+x0]);
        v.pref.dx=9;v.pref.dy=-9;x=101;y=204;mb_aq_project(&x,&y,v.pref);
        assert(x==19+(2*u+1)*460/960 && y==1+(2*expected[rotate][1]+1)*460/960);
    }
    puts("PASS actual RGB565 48 moving aquarium frames, 3 normal/2 black-profile static shape sources, black pixels outside fish/food, 4 rotations and both mirrors/shift");
}
