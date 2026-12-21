"""Check the isolated MoonBud aquarium assets; local design preview only."""
import argparse
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
W = H = 480
Q = 256
ANIMALS = ["goldtail", "mint", "starback"]
MODES = ["normal", "prism"]


def need(ok, why):
    if not ok:
        raise ValueError(why)


def hex_color(s):
    return isinstance(s, str) and len(s) == 7 and s[0] == "#" and all(c in "0123456789abcdefABCDEF" for c in s[1:])


def lerp_round(n, den=Q):
    return (n + den // 2) // den if n >= 0 else -((-n + den // 2) // den)


def triangle(t, period):
    f = 2 * (t % period)
    return -256 + lerp_round(512 * min(f,2*period-f),period)


def pose(fish, profile, mode, i, ms, reduced=False):
    params=fish["swim"]
    l,r=profile["center_x"]
    span=r-l
    start=lerp_round(span*params["start_travel_q8"])
    phase=(start if params["direction"]==1 else 2*span-start) + ms*params["speed_px_per_s"]//1000
    p=phase%(2*span)
    x=l+(p if p<=span else 2*span-p)
    y=profile["lanes_y"][i]
    direction=1 if p<span else -1
    if reduced:
        return x,y,direction,fish["scale_q8"][mode],256
    y+=lerp_round(params["bob_px"]*triangle(ms+params["bias_ms"],params["bob_period_ms"]))
    tail_scale=240+lerp_round(16*triangle(ms+params["bias_ms"],params["tail_period_ms"]))
    return x,y,direction,fish["scale_q8"][mode],tail_scale


def world(fish, profile, mode, lane, ms):
    xc,yc,direction,sq,tail=pose(fish,profile,mode,lane,ms)
    for part in fish["parts"]:
        for op,color,*flat in part["shapes"]:
            pts=[]
            for x,y in zip(flat[0::2],flat[1::2]):
                if part["id"]=="tail":
                    px=part["pivot"][0]
                    x=px+lerp_round((x-px)*tail)
                xx=xc+direction*lerp_round((x-32)*sq)
                yy=yc+lerp_round((y-20)*sq)
                pts.append((xx,yy))
            if op=="e":
                pts=[(min(p[0] for p in pts),min(p[1] for p in pts)),(max(p[0] for p in pts),max(p[1] for p in pts))]
            yield op,fish["palettes"][mode][color],pts


def orient(x,y,turn,mirror):
    for _ in range(turn):
        x,y=W-1-y,x
    return (W-1-x,y) if mirror else (x,y)


class Controls:
    """Only a local oracle for button/food limits, not firmware or hardware."""
    def __init__(self,data,mode):
        self.mode=mode
        self.win=data["feeding"]["ok_double_ms"]
        self.ttl=data["feeding"]["food_ttl_ms"]
        self.cooldown=data["limits"]["feed_cooldown_ms"]
        cap=data["limits"]["max_prism_food"] if mode=="prism" else data["limits"]["food_slots"]
        self.capacity=cap
        self.ripple_ttl=data["feeding"]["ripple_ttl_ms"]
        self.last=-self.cooldown
        self.pending=None
        self.food=[]
        self.left=False
        self.ripple_expiry=None

    def advance(self,t):
        self.food=[expiry for expiry in self.food if expiry>t]
        if self.ripple_expiry is not None and self.ripple_expiry<=t:
            self.ripple_expiry=None
        if self.pending is not None and t-self.pending>self.win:
            self.pending=None
            self.feed(t)

    def feed(self,t):
        if not self.left and t-self.last>=self.cooldown:
            self.last=t
            self.food=[t+self.ttl]*self.capacity

    def tap_water(self,t):
        self.advance(t)
        if not self.left and self.mode=="normal":
            self.ripple_expiry=t+self.ripple_ttl

    def press_ok(self,t):
        self.advance(t)
        if self.left or self.mode!="prism":
            return
        if self.pending is not None and 0<t-self.pending<=self.win:
            self.pending=None
            self.food=[]
            self.left=True
            return
        self.pending=t


def control_checks(data):
    m=data["feeding"]["ok_double_ms"]
    single=Controls(data,"prism")
    single.press_ok(0)
    single.advance(m)
    need(not single.food and not single.left,"Do not feed on first click before decision")
    single.advance(m+1)
    need(len(single.food)==2 and not single.left,"Prism single click food")
    saved=list(single.food)
    single.feed(m+150)
    need(single.food==saved,"Respect cool-down")
    single.advance(m+1+single.ttl)
    need(not single.food,"Food disappears if uneaten")
    double=Controls(data,"prism")
    double.press_ok(1000)
    double.press_ok(1000+m)
    double.advance(9000)
    need(double.left and not double.food and double.pending is None,"Double must cancel pending feed")
    normal=Controls(data,"normal")
    normal.tap_water(0)
    normal.tap_water(10)
    need(normal.ripple_expiry==10+normal.ripple_ttl and not normal.food,"Normal tap only adds one ripple")
    normal.advance(10000)
    need(normal.ripple_expiry is None and not normal.food,"Nothing to maintain")
    normal.feed(10000)
    need(len(normal.food)==3,"Normal food pool")
    need(orient(96,123,1,True)==(123,96),"Calibration must mirror after rotation")
    print("PASS tap/replay cap, food cooldown/expiry, OK short/double, no background treatment, rotation-before-mirror")


def validate(data):
    need(data["schema_version"]==1 and data["canvas_px"]==[480,480],"Version/canvas mismatch")
    need(data["shape_space_px"]==[64,40] and data["shape_anchor"]==[32,20],"Shape space mismatch")
    need(list(data["profiles"])==MODES,"Profiles mismatch")
    need([f["id"] for f in data["fish"]]==ANIMALS,"Incorrect species")
    limits=data["limits"]
    need(not any(limits[x] for x in ["persist_progress","network","audio","microphone"]),"No sensor, network, or progression")
    need(limits["fps_max"]<=10 and limits["max_primitives_per_fish"]<=10 and limits["max_ripples"]==1,"Budget")
    pr=data["profiles"]["prism"]
    need(pr["background"]=="#000000" and not pr["visible_ripple"] and pr["ink_only"]==["fish","food"],"Prism must stay otherwise black")
    need(pr["orientation_order"]==["rotate","mirror","shift"],"Wrong calibration order")
    count_assets=0
    estimate=0
    for f in data["fish"]:
        need([p["id"] for p in f["parts"]]==["tail","body"],"Part order")
        n=sum(len(p["shapes"]) for p in f["parts"])
        need(4<=n<=limits["max_primitives_per_fish"],"Too many shapes")
        count_assets+=n
        for part in f["parts"]:
            for op,col,*xy in part["shapes"]:
                need(op in ("p","e") and len(xy)%2==0 and len(xy)<=24,"Primitives must be integer ellipse or polygon")
                need((op=="p" and len(xy)>=6) or (op=="e" and len(xy)==4 and xy[0]<xy[2] and xy[1]<xy[3]),"Invalid geometry")
                need(all(type(x) is int and 0<=x<64 for x in xy[::2]) and all(type(y) is int and 0<=y<40 for y in xy[1::2]),"Bad local coords")
                need(all(hex_color(f["palettes"][mode][col]) for mode in MODES),"Missing palette slot")
                estimate+=4+len(xy)
    by={f["id"]:f for f in data["fish"]}
    inspected=0
    for mode,profile in data["profiles"].items():
        need(len(profile["species"])==len(profile["lanes_y"])==profile["max_fish"],"Lane count")
        stage=profile.get("safe_rect",[0,0,W-1,H-1])
        for t in range(0,27001,100):
            for lane,aid in enumerate(profile["species"]):
                inspected+=1
                for _,_,points in world(by[aid],profile,mode,lane,t):
                    for x,y in points:
                        need(stage[0]<=x<=stage[2] and stage[1]<=y-10 and y+10<=stage[3],f"Out of safe zone: {mode}:{aid}")
                        for q in range(4):
                            for b in [False,True]:
                                px,py=orient(x,y,q,b)
                                need(0<=px<480 and 0<=py<480,"Calibration frame clipping")
    print(f"PASS {count_assets} total shapes, {inspected} scene positions including margin for feed bias; {estimate} packed shape bytes excluding palette/runtime")
    control_checks(data)


def render(data):
    from PIL import Image, ImageDraw, ImageFont
    species={f["id"]:f for f in data["fish"]}
    p=data["profiles"]
    guide=ImageFont.load_default(size=15)

    def frame(t,mode,with_food=False):
        profile=p[mode]
        im=Image.new("RGB",(W,H),profile["background"])
        d=ImageDraw.Draw(im)
        if mode=="normal":
            for y in (108,176,242,319,385):
                for x in range(27,462,28):
                    d.point((x,y),fill=data["style"]["normal_grid"])
            d.polygon([(0,415),(82,388),(164,404),(241,389),(330,406),(480,381),(480,480),(0,480)],fill=data["style"]["normal_floor"])
            for x,y in [(32,135),(407,121),(372,247),(68,287),(219,198),(99,140),(335,316)]:
                d.ellipse((x,y,x+4,y+4),outline="#2F5770",width=1)
            if 1200<=t<=1700:
                r=7+(t-1200)//20
                d.ellipse((246-r,101-r,246+r,101+r),outline=data["style"]["ripple"],width=1)
        if with_food:
            dy=(t-1300)*22//1000
            slots=3 if mode=="normal" else 2
            for j in range(slots):
                col=data["style"]["pellet_normal" if mode=="normal" else "pellet_prism"]
                x,y=216+j*21,129+dy+j*8
                d.ellipse((x,y,x+4,y+4),fill=col)
        for i,id in enumerate(profile["species"]):
            for op,c,pts in world(species[id],profile,mode,i,t):
                if op=="p":
                    d.polygon(pts,fill=c)
                else:
                    d.ellipse(pts,fill=c)
        if mode=="prism":
            need(all(im.getpixel(s)==(0,0,0) for s in [(0,0),(479,0),(0,479),(479,479),(240,435)]),"Prism has a stray overlay")
        return im

    def pair(t,feed=False,half=False):
        side=W//2 if half else W
        im=Image.new("RGB",(side*2+30,side+62),"#101A2F")
        d=ImageDraw.Draw(im)
        d.text((10,8),"MOONBUD / AQUARIUM DESIGN",font=guide,fill="#E8F2EE")
        for i,mode in enumerate(MODES):
            image=frame(t,mode,feed)
            if half:
                image=image.resize((side,side),Image.Resampling.LANCZOS)
            x=10+i*(side+10)
            im.paste(image,(x,32))
            d.text((x,side+41),("NORMAL","PRISM / DIGITAL PREVIEW")[i],font=guide,fill="#D3E0EC")
        return im

    directory=HERE/".qa"
    need(directory.is_dir(),"QA preview directory is missing")
    png=directory/"aquarium_design.png"
    gif=directory/"aquarium_design.gif"
    need(not png.exists() and not gif.exists(),"Don't overwrite previous preview")
    pair(1750).save(png,optimize=True)
    frames=[pair(t,1300<=t<=2500,half=True) for t in range(0,3100,100)]
    palette=frames[15].quantize(colors=128,method=Image.Quantize.MEDIANCUT)
    idx=[f.quantize(palette=palette,dither=Image.Dither.NONE) for f in frames]
    idx[0].save(gif,save_all=True,append_images=idx[1:],duration=100,loop=0,optimize=True,disposal=1)
    with Image.open(gif) as im:
        need(im.n_frames==31,"Unexpected GIF frame count")
        im.seek(20)
        need(im.convert("RGB").tobytes()!=idx[0].convert("RGB").tobytes(),"Preview must actually move")
    print(f"PASS local illustration PNG {png.stat().st_size} B and GIF {gif.stat().st_size} B, 31 frames; no device test")


if __name__=="__main__":
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument("--preview",action="store_true")
    opt=args.parse_args()
    raw=(HERE/"aquarium.json").read_bytes()
    need(raw.endswith(b"\n") and b"\r" not in raw and not raw.startswith(b"\xef\xbb\xbf"),"Use UTF-8 LF")
    data=json.loads(raw.decode("utf-8"))
    validate(data)
    print("AQUARIUM_SHA256",hashlib.sha256(raw).hexdigest())
    if opt.preview:
        render(data)
