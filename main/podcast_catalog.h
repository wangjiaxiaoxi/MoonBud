#pragma once
enum { POD_GROUPS=6, POD_ALBUMS=21 };
static inline unsigned pod_start(unsigned group)
{
    static const unsigned char starts[]={0,3,7,10,13,17,21};
    return group<POD_GROUPS?starts[group]:POD_ALBUMS;
}
static inline unsigned pod_group(unsigned album)
{
    unsigned i=0;
    while(i+1<POD_GROUPS && album>=pod_start(i+1))i++;
    return i;
}
static inline const char *pod_feed(unsigned album)
{
    static const char *const feeds[]={
        "46699863","57740134","260744",
        "93461690","60789081","280759","272588",
        "47604204","4542000","5489974",
        "130517912","381415","37462105",
        "77723820","108647406","44417045","57241145",
        "6476660","49334115","5625848","49423207"
    };
    _Static_assert(sizeof feeds/sizeof *feeds==POD_ALBUMS,"podcast catalog");
    return album<POD_ALBUMS?feeds[album]:NULL;
}
