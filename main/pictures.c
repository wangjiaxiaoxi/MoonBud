#include "pictures.h"
#include "glyphs.h"
#include <stddef.h>

struct op { uint8_t tag,color,a,b,c,d,e,f; };
#include "picture_data.inc"
_Static_assert(sizeof(struct op)==8 && sizeof starts/sizeof *starts==MB_DECK+1,
               "check drawing data and lesson count");

typedef struct {uint16_t *dst; unsigned stride; uint16_t paint;} tile;
static int small(int a,int b){return a<b?a:b;}
static int big(int a,int b){return a>b?a:b;}
static int magnitude(int a){return a>=0?a:-a;}
static void span(tile *t,int x,int u,int y)
{
    if((unsigned)y>=MB_PIC) return;
    uint16_t *row=t->dst+t->stride*y;
    for(int i=big(x,0),end=small(u,MB_PIC-1);i<=end;i++) row[i]=t->paint;
}
static void ellipse(tile *t,int x,int y,int rx,int ry)
{
    int a=rx*rx,b=ry*ry,k=rx;
    for(int j=0;j<=ry;j++){
        while(k>0 && k*k*b+j*j*a>a*b)--k;
        span(t,x-k,x+k,y+j);
        if(j)span(t,x-k,x+k,y-j);
    }
}
static void rounded(tile *t,int x,int y,int u,int v,int r)
{
    for(int j=y;j<=v;j++){
        int dy=r-small(j-y,v-j),k=0;
        if(dy>0)while(k<r && (r-k)*(r-k)+dy*dy>r*r) ++k;
        span(t,x+k,u-k,j);
    }
}
static void line(tile *t,int x,int y,int u,int v,int r)
{
    int dx=u-x,dy=v-y,n=big(magnitude(dx),magnitude(dy));
    if(!n){ellipse(t,x,y,r,r);return;}
    for(int i=0;i<=n;i++){
        ellipse(t,(x*n+dx*i+n/2)/n,(y*n+dy*i+n/2)/n,r,r);
    }
}
static int cross(int x,int y,int a,int b,int u,int v)
{
    return (x-u)*(b-v)-(y-v)*(a-u);
}
static void triangle(tile *t,int x,int y,int u,int v,int a,int b)
{
    int left=small(x,small(u,a)),right=big(x,big(u,a));
    for(int j=small(y,small(v,b));j<=big(y,big(v,b));j++) {
        int from=-1,to=-1;
        for(int i=left;i<=right;i++){
            int p=cross(i,j,x,y,u,v),q=cross(i,j,u,v,a,b),r=cross(i,j,a,b,x,y);
            if((p>=0 && q>=0 && r>=0)||(p<=0 && q<=0 && r<=0)){
                if(from<0)from=i;
                to=i;
            }else if(from>=0)break;
        }
        if(from>=0)span(t,from,to,j);
    }
}
bool mb_picture(uint16_t *dst,unsigned stride,unsigned card)
{
    if(!dst || stride<MB_PIC || card>=MB_DECK)return false;
    tile t={dst,stride,0};
    for(unsigned i=starts[card];i<starts[card+1];i++){
        const struct op *o=commands+i;
        t.paint=palette[o->color];
        switch(o->tag){
            case 0:ellipse(&t,o->a,o->b,o->c,o->d);break;
            case 1:rounded(&t,o->a,o->b,o->c,o->d,o->e);break;
            case 2:triangle(&t,o->a,o->b,o->c,o->d,o->e,o->f);break;
            case 3:line(&t,o->a,o->b,o->c,o->d,o->e);break;
            default:return false;
        }
    }
    return true;
}
