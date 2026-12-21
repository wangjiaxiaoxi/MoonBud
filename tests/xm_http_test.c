/* Exercise the same bounded request loop used by the board with split packets. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <stdio.h>
#define strncasecmp _strnicmp
struct timeval {int tv_sec;};
#define setsockopt(fd,l,opt,t,size) ((void)tv)
static const char phone[]="fixture-page";
static const char *input;
static char output[512];
static int64_t clock_us;
static int64_t esp_timer_get_time(void){return clock_us;}
static int recv(int fd,char *buf,size_t n,int flags)
{
    (void)fd;(void)flags;
    size_t len=strlen(input);if(len>7)len=7;
    assert(len<=n);memcpy(buf,input,len);input+=len;return (int)len;
}
static int send(int fd,const char *buf,size_t n,int flags)
{
    (void)fd;(void)flags;
    if(n>5)n=5;
    assert(strlen(output)+n<sizeof output);
    strncat(output,buf,n);return (int)n;
}
#include "../main/xm_library.c"
static void request(const char *s){input=s;output[0]=0;serve(0);}
int main(void)
{
    strcpy(route,"/fixture");expiry=100;state=WAITING;
    request("GET /fixture HTTP/1.1\r\nHost: local\r\n\r\n");
    assert(strstr(output,"200 OK") && strstr(output,phone));
    request("GET /other HTTP/1.1\r\n\r\n");assert(!*output);
    request("POST /fixture HTTP/1.1\r\nContent-Length: 4\r\n\r\n1\nX");
    assert(state==WAITING && !*output);
    const char *post="POST /fixture HTTP/1.1\r\nHost: local\r\ncontent-length: 7\r\n\r\n123\nabc";
    clock_us=101;request(post);assert(!*output && state==WAITING);
    clock_us=0;request(post);
    assert(state==RECEIVED && strstr(output,"204") && !strcmp(inbox.id,"123") && !strcmp(inbox.name,"abc"));
    request(post);assert(!*output);
    puts("PASS phone form GET, segmented POST, timeout, cancellation and single use");
}
