#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "podcast_catalog.h"
enum { XM_SLOTS=4, XM_TOTAL=POD_ALBUMS+XM_SLOTS, XM_NAME=40 };
typedef struct { char id[12],name[XM_NAME]; } xm_album_t;
typedef struct {
    xm_album_t items[XM_SLOTS],pending;
    enum { XM_HOME, XM_MINE, XM_SCAN, XM_CONFIRM, XM_REMOVE, XM_ERROR } mode;
    unsigned slot,seconds,group;
} xm_view_t;
static inline bool xm_id(const char *s)
{
    size_t n=strspn(s,"0123456789");
    return n && n<=11 && *s!='0' && !s[n];
}
/* Only the numeric album ID can enter the fixed HTTPS feed URL. */
static inline bool xm_parse(char *body,xm_album_t *album)
{
    char *title=strchr(body,'\n');
    if(!title)return false;
    *title++=0;
    if(!xm_id(body) || !*title || strlen(title)>=XM_NAME)return false;
    for(unsigned char *p=(unsigned char *)title;*p;p++)if(*p<32 || *p==127)return false;
    *album=(xm_album_t){0};
    strcpy(album->id,body);strcpy(album->name,title);
    return true;
}
static inline unsigned xm_slot(const xm_view_t *v,const char *id)
{
    unsigned empty=XM_SLOTS;
    for(unsigned i=0;i<XM_SLOTS;i++){
        if(!strcmp(v->items[i].id,id))return i;
        if(empty==XM_SLOTS && !v->items[i].id[0])empty=i;
    }
    return empty;
}
#ifdef ESP_PLATFORM
bool xm_read(unsigned slot,xm_album_t *a);
bool xm_write(unsigned slot,const xm_album_t *a);
bool xm_open(char link[96]);
void xm_close(void);
int xm_poll(xm_album_t *pending,unsigned *seconds);
#endif
