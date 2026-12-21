/* Optional public-source smoke test. Pipe a bounded prefix to stdin.
 * Outputs counts only. Never persists episode names, URLs, or audio. */
#include "media_catalog.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
static unsigned char bytes[256*1024+1];
int main(int argc,char **argv)
{
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    size_t n=fread(bytes,1,sizeof(bytes)-1,stdin);
    if(argc!=2 || !n)return 2;
    if(!strcmp(argv[1],"rss")){
        mb_episode_t rows[NE_ROWS]={0};
        unsigned count=rss_items((char *)bytes,rows);
        unsigned valid=0;
        for(unsigned i=0;i<count;i++)
            if(rows[i].duration && rows[i].name[0] && podcast_url(rows[i].url) && !strstr(rows[i].url,"&amp;"))valid++;
        printf("items=%u valid=%u",count,valid);
        return count && valid==count?0:1;
    }
    if(!strcmp(argv[1],"songs")){
        ne_track_t songs[NE_MAX];
        cJSON *doc=cJSON_Parse((char *)bytes);
        size_t total=ne_tracks(doc,songs);
        cJSON_Delete(doc);
        printf("tracks=%u",(unsigned)total);
        return total?0:1;
    }
    for(size_t i=0;i+4<n;i++){
        size_t f=ne_mp3_frame(bytes+i,n-i);
        if(f && i+f<n && ne_mp3_frame(bytes+i+f,n-i-f)){
            printf("mp3_start=%u",(unsigned)i);return 0;
        }
    }
    return 1;
}
