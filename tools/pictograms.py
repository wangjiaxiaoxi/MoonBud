"""MoonBud's original offline picture vocabulary.

Each recipe composes vector primitives, NOT raster files, fonts, emoji or
external content. The output is a C draw list for the tiny RGB565 renderer.
The only input is the lesson catalog. Run with a plain Python 3 interpreter.
"""
from pathlib import Path
from math import cos, sin, pi
import json

root=Path(__file__).resolve().parents[1]
catalog=json.loads((root/'components/voice_learning/assets/lessons.json').read_text(encoding='utf8'))
cards=[c['glyph'] for c in catalog['cards']]
ops={}
colors='1C325A 0F2141 FFF8E8 FF9A4C FF505D FFD059 5DDA76 289F66 BDEB78 73EAD8 82D3FF 398FE9 345383 FFA2BB EB7186 B585F6 764EC1 FFE0AE E99860 975839 563638 13131F 89A4C7 C7E6FA FFFFFF FFC494 FFF1A8 32B7CE E0552A 101019'.split()
bg,ink,iv,orange,red,gold,green,pine,lime,mint,sky,sea,navy,pink,rose,purple,violet,cream,tan,brown,hair,black,slate,ice,white,skin,lemon,aqua,rust,jet=range(len(colors))

def start(g):
    global dst,name
    assert g in cards and g not in ops,g
    name=g
    dst=ops[g]=[]
def append(tag,c,*params):
    args=tuple(round(i) for i in params)
    assert 0<=c<len(colors) and min(args)>=0 and max(args)<=159,(name,tag,args)
    dst.append((tag,c,*args,*([0]*(6-len(args)))))
def E(c,x,y,rx,ry=None):
    if ry is None:ry=rx
    assert min(x-rx,y-ry)>=0 and max(x+rx,y+ry)<160 and min(rx,ry)>=1,(name,x,y,rx,ry)
    append(0,c,x,y,rx,ry)
def R(c,x,y,x2,y2,r=0):
    assert min(x2-x,y2-y)>=2*r,(name,x,y,x2,y2,r)
    append(1,c,x,y,x2,y2,r)
def T(c,*pts):
    assert len(pts)==6
    append(2,c,*pts)
def L(c,r,*coords):
    assert len(coords)%2==0 and len(coords)>=4
    assert min(coords)>=r and max(coords)<160-r,(name,r,coords)
    for i in range(0,len(coords)-2,2):
        append(3,c,*coords[i:i+4],r)
def Q(c,r,x,y,a,b,u,v,n=8):
    points=[]
    for i in range(n+1):
        t=i/n;s=1-t
        points.extend((s*s*x+2*s*t*a+t*t*u,s*s*y+2*s*t*b+t*t*v))
    L(c,r,*points)
def polar(x,y,r,i,n):
    return (x+r*sin(2*pi*i/n),y-r*cos(2*pi*i/n))
def star(c,x,y,r,n=5):
    pts=[polar(x,y,r if i%2==0 else .48*r,i,2*n) for i in range(2*n)]
    for i,p in enumerate(pts): T(c,x,y,*p,*pts[(i+1)%len(pts)])
def eye(x,y,r=5):
    E(ink,x,y,r,r+1)
    if r>=4:E(white,x-1,y-2,2)
def face(x=80,y=80,gap=19):
    for s in (-1,1):
        eye(x+s*gap,y)
        E(rose,x+s*(gap+7),y+10,6,3)
    Q(ink,2,x-7,y+7,x,y+16,x+7,y+7,4)
def cloud(x=80,y=78,w=1,col=iv):
    E(col,x-32*w,y,23*w,20*w)
    E(col,x-8*w,y-12*w,27*w)
    E(col,x+16*w,y-7*w,24*w)
    E(col,x+36*w,y+1*w,20*w,19*w)
    R(col,x-32*w,y-4*w,x+36*w,y+20*w)
def drop(c,x,y,r):
    T(c,x-r,y,x,y-2*r,x+r,y)
    E(c,x,y,r,r)
def sprout(x,y,side=1,c=green):
    E(c,x+side*10,y-7,12,7)
    T(c,x+side*18,y-11,x+side*27,y-16,x+side*19,y-4)
def waves(y,c=mint):
    for x in range(18,138,30):
        Q(c,3,x,y,x+15,y+14,x+30,y,6)
def apple(x,y,r,col=red):
    L(hair,3,x,y-r+4,x-2,y-r-13)
    sprout(x,y-r-1,1,green)
    E(col,x-r*.35,y,r*.72,r*.9)
    E(col,x+r*.35,y,r*.72,r*.9)
    E(pink,x-r*.65,y-r*.4,r*.13,r*.2)
def snowflake(x,y,r):
    for i in range(6):
        u,v=polar(x,y,r,i,6)
        L(ice,3,x,y,u,v)
        for j in [-1,1]:
            a,b=polar(x,y,r*.53,i,6)
            L(ice,2,a,b,*polar(a,b,r*.35,i+j,6))
def zigzag(x,y):
    T(gold,x-9,y,x+12,y,x-25,y+38)
    T(gold,x+12,y,x+2,y+38,x-25,y+38)
    T(gold,x-6,y+29,x+23,y+29,x-11,y+68)

# Weather and the sky
start('月')
E(gold,74,78,55);E(bg,97,55,48)
star(lemon,112,46,22);star(mint,133,95,10,4);E(iv,36,25,3)
start('日')
for i in range(12):L(gold,4,*polar(80,80,51,i,12),*polar(80,80,64,i,12))
E(orange,80,80,43);E(gold,80,77,40);face(80,76,17)
start('星')
star(orange,80,85,65);star(gold,80,80,65);face(80,80,16)
star(iv,25,35,9,4);star(mint,138,110,10,4)
start('云')
cloud(80,90,1.13,ice);cloud(78,84,1.09,iv);face(80,84,19)
start('雨')
cloud(80,57,1,ice)
for i in range(4):
    x=40+27*i;y=92+(i%2)*13
    L(sky,4,x,y,x-7,y+14);E(sea,x-13,y+28,4)
start('风')
Q(ice,4,90,39,109,16,121,40);Q(ice,4,121,40,127,59,105,59)
L(ice,4,105,59,28,59)
L(mint,4,17,81,126,81);Q(mint,4,126,81,149,80,136,61)
L(sky,4,36,102,93,102);Q(sky,4,93,102,115,106,102,125)
Q(sky,4,102,125,89,140,75,122);sprout(40,137,-1,lime)
start('天')
R(sea,16,20,143,139,22);R(sky,16,39,143,139,21)
E(gold,109,52,20);cloud(55,73,.62);cloud(109,106,.49,iv)
start('雪')
snowflake(79,81,54);E(white,79,81,6)
for x,y in [(31,33),(131,45),(28,129),(123,128)]:E(white,x,y,4)
start('虹')
for i,c in enumerate((red,orange,gold,green,sky,sea,purple,bg)):E(c,80,94,64-i*7)
R(bg,12,94,148,148);R(bg,36,145,124,158);cloud(42,109,.48);cloud(118,109,.48)
start('雷')
cloud(80,55,1,slate);zigzag(80,69)
for s in (-1,1):
    L(ice,3,80+s*37,99,80+s*52,105);L(ice,3,80+s*32,116,80+s*41,127)
start('电')
R(ice,43,28,117,139,15);R(iv,64,16,96,33,5);R(pine,51,36,109,131,10);zigzag(81,49)
start('夜')
E(lemon,57,50,28);E(bg,69,39,25)
for x,y,r in [(108,27,7),(130,62,11),(91,67,6),(27,85,6)]:star(iv,x,y,r,4)
T(navy,10,134,46,89,103,134);T(ink,55,134,104,76,151,134)
R(ice,61,105,99,134);T(rose,53,106,80,86,107,106);R(gold,74,114,86,134)

# Fields, water and plants
start('山')
T(pine,8,130,51,52,108,130);T(mint,45,130,95,25,151,130)
T(ice,73,71,95,25,119,71);T(mint,73,71,87,61,101,71)
T(mint,91,71,106,61,119,71);E(gold,39,33,12)
start('水')
drop(sea,80,96,39);Q(ice,4,53,91,53,112,69,119)
drop(sky,128,54,11);drop(mint,32,54,9)
start('火')
E(rust,80,96,47,43);T(rust,33,96,40,46,68,74)
T(rust,45,87,79,14,117,82);T(rust,86,88,126,49,127,96)
E(orange,80,103,33);T(orange,50,92,82,51,109,95);drop(gold,81,119,17)
start('木')
R(brown,20,49,119,117,29);R(tan,26,55,118,111,23)
L(brown,3,32,75,81,75);L(brown,3,39,97,90,97)
E(brown,108,83,33,38);E(cream,108,83,28,33);E(tan,108,83,19,24)
E(cream,108,83,14,19);E(tan,108,83,6,9);sprout(52,47,-1)
start('田')
R(tan,19,19,141,141,13)
for i,c in enumerate((green,gold,lime,pine)):
    x,y=26+58*(i%2),26+58*(i//2);R(c,x,y,x+49,y+49,4)
    for j in range(3):L(iv if i==3 else pine if i==1 else lemon,2,x+10+14*j,y+10,x+10+14*j,y+39)
start('花')
L(green,5,80,63,80,137)
for s in (-1,1):
    E(green,80+s*20,117,20,10);T(green,80+s*37,112,80+s*45,105,80+s*35,123)
for i in range(6):E(pink,*polar(80,62,30,i,6),20)
E(gold,80,62,23);E(lemon,74,54,6)
start('草')
for x,y,u in [(59,119,17),(71,122,49),(87,126,96),(97,123,142)]:
    T(green if x%3 else lime,x-15,y,u,40 if x not in (59,97) else 70,x+15,y)
T(lime,63,117,66,31,86,124);E(pine,80,123,64,10)
for x in (30,116):E(gold,x,58,5)
start('树')
R(tan,68,78,92,137,4);L(tan,5,79,112,52,86);L(tan,5,81,114,111,83)
E(pine,80,57,40);E(green,49,74,31);E(green,108,70,32);E(lime,78,48,30)
E(red,48,79,7);E(red,106,56,7);E(red,86,41,6)
start('叶')
E(green,82,78,47,43);T(green,69,36,136,20,128,86)
T(green,37,64,33,127,93,120);L(pine,4,24,138,114,44)
for i in range(3):
    a=52+i*15;b=109-16*i;L(pine,2,a,b,a-4,b-20);L(pine,2,a,b,a+21,b+4)
start('竹')
for x,col in [(55,green),(95,lime)]:
    for i in range(3):
        y=25+i*38+(0 if x==55 else 6);R(col,x,y,x+19,y+34,4);R(pine,x-2,y+29,x+21,y+33,2)
sprout(50,53,-1);sprout(113,82);sprout(113,43)
start('河')
R(green,19,19,141,141,22)
Q(sky,12,82,31,38,58,86,75);Q(sky,16,86,75,127,103,73,125)
Q(ice,2,84,70,113,83,95,103);E(iv,58,114,8,5);E(iv,44,106,5,4)
start('海')
E(gold,104,60,27);R(sea,15,78,145,131,9)
for i in range(3):waves(77+18*i,iv if i==0 else sky)
cloud(43,48,.43)


# Animals: grounded silhouettes, not platform emoji.
def ears(c,inside,dx=40,y=51,r=19):
    for s in (-1,1):
        E(c,80+s*dx,y,r)
        E(inside,80+s*dx,y,r-7)
def point_ears(c,inside=pink):
    for s in (-1,1):
        T(c,80+s*49,77,80+s*47,23,80+s*7,55)
        T(inside,80+s*41,60,80+s*40,36,80+s*20,56)
def muzzle(c,dy=104):
    E(c,80,dy,27,19);E(hair,80,dy-7,8,6)
    L(hair,2,80,dy-4,80,dy+2)
    for s in (-1,1):Q(hair,2,80,dy+1,80+s*6,dy+10,80+s*13,dy+2,4)
def snout(c,dy=105):
    E(c,80,dy,28,18)
    for s in (-1,1):E(hair,80+s*10,dy,4,6)
def eyes(x=80,y=84,gap=22,r=5):
    for s in (-1,1):eye(x+s*gap,y,r)
def tusk(x,s):
    T(iv,x,103,x+s*15,126,x+s*10,95)

start('鱼')
T(orange,97,84,143,48,143,120);T(orange,58,55,92,26,103,66)
E(gold,68,84,50,36);E(orange,86,91,16,10)
eye(44,76,7);Q(ink,2,29,93,37,100,46,93)
for x,y,r in [(19,56,6),(33,36,8),(13,27,4)]:E(sky,x,y,r);E(bg,x,y,r-2)
start('鸟')
L(tan,4,24,128,135,128)
for x in [74,92]:L(orange,3,x,108,x,125,x+5,125)
T(sea,65,98,16,66,25,101);E(sky,77,86,42,34);E(sky,99,60,30)
T(gold,125,56,148,65,125,72);E(ice,90,95,23,22)
E(sea,63,87,24,14);eye(107,55)
start('猫')
point_ears(orange);E(orange,80,85,56,46)
for x in (65,80,95):T(brown,x-5,43,x+5,43,x,60 if x!=80 else 66)
eyes(80,80);muzzle(iv,103)
for s in (-1,1):
    for j in (0,1):L(iv,2,80+s*36,93+10*j,80+s*65,87+22*j)
start('兔')
for s in (-1,1):
    E(iv,80+s*23,49,16,40);E(pink,80+s*23,46,9,28)
E(iv,80,96,52,42);eyes(80,89)
for x in (51,109):E(pink,x,101,9,5)
R(white,74,111,86,124,2);L(slate,1,80,116,80,124)
muzzle(iv,108);E(rose,80,101,7,5)
start('狗')
E(cream,80,82,50,47)
for s in (-1,1):E(brown,80+s*46,69,19,36)
E(tan,61,76,14,19);eyes(80,77,18)
E(rose,80,120,10,15);L(red,1,80,122,80,129);muzzle(iv,102)
start('牛')
for s in (-1,1):
    T(gold,80+s*25,47,80+s*48,14,80+s*42,58)
    E(ink,80+s*49,58,20,13);E(pink,80+s*49,61,12,7)
E(iv,80,82,46,49);E(ink,63,56,19,15);E(ink,98,67,22,19)
E(iv,101,75,10);eyes(80,77,20);snout(skin,109)
start('羊')
for i in range(12):E(iv,*polar(80,83,44,i,12),19)
for s in (-1,1):E(tan,80+s*45,78,18,12)
E(cream,80,87,36,41);eyes(80,85,18);muzzle(skin,108)
for i in range(3):E(iv,58+22*i,51,15)
start('马')
for s in (-1,1):E(tan,80+s*26,40,12,24);E(brown,80+s*26,40,6,15)
E(brown,117,80,17,43);E(tan,80,81,39,49)
E(hair,71,47,27,15);T(hair,79,43,105,39,87,72)
eyes(80,78,21);snout(cream,113)
start('鸡')
E(ice,80,96,51,41);R(bg,24,45,137,100)
L(gold,4,77,44,67,24);L(gold,4,77,43,84,24)
E(gold,80,76,43);eyes(80,65,17)
T(orange,68,76,92,76,80,87)
for x in (30,55,80,105):T(iv,x,104,x+12,91,x+25,104)
R(iv,34,103,126,111);R(ice,42,112,118,122)
start('鸭')
E(gold,73,97,54,29);T(gold,22,104,13,69,53,85)
E(gold,104,66,28);E(orange,133,74,16,7)
E(orange,68,94,23,12);eye(113,61);waves(126,sky)
start('猪')
point_ears(pink,rose);E(pink,80,84,55,48);eyes(80,79,22);snout(rose,103)
for x in (41,119):E(rose,x,95,7,4)
start('鼠')
Q(pink,3,106,115,152,134,142,84)
ears(slate,pink,35,53,28);E(slate,80,87,43,39);eyes(80,81,15)
E(pink,80,100,8,6);R(iv,74,107,86,119,2);L(slate,1,80,108,80,119)
for s in (-1,1):
    L(iv,1,80+s*20,96,80+s*52,90)
    L(iv,1,80+s*20,101,80+s*52,108)
start('虎')
ears(orange,hair);E(orange,80,85,56,48)
for s in (-1,1):
    for j in range(2):T(hair,80+s*54,71+j*21,80+s*34,79+j*16,80+s*54,85+j*21)
for i in range(3):L(hair,2,68-i*2,46+9*i,92+i*2,46+9*i)
L(hair,2,80,46,80,66);eyes(80,84);muzzle(iv,108)
start('象')
for s in (-1,1):
    E(slate,80+s*43,75,29,43);E(ice,80+s*44,75,20,34)
E(slate,80,77,39,43);eyes(80,76,19)
tusk(58,-1);tusk(102,1)
Q(slate,11,80,106,71,159,114,126)
L(navy,2,73,116,84,116);L(navy,2,73,126,84,125)
start('猴')
Q(tan,5,90,124,132,146,138,108);Q(tan,5,138,108,136,91,124,106)
ears(brown,cream,44,80,18);E(brown,80,77,49);T(brown,59,43,65,15,86,31)
E(cream,62,73,22,26);E(cream,98,73,22,26);E(cream,80,99,35,24)
face(80,82,20)
start('熊')
ears(brown,tan,38,49,21);E(brown,80,85,53,48);eyes(80,80);muzzle(cream,105)
start('鹿')
for s in (-1,1):
    L(tan,4,80+s*22,58,80+s*40,34,80+s*40,15)
    L(tan,4,80+s*40,34,80+s*55,23)
    E(tan,80+s*41,65,21,11)
    E(cream,80+s*40,66,15,5)
E(tan,80,92,41,46)
for x in [62,80,98]:E(iv,x,63 if x!=80 else 57,4)
eyes(80,86,20);muzzle(cream,113)
start('龟')
for x in (42,98):R(lime,x,103,x+17,131,7)
E(pine,71,87,53,39);E(green,71,81,47,34)
for x in (49,93):E(pine,x,83,13,17)
E(pine,71,61,13,10);E(lime,128,91,21,23);eye(135,85,4)
Q(ink,1,133,100,141,104,146,97)
start('蛇')
Q(green,9,25,128,121,143,105,102)
Q(green,9,105,102,98,83,64,92)
Q(green,9,64,92,30,104,52,55);E(lime,66,49,32,20);eye(79,44,5)
L(rose,2,96,52,113,52,123,47);L(rose,2,113,52,123,57)
for x,y in [(50,123),(79,130),(104,114),(82,91),(47,84)]:E(gold,x,y,4)
start('蛙')
E(pine,80,125,65,15);E(green,80,89,51,35)
for s in (-1,1):
    x=80+s*27;E(green,x,59,23);E(iv,x,59,16);eye(x,60,7)
Q(ink,3,57,92,80,116,103,92);E(pink,44,90,7,4);E(pink,116,90,7,4)
start('虫')
for s in (-1,1):
    for y in (64,89,114):L(ice,2,80+s*29,y,80+s*59,y+7)
    L(ice,2,80+s*13,41,80+s*26,19);E(ice,80+s*26,19,4)
E(ink,80,50,31,24);E(red,80,91,48,46);L(ink,3,80,46,80,137)
for s in (-1,1):
    for dx,dy in [(17,66),(30,91),(15,114)]:E(ink,80+s*dx,dy,8)
start('蝶')
for s in (-1,1):
    E(purple,80+s*31,112,22,23)
    E(pink,80+s*34,61,29,35);E(gold,80+s*36,60,15)
    E(mint,80+s*32,110,10);L(ice,2,80,62,80+s*16,33)
    E(ice,80+s*16,33,4)
E(hair,80,93,8,35);E(cream,80,62,12);eyes(80,60,5,2)
start('蜂')
E(ice,59,53,18,25);E(ice,92,52,19,23);T(ink,34,82,10,96,34,105)
E(gold,72,94,48,30)
for x in (47,70):R(ink,x,66 if x==70 else 70,x+10,121 if x==70 else 117,5)
E(gold,112,91,25);eye(123,84);Q(ink,2,115,99,123,106,130,98)
start('贝')
for i in range(7):
    x,y=polar(80,121,72,(i-3),18);E(pink,x,y,14,19)
    T(pink,80,130,x-13,y,x+13,y)
for i in range(7):L(rose,2,80,125,*polar(80,121,68,i-3,18))
R(cream,56,116,104,136,9);E(iv,80,117,14)


# Family, bodies, and quantities
def portrait(who):
    if who=='妈':
        R(hair,28,34,132,133,28)
        E(hair,102,31,19)
    for x in (33,127):E(skin,x,84,10,13)
    E(hair,80,63,51,40);E(skin,80,83,46,49)
    if who=='爸':
        E(hair,61,44,29,15);E(hair,97,42,26,17)
        for x in (60,100):
            E(ink,x,81,15);E(ice,x,81,12)
        L(ink,2,75,81,85,81)
    elif who=='妈':
        E(hair,47,51,19,27);E(hair,88,45,37,15)
        E(rose,119,51,10);E(gold,119,51,5)
    else:
        E(hair,80,47,41,14)
        Q(hair,4,80,37,64,12,91,14)
        T(hair,48,51,67,51,54,70);T(hair,67,54,84,54,77,67)
    face(80,81,20)
    for x in (62,98):E(rose,x,94,6,3)

start('人')
L(sky,9,80,96,55,133);L(sky,9,80,96,105,133)
L(skin,7,74,67,34,86);L(skin,7,86,67,125,46)
R(gold,60,57,100,103,11);E(hair,80,35,25);E(skin,80,40,21)
eye(73,39,2);eye(87,39,2);Q(hair,1,75,47,80,51,85,47)
start('口')
E(rose,80,81,59,41);E(hair,80,81,48,32)
R(iv,41,56,119,69,6);E(red,80,95,31,15);L(rose,2,80,84,80,93)
start('手')
L(skin,14,59,102,27,70);R(skin,46,67,122,122,25)
for x,y in [(54,36),(74,23),(94,28),(114,47)]:L(skin,8,x,76,x,y)
R(skin,62,102,105,138,9);R(mint,56,125,111,141,7);Q(tan,2,53,91,73,92,75,110)
start('目')
E(iv,80,83,62,38);E(sea,80,83,34);E(ink,80,83,22)
E(white,72,73,8);E(ice,89,92,4)
Q(navy,4,27,49,80,13,133,49)
start('耳')
E(skin,90,69,44,51);E(skin,77,111,26,29)
Q(brown,4,59,66,69,24,103,41)
Q(brown,4,103,41,126,55,104,79);Q(brown,4,104,79,89,87,87,105)
Q(tan,6,63,79,85,79,76,94)
for i in (0,1):Q(sky,3,36-i*12,51-i*9,13-i*11,79,36-i*12,106+i*9)
start('头');portrait('头')
start('足')
E(skin,79,77,40,26);E(skin,75,104,25,34)
for x,y,r in [(44,35,13),(71,29,10),(93,33,9),(110,45,7),(122,57,6)]:E(skin,x,y,r)
Q(tan,2,54,75,76,63,92,74)
start('牙')
E(iv,60,59,31,33);E(iv,100,59,31,33)
E(iv,60,89,22,44);E(iv,100,89,22,44)
R(iv,48,45,112,90);face(80,66,19);star(mint,129,30,14,4)
start('心')
for x in (53,107):E(red,x,63,33)
T(red,24,79,136,79,80,138);Q(pink,4,34,59,39,40,57,42)
start('爸');portrait('爸')
start('妈');portrait('妈')
start('家')
R(cream,32,71,128,137,5);R(brown,65,93,95,137,4);E(gold,88,116,3)
R(orange,107,40,122,75);T(red,11,77,80,18,149,77);E(lemon,80,57,10)
for x in (39,101):
    R(gold,x,92,x+20,114,2);L(orange,1,x+10,92,x+10,114);L(orange,1,x,103,x+20,103)

for n,g in enumerate('一二三四五六七八九十',1):
    start(g)
    # The count is the number of whole counters; group five as 3 + 2.
    lines=((1,),(2,),(3,),(2,2),(3,2),(3,3),(3,2,2),(3,2,3),(3,3,3),(3,2,3,2))[n-1]
    r=22 if n<3 else 17 if n<7 else 14 if n<10 else 12
    for row,count in enumerate(lines):
        for i in range(count):
            x=80+(i-(count-1)/2)*(2*r+10);y=80+(row-(len(lines)-1)/2)*(2*r+7)
            E(orange,x,y,r);E(gold,x,y-2,r-1);E(lemon,x-r*.3,y-r*.38,r*.21)
start('半')
E(navy,80,80,53);E(gold,80,80,50);R(bg,80,20,139,140)
for y in range(31,128,13):L(iv,2,80,y,80,y+5)
start('双')
for x in (33,96):
    R(sky,x,32,x+32,114,10);R(sky,x-15,88,x+32,122,16)
    R(ice,x-4,25,x+36,47,6);R(mint,x,56,x+32,64,1)
    E(iv,x-7,105,12,13)

# Compare and contrast: the bright object is the lesson subject.
for g in '大小':
    start(g)
    E(gold if g=='大' else slate,55,75,41)
    E(gold if g=='小' else slate,125,98,18)
    L(ice,2,13,121,147,121)
for g in '上下左右':
    start(g)
    def arrowpt(x,y):
        if g=='下':return x,160-y
        if g=='左':return y,x
        if g=='右':return 160-y,x
        return x,y
    L(mint,13,*arrowpt(80,63),*arrowpt(80,120))
    T(mint,*arrowpt(27,72),*arrowpt(80,19),*arrowpt(133,72))
    L(slate,3,*arrowpt(28,144),*arrowpt(132,144))
for g in '里外':
    start(g)
    R(tan,21,38,106,124,8);R(hair,29,46,98,116,6)
    x=64 if g=='里' else 132;E(gold,x,81,18);E(lemon,x-6,74,5)
for g in '高低':
    start(g)
    for x,n in [(28,4),(93,2)]:
        c=gold if (n==4)==(g=='高') else slate
        for i in range(n):R(c,x,108-i*28,x+40,132-i*28,4)
        if c==gold:star(iv,x+20,92-(n-1)*28,7,4)
    L(navy,3,14,140,146,140)
for g in '长短':
    start(g)
    for y,n in [(50,110),(106,52)]:
        col=gold if (n>60)==(g=='长') else slate
        L(col,6,25,y,25+n,y)
        for i in range(8,n,15):L(brown if col==gold else navy,1,22+i,y+4,28+i,y-4)
        for x in (25,25+n):E(col,x,y,9)

# Geometry and a consistent swatch for each colour
start('圆');E(mint,80,80,55);E(ice,80,80,46)
start('方');R(mint,29,29,131,131);R(ice,38,38,122,122)
start('角')
T(ice,80,25,22,125,138,125)
for x,y in ((80,25),(22,125),(138,125)):E(gold,x,y,9)
for g,c in zip('红黄蓝绿白黑紫粉橙',(red,gold,sea,green,white,jet,purple,pink,orange)):
    start(g)
    E(ice,80,80,55);E(c,80,80,51)
    if c!=white:Q(slate if c==jet else white,3,46,64,52,50,68,46,5)


# Kitchen
def bowl():
    E(sea,80,86,56,45);R(sea,55,123,105,137,5)
    E(ice,80,78,57,18);Q(sky,3,42,103,80,127,118,103)
start('米')
for x,y in [(47,45),(97,34),(119,82),(72,83),(37,113),(89,126)]:
    L(cream,10,x-10,y+6,x+10,y-7)
    L(iv,8,x-10,y+5,x+10,y-8)
start('苹');apple(80,88,51)
start('果')
apple(53,95,32);E(orange,109,96,30);sprout(111,68)
for x,y in ((65,47),(95,47),(80,70),(51,70),(110,70),(66,94),(96,94),(81,119)):
    E(violet,x,y,15);E(purple,x-4,y-4,7)
start('桃')
E(green,101,45,30,15);E(pink,60,81,35,39);E(pink,100,81,35,39)
T(pink,34,105,126,105,80,134);Q(rose,3,80,52,107,83,80,131)
Q(iv,3,39,81,38,62,53,58)
start('梨')
L(brown,4,80,51,91,20);sprout(84,36,-1)
E(gold,80,64,24,32);E(gold,80,101,44,36)
for x,y in [(55,91),(62,117),(80,101),(100,120),(97,84)]:E(tan,x,y,2)
start('瓜')
E(green,80,75,62);E(iv,80,75,53);E(red,80,75,48);R(bg,11,8,146,61)
for x,y in [(45,76),(67,88),(92,84),(114,77),(84,110)]:E(hair,x,y,3,5)
start('菜')
for x,y in ((42,65),(112,67),(82,49)):
    E(green if x!=82 else lime,x,y,27,33);L(iv,8,x,y,80,126)
    for s in (-1,1):L(iv,2,x,y+4,x+s*12,y-9)
R(iv,61,104,99,137,11)
start('豆')
L(pine,24,43,111,116,47);L(lime,18,43,111,116,47)
for x,y in ((47,107),(80,79),(112,51)):
    E(pine,x,y,16);E(green,x,y,13);E(lime,x-4,y-4,4)
start('蛋')
E(iv,80,77,39,57);E(iv,80,97,43,42);E(gold,80,95,25);E(lemon,70,85,6)
start('奶')
R(ice,37,39,123,135,12);R(iv,45,63,115,126,9)
E(ice,80,41,43,13);E(white,80,41,34,7);drop(sky,80,104,14)
start('面')
bowl()
for y in range(53,80,7):Q(gold,3,36,y,80,y+17,124,y)
for x in (58,68,78,88):Q(lemon,3,x,20,x-10,52,x,77)
L(tan,3,48,21,136,13);L(tan,3,48,28,138,25)
start('饭')
bowl()
for x,y in [(42,65),(57,53),(79,46),(102,52),(118,65),(80,66),(60,70),(98,70)]:E(iv,x,y,17)
for x,y in [(46,63),(75,42),(63,70),(89,62),(109,55),(105,74)]:L(cream,2,x,y,x+5,y-5)

# Everyday objects
start('车')
R(red,34,38,118,100,19);R(rose,16,76,144,111,14)
R(ice,44,47,74,75,6);R(ice,81,47,108,75,6)
E(lemon,133,90,7)
for x in (44,114):E(black,x,113,18);E(slate,x,113,10)
start('书')
R(sea,16,39,144,132,8)
for x in (22,81):
    R(iv,x,31,x+56,122,5);R(cream,x,116,x+56,122,2)
    for i in range(5):L(slate,2,x+9,48+i*12,x+45,48+i*12)
L(tan,2,80,38,80,124);R(red,111,31,121,63)
start('笔')
L(rose,17,108,51,125,34);T(cream,19,140,36,91,69,122)
T(ink,19,140,26,122,37,133);L(gold,17,50,109,110,49);L(orange,4,58,114,116,56)
L(ice,4,95,38,121,64)
start('球')
E(iv,80,80,55)
for i,c in enumerate((gold,red,sea)):
    u,v=polar(80,80,52,i,3)
    L(c,12,80,80,*polar(80,80,39,i,3));E(c,*polar(80,80,26,i,3),18)
E(iv,80,80,14);E(mint,80,80,9)
start('灯')
R(slate,51,127,123,138,5);L(slate,6,96,126,108,83,75,48)
E(ice,108,83,9);E(lemon,53,72,17)
T(gold,19,68,82,21,98,74);R(gold,51,24,81,65,10)
for i in range(3):L(lemon,2,33+18*i,96,28+22*i,108)
start('门')
R(cream,32,17,128,143,5);R(hair,41,26,119,143,1);R(tan,47,31,113,143)
R(cream,55,40,105,74,3);R(brown,55,104,105,135,4);E(gold,99,90,8)
start('伞')
L(ice,4,80,26,80,117);Q(ice,4,80,117,80,149,58,132);L(ice,4,58,132,55,122)
E(red,80,86,61,53);E(rose,80,86,28,53);R(bg,12,87,75,115);R(bg,85,87,148,140)
R(bg,20,95,146,140);L(ice,4,80,88,80,117);Q(ice,4,80,117,80,149,58,132);L(ice,4,58,132,55,122)
for x in (27,115,141):drop(sky,x,26,5)
start('杯')
E(mint,117,81,27,30);E(bg,117,81,17,20)
R(mint,25,41,114,129,16);E(iv,69,44,45,11);E(sky,69,45,35,7);star(iv,70,87,19)
start('床')
for x in (24,135):R(tan,x-6,82,x+6,132,4)
R(tan,17,40,32,120,6);R(ice,29,76,138,110,11)
R(iv,33,58,71,77,8);R(sea,70,69,140,110,5);R(tan,17,103,142,118,5)
star(gold,110,86,12)
start('船')
L(tan,3,75,26,75,108);T(iv,69,33,27,89,69,89);T(orange,82,22,82,89,133,89)
T(red,17,102,145,102,82,142);R(red,48,107,112,127,5);waves(126,sky)
start('鞋')
R(red,24,63,79,119,16);T(red,59,64,139,96,73,110)
R(red,65,90,138,120,14);R(iv,22,110,140,127,7)
for i in range(3):L(iv,3,69+13*i,72+5*i,62+13*i,84+5*i)
L(gold,3,38,87,50,98,69,98)
start('包')
R(tan,58,20,102,61,10);R(bg,66,28,94,50,5)
R(sea,27,39,133,141,19);R(sky,34,38,126,83,16)
R(gold,45,88,115,131,13);L(orange,3,51,105,109,105);R(iv,97,103,103,116,2)
star(iv,80,61,17)

assert set(ops)==set(cards) and len(ops)==120, set(ops)^set(cards)
assert len(set(tuple(ops[g]) for g in ops))==len(cards)
def rgb(s):
    n=int(s,16)
    return ((n>>19)<<11)|(((n>>10)&63)<<5)|((n>>3)&31)
lines=['/* Generated original MoonBud drawing commands. See tools/pictograms.py */',
       'static const uint16_t palette[]={'+','.join(hex(rgb(s)) for s in colors)+'};',
       'static const struct op commands[]={']
offsets=[0]
for g in cards:
    lines.append('    /* '+g+' */')
    for op in ops[g]: lines.append('    {'+','.join(map(str,op))+'},')
    offsets.append(offsets[-1]+len(ops[g]))
assert offsets[-1]<65536
lines+=['};','static const uint16_t starts[]={'+','.join(map(str,offsets))+'};','']
(root/'main/picture_data.inc').write_text('\n'.join(lines),encoding='utf8')
print(f'{len(cards)} distinct pictures; {offsets[-1]} primitives; {offsets[-1]*8} command bytes')
