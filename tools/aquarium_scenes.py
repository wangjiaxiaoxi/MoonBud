"""Original miniature aquarium sets. Pillow rasterizes the geometry at build time."""
from PIL import Image,ImageDraw
from random import Random
from math import sin,cos,pi
from pathlib import Path
rng=Random(723)
def C(s):return "#"+s
def disc(x,y,r,c,h=None):
    h=r if h is None else h
    d.ellipse((x-r,y-h,x+r,y+h),C(c))
def rect(a,b,c,e,col):d.rectangle((a,b,c,e),C(col))
def path(p,col,w=1):d.line(p,C(col),w,joint="curve")
def poly(p,col):d.polygon(p,C(col))
def sky(stops):
    for (y,a),(end,b) in zip(stops,stops[1:]):
        for i in range(y,end):
            d.line((0,i,449,i),tuple(round(m+(n-m)*(i-y)/(end-y)) for m,n in zip(bytes.fromhex(a),bytes.fromhex(b))))
def reef():
    sky([(0,"208995"),(116,"136582"),(226,"0b355e"),(310,"0b1433")])
    for x in range(-40,530,70):
        for i in range(3):
            path([(x+j,10+i*6+6*sin(x+j*.07)) for j in range(73)],"46abae",2)
    for x in range(0,500,25):
        h=rng.randrange(25,106)
        disc(x,246,28,"154867",h)
    for i in range(3):
        poly([(0,310)]+[(x,215+i*31+9*sin(x*.028+i*3)) for x in range(0,461,5)]+[(450,310)],["116078","184463","192744"][i])
    # Lantern houses with shell roofs and brass portholes.
    for x,y,r in [(136,223,23),(316,220,19),(385,241,39),(58,249,45)]:
        disc(x,y,r+9,"102b4b",7)
        d.rounded_rectangle((x-r,y-2*r,x+r,y),r//2,C("235278"),C("0e314f"),3)
        for j in range(-4,5):
            a=j*.32-1.57
            p=x+1.14*r*cos(a);q=y-1.24*r+r*sin(a)
            path([(x,y-1.22*r),(p,q)],"673e69",int(.48*r))
            color=["ee886d","faac76","e37679"][j%3]
            disc(p,q,r*.22,color)
            poly([(p-.17*r,q),(p+.17*r,q),(x,y-1.25*r)],color)
            path([(p,q),(x,y-1.25*r)],"ffd399",2)
        disc(x,y-r*1.24,r*.34,"80475e")
        disc(x,y-r*1.24,r*.26,"ffe4a1")
        disc(x,y-r*.32,r*.28,"10294d")
        rect(x-r*.28,y-r*.32,x+r*.28,y,"10294d")
        for side in (-1,1):
            disc(x+side*r*.62,y-r*.73,r*.16,"e98c68")
            disc(x+side*r*.62,y-r*.73,r*.11,"fff5ad")
    for i in range(130):
        x=rng.randrange(450);y=rng.randrange(254,308)
        disc(x,y,rng.randint(1,5),rng.choice(["26385c","315074","358092"]),2)
    def branch(x,y,a,h,n,col):
        u=x+h*cos(a);v=y-h*sin(a)
        path([(x,y),(u,v)],col,n*2)
        disc(u,v,n,col)
        if n>1:
            for side in (-1,1):branch(u,v,a+side*rng.uniform(.25,.83),h*.7,n-1,col)
        else:disc(u,v,2,"ffc092")
    for x,y,h,col in [(8,288,35,"2aa6a1"),(436,302,39,"277789"),(80,319,24,"cc617a"),(374,318,22,"ec8b79"),(26,320,19,"ed967e")]:
        branch(x,y,pi/2,h,5,col)
    for x,y in [(163,274),(282,296),(331,257)]:
        poly([(x+cos(n*.628)*[11,5][n%2],y+sin(n*.628)*[11,5][n%2]) for n in range(10)],"ffac85")
        disc(x,y,2,"fce3a8")
def summer():
    sky([(0,"424682"),(85,"ae7397"),(165,"ffb186"),(199,"ffcc90"),(310,"522f57")])
    disc(331,111,38,"ffdc9b")
    for x,y,w in [(35,74,69),(130,38,75),(325,134,94),(393,67,57),(219,95,45)]:
        disc(x,y,w,"f8b59b",2)
        for j in range(6):disc(x+rng.randint(-w,w),y-rng.randint(2,8),w//4,"efa492",2)
    for i,col in enumerate(["b47686","855b80","594876"]):
        poly([(0,263)]+[(x,158+i*24+14*sin(.03*x+i)+11*sin(.059*x+i*4)) for x in range(0,461,5)]+[(450,263)],col)
    poly([(215,223),(252,223),(382,310),(60,310)],"ae6980")
    for i in range(55):
        y=rng.randint(230,310);x=232+rng.randint(0,y-230)
        path([(x,y),(x+rng.randrange(2,24),y)],"ef9a85",2)
    def house(x,y,w,h):
        rect(x-w,y-h,x+w,y,"603f64")
        rect(x-w+4,y-h+5,x+w-4,y-6,"96556b")
        for i in range(-2,3):
            a=x+i*w*.35
            rect(a-w*.12,y-h+13,a+w*.12,y-12,"ffc285" if i%3 else "e88772")
            path([(a-w*.13,y-h//2),(a+w*.13,y-h//2)],"894e66",2)
        poly([(x-w-10,y-h+5),(x-w*.6,y-h-w*.43),(x+w*.6,y-h-w*.43),(x+w+10,y-h+5)],"302e53")
        path([(x-w-10,y-h+6),(x+w+10,y-h+6)],"201d42",5)
        path([(x-w*.66,y-h-w*.43),(x+w*.66,y-h-w*.43)],"feb386",2)
    for side in (-1,1):
        for offset,w,h in [(53,23,27),(109,38,46),(190,57,68)]:
            house(230+side*offset,218+offset//3,w,h)
    for x,y in [(64,90),(395,123),(120,139)]:
        rect(x-3,y,x+3,275,"28243f")
        for h in [10,27]:
            rect(x-18,y+h,x+18,y+h+3,"242843")
    for y in [97,110,125]:
        path([(x,y+(x-64)*.098+33*sin((x-64)*pi/331)) for x in range(450)],"392948",2)
    for x in [0,449]:
        for i in range(80):
            a=x+rng.randint(-95,95);b=301-rng.randint(0,32)-abs(a-x)//4
            disc(a,b,rng.randint(9,24),rng.choice(["282544","41294b","312341"]))
        for i in range(28):
            a=x+rng.randint(-100,100);b=rng.randint(260,308)
            for j in range(5):disc(a+4*cos(j*1.257),b+4*sin(j*1.257),3,"e88294")
            disc(a,b,2,"ffe19e")
    for x in [27,423]:
        path([(x,0),(x,60)],"271f40",3)
        disc(x,76,15,"ff8161",22)
        for i in range(-2,3):path([(x-13,76+i*6),(x+13,76+i*6)],"ffb979",2)
        rect(x-6,97,x+6,101,"472947")
def arr(f,typ,name,items):
    f.write(f"static const {typ} {name}[]={{\n")
    for i in range(0,len(items),24):f.write(",".join(map(str,items[i:i+24]))+",\n")
    f.write("};\n")
with (Path(__file__).resolve().parents[1]/"main/water_art.inc").open("w",encoding="ascii") as f:
    f.write("/* Generated by tools/aquarium_scenes.py */\n")
    for name,fn in [("reef",reef),("summer",summer)]:
        im=Image.new("RGB",(450,310))
        d=ImageDraw.Draw(im)
        fn()
        tile=im.resize((225,155),Image.Resampling.LANCZOS).quantize(256)
        colors=tile.getpalette()
        arr(f,"uint16_t",name+"_colors",[(r>>3)<<11|(g>>2)<<5|(b>>3) for r,g,b in zip(*[iter(colors)]*3)])
        arr(f,"uint8_t",name+"_art",list(tile.tobytes()))
