"""Bake an original halfmoon betta from curved fin rays and overlapping scales.
Run with Pillow. Store just occupied vertical spans for the firmware renderer.
"""
from math import sin, cos, pi, exp, hypot
from pathlib import Path
from random import Random
from PIL import Image, ImageDraw

S=3
W,H=298,204
im=Image.new("RGB",(W*S,H*S))
draw=ImageDraw.Draw(im)
rand=Random(44)
def rgb(c): return tuple(bytes.fromhex(c)) if isinstance(c,str) else c
def mix(a,b,f):
    f=min(1,max(0,f))
    return tuple(round(i+(j-i)*f) for i,j in zip(rgb(a),rgb(b)))
def points(p): return [(round(x*S),round(y*S)) for x,y in p]
def line(p,c,w=0.45): draw.line(points(p),rgb(c),max(1,round(w*S)),joint="curve")
def oval(x,y,rx,ry,c): draw.ellipse(points([(x-rx,y-ry),(x+rx,y+ry)]),rgb(c))
def curve(p,t):
    a,b,c,d=p
    s=1-t
    return s**3*a+3*s*s*t*b+3*s*t*t*c+t**3*d
def spline(pts,t):
    q=max(0,min(0.999999,t))*(len(pts)-1)
    i=int(q);u=q-i
    def v(j):return pts[min(len(pts)-1,max(0,j))]
    return tuple(b+.5*u*(c-a+u*(2*a-5*b+4*c-d+u*(3*(b-c)+d-a))) for a,b,c,d in zip(v(i-1),v(i),v(i+1),v(i+2)))

# Each ray grows out of a narrow root and curls through a pair of guide curves.
def veil(root,outer,bend,palette,folds,phase):
    def ray(t):
        x,y=spline(root,t);u,v=spline(outer,t)
        ripple=2.7*sin(51*t+phase)+1.4*sin(99*t)+.8*sin(196*t)
        u+=ripple*(u-x)/110;v+=ripple*(v-y)/80
        ax,ay,bx,by=bend
        wave=sin(13*t+phase)
        xx=x,x+.32*(u-x)+ax,u*.73+x*.27+bx+wave*6,u
        yy=y,y+.32*(v-y)+ay,v*.73+y*.27+by+wave*5,v
        return [(curve(xx,i/56),curve(yy,i/56)) for i in range(57)]
    prev=ray(0)
    n=folds*22
    for j in range(1,n+1):
        t=j/n
        p=ray(t)
        strand=rand.uniform(-.05,.05)
        for i in range(56):
            r=i/56
            a=2*pi*(t*folds+.36*sin(t*16+phase)+.22*sin(6*r+12*t))
            k=.45+.24*sin(a)+.13*cos(a*2+.7)+.13*sin(a*.48+1)+strand
            glow=exp(-((r-.65-.15*sin(11*t+phase))/.19)**2)
            base=mix(palette[0],palette[1],k*.87+glow*.14)
            base=mix(base,palette[2],(.15+.82*r**2)*(.6+.4*sin(10*t+phase)))
            c=mix(base,palette[3],max(0,k-.66)*1.7+glow*.1+.6*r**36)
            draw.polygon(points([prev[i],p[i],p[i+1],prev[i+1]]),c)
        prev=p
    for i in range(folds*4):
        t=(i+.36+rand.random()*.35)/(folds*4)
        p=ray(t)
        line(p[3:54],mix(palette[0],palette[3],rand.uniform(.24,.7)),.28)
        if i%3==1:
            line(p[31:]+[(p[-1][0]-2,p[-1][1]+1)],palette[3],.32)
    for i in range(145):
        p=ray(rand.random())[rand.randrange(23,56)]
        oval(*p,.24,.24,mix(palette[2],palette[3],rand.random()))

blue=("101444","299aba","ae8bc9","c2fff9")
rose=("241948","9470b4","f49e9f","ffead3")
veil([(220,89),(193,78),(153,97)],[(219,78),(194,50),(157,31),(114,34),(91,22),(110,57),(141,91)],(4,-15,17,12),blue,11,.4)
veil([(235,109),(194,120),(144,105)],[(217,140),(190,159),(158,161),(123,183),(83,171),(60,184),(91,142),(136,103)],(-5,17,15,-11),rose,13,2)
veil([(149,97),(142,106),(146,114)],[(132,68),(102,24),(67,9),(37,34),(13,52),(20,88),(6,117),(21,149),(57,161),(83,183),(110,175),(138,129)],(-19,5,12,-7),blue,19,1)
veil([(235,112),(227,118)],[(227,127),(209,159),(169,193),(186,166),(194,136)],(4,18,10,0),rose,4,1)
veil([(246,109),(237,117)],[(238,125),(226,151),(206,186),(205,163),(211,133)],(5,16,4,-4),blue,4,1)

# Dorsal highlights, curved belly, and scale rows along the lateral line.
outline=[(132,99,110),(157,93,114),(187,81,117),(213,74,122),(238,73,124),(260,77,117),(278,84,106),(289,89,97),(294,88,92)]
def bounds(x):
    for a,b in zip(outline,outline[1:]):
        if a[0]<=x<=b[0]:
            f=(x-a[0])/(b[0]-a[0])
            return a[1]+f*(b[1]-a[1]),a[2]+f*(b[2]-a[2])
for u in range(132*S,294*S):
    x=u/S
    top,bot=bounds(x)
    for v in range(round(top*S),round(bot*S)+1):
        f=(v/S-top)/(bot-top)
        light=exp(-((f-.26)/.3)**2)
        c=mix("161c3e","4cc6cc",light*.84)
        c=mix(c,"a9ede0",.8*exp(-((f-.06)/.05)**2))
        c=mix(c,"e9b9bf",max(0,f-.77)*2.9)
        c=mix(c,"252449",.7*exp(-((x-268)/19)**2))
        im.putpixel((u,v),c)
for i in range(22):
    x=140+i*5.1
    top,bot=bounds(x)
    count=round((bot-top)/5)
    for j in range(count):
        f=(j+.48)/count
        y=top+(bot-top)*f
        u=x+2.4*(j%2)
        k=exp(-((f-.31)/.34)**2)
        c=mix("1b2249","278eab",k*rand.uniform(.52,1))
        oval(u,y,3.6,2.42,c)
        rim=mix("414879","9ef9ee",k*rand.uniform(.4,1))
        line([(u-2,y-1.7),(u-3.4,y),(u-2,y+1.6),(u,y+2)],rim,.72)
        if rand.random()<.31:oval(u-2,y-.8,.6,.6,"e6ffef")
for i in range(9):
    line([(254+i*.55,82),(246+i*.55,94),(247+i*.55,108),(256+i*.55,115)],mix("213656","83deda",i/10),.75)
veil([(247,99),(246,108)],[(213,99),(206,108),(201,124),(212,130),(228,128),(241,116)],(-7,2,1,-4),blue,5,3)
for i in range(90):
    x=rand.uniform(255,285);a,b=bounds(x)
    oval(x,rand.uniform(a+1,b-1),.55,.46,mix("2c4166","95ebd9",rand.random()))
line([(270,82),(282,86),(293,88)],"d4f7e5",1.1)
line([(293,90),(286,95),(281,95)],"12162f",1.5)
line([(290,96),(278,105),(267,109)],"ffcfbd",.85)
oval(271,91,7.1,7.1,"161530")
oval(271,91,6.2,6.2,"f3d299")
oval(271,90,5.9,5.4,"4c8d97")
oval(272,91,4.9,5,"060c20")
oval(273,88,1.55,1.55,"ffffff")
oval(269,94,.7,.7,"7efefd")

art=im.resize((W,H),Image.Resampling.LANCZOS)
data=[];cols=[]
for x in range(W):
    col=[]
    for y in range(H):
        r,g,b=art.getpixel((x,y))
        col.append((r>>3)<<11|(g>>2)<<5|(b>>3) if max(r,g,b)>16 else 0)
    occupied=[i for i,c in enumerate(col) if c]
    lo,hi=(occupied[0],occupied[-1]+1) if occupied else (0,0)
    cols.append((len(data),lo,hi));data+=col[lo:hi]
assert len(data)<65536
out=Path(__file__).resolve().parents[1]/"main/betta_art.inc"
with out.open("w",encoding="ascii") as f:
    f.write("/* Generated by tools/betta.py */\n")
    f.write("static const struct {uint16_t offset;uint8_t lo,hi;} silk_cols[]={\n")
    for c in cols:f.write("{%d,%d,%d},\n"%c)
    f.write("};\nstatic const uint16_t silk_tex[]={\n")
    for i in range(0,len(data),16):f.write(",".join(map(str,data[i:i+16]))+",\n")
    f.write("};\n")
print(len(data)*2+4*W,"bytes")
