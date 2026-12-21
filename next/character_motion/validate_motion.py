"""Validate six original XiaoZe vector costumes and render host previews."""
import argparse
import hashlib
import json
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent
SIZE = 256
ACTORS = ("duck", "dog", "deer", "rabbit", "sloth", "cat")
STATES = ("greet", "idle", "listening", "thinking", "speaking", "touch_play", "calm", "success")
ZERO = (0, 0, 256, 256)
GATES = ["eyes_open", "eyes_closed", "mouth_rest", "mouth_speaking"]
ACTIONS = dict(zip(("flap", "wag", "bow", "hop", "wave", "stretch"), ACTORS))
ALWAYS = ("eyes_open", "mouth_rest")


def need(expr, message):
    if not expr:
        raise ValueError(message)


def read(name):
    data = (HERE / name).read_bytes()
    need(data.endswith(b"\n") and b"\r" not in data and not data.startswith(b"\xef\xbb\xbf"), "Expected UTF-8 LF")
    return json.loads(data.decode("utf-8")), hashlib.sha256(data).hexdigest()


def valid_color(color):
    return len(color) == 7 and color[0] == "#" and all(ch in "0123456789abcdefABCDEF" for ch in color[1:])


def route(*, on_screen=True, mic_open=False, audible_pcm=False, processing=False,
          quiet=False, reduced_motion=False, event=None, event_origin=None, speech_text=None):
    # Model-only rule oracle. No subtitles/recognized speech enter routing.
    if not on_screen:
        return "inactive", False
    if mic_open:
        return "listening", False
    if audible_pcm:
        return "speaking", not reduced_motion
    if processing:
        return "thinking", not reduced_motion
    if quiet or reduced_motion:
        return "calm", False
    if event_origin == "local" and event in ("greet", "touch_play", "success"):
        return event, True
    return "idle", True


def route_tests():
    need(route(mic_open=True, audible_pcm=True, processing=True, quiet=True) == ("listening", False), "Mic priority")
    need(route(processing=True) == ("thinking", True), "Thinking")
    need(route(audible_pcm=True, reduced_motion=True) == ("speaking", False), "Reduced motion not implied mic")
    need(route(audible_pcm=False) == ("idle", True), "Silent audio cannot speak")
    need(route(on_screen=False, mic_open=True) == ("inactive", False), "Do not draw stage off screen")
    need(route(event="touch_play", event_origin="local") == ("touch_play", True), "Local touch")
    need(route(event="success", event_origin="local", quiet=True) == ("calm", False), "Quiet suppresses gesture")
    need(route(event="success", event_origin="external", speech_text="挥手、摇尾") == ("idle", True), "External action disabled")
    need(route(speech_text="教我月，不是日") == ("idle", True), "Transcript is not authoritative")
    print("PASS 9 explicit-event, mic/playback, reduced-motion and subtitle rule cases (reference model)")


def rr(n, den=256):
    return ((n + den // 2) // den) if n >= 0 else -((-n + den // 2) // den)


def lerp(keys, t, gain):
    if not keys:
        return ZERO
    val = keys[-1][1:]
    for first, last in zip(keys, keys[1:]):
        if t <= last[0]:
            width = last[0] - first[0]
            val = tuple(a + rr((b-a) * max(0, t-first[0]), width) for a,b in zip(first[1:],last[1:]))
            break
    return tuple(b + rr((v-b)*gain) for b,v in zip(ZERO,val))


def scene(actor, motion, state, t, full=False, voiced=False):
    sig = motion["signatures"][actor["id"]] if state["kind"] == "signature" else None
    tracks = sig["tracks"] if sig else state.get("tracks", {})
    gain = state.get("signature_gain_q8", 256)
    limit = sig["duration_ms"] if sig else state.get("duration_ms", 0)
    if limit:
        t = t % limit if state["loop"] else max(0, min(limit, t))
    eye = "eyes_closed" if any(lo <= t < hi for lo,hi in state.get("eyes_closed", [])) else "eyes_open"
    mouth = "mouth_speaking" if state["id"] == "speaking" and voiced else "mouth_rest"
    allowed = (eye,mouth)
    parts = {p["id"]: p for p in actor["parts"]}
    transforms = {name: lerp(track,t,gain) for name,track in tracks.items()}

    def xy(pid,x,y):
        pivot = motion["root_pivot"] if pid=="root" else parts[pid]["pivot"]
        dx,dy,sx,sy=transforms.get(pid,ZERO)
        q=(pivot[0]+rr((x-pivot[0])*sx)+dx, pivot[1]+rr((y-pivot[1])*sy)+dy)
        return q if pid=="root" else xy(parts[pid].get("parent","root"),*q)

    for p in actor["parts"]:
        if p.get("gate") and p["gate"] not in allowed:
            continue
        selected = p["shapes"] if full else [p["shapes"][j] for j in p["core"]]
        for op,c,*cols in selected:
            coords = cols if op=="p" else cols[:4]
            pts = tuple(xy(p["id"],x,y) for x,y in zip(coords[::2],coords[1::2]))
            r = min(cols[-1], max(0,(pts[1][0]-pts[0][0])//2), max(0,(pts[1][1]-pts[0][1])//2)) if op=="r" else 0
            yield op,c,pts,r


def valid_track(rows, end):
    return (len(rows)>=2 and rows[0]==[0,*ZERO] and rows[-1]==[end,*ZERO]
           and all(len(row)==5 and all(type(v) is int for v in row) and
                   -32<=row[1]<=32 and -32<=row[2]<=32 and 192<=row[3]<=304 and 192<=row[4]<=304
                   for row in rows)
           and all(a[0]<b[0] for a,b in zip(rows,rows[1:])))


def validate_shapes(art,motion):
    need(art["schema_version"]==motion["schema_version"]==1 and art["scene_size"]==SIZE,"schema mismatch")
    need(motion["root_pivot"]==[128,228] and motion["scale_unity"]==256,"Motion base mismatch")
    need([a["id"] for a in art["characters"]]==list(ACTORS),"Actor selection/order")
    need([s["id"] for s in motion["states"]]==list(STATES),"State selection/order")
    need(art["gates"]==GATES and motion["action_allowlist"]==ACTIONS,"Gates/actions must be exact")
    need(motion["external_actions_enabled"] is False,"Cloud/subtitles may not trigger gestures")
    need(600<=motion["session_play_cooldown_ms"]<=2000,"Gesture cooldown required")
    need(motion["render_limits"]["max_visible_fps"]<=24,"Draw budget")
    palette=set()
    primitive_bytes=0
    key_count=0
    part_count=0
    frame_count=0
    for a in art["characters"]:
        aid=a["id"]
        pids={p["id"] for p in a["parts"]}
        need(len(pids)==len(a["parts"]) and "root" not in pids and "head" in pids,"Part ID mismatch")
        part_count+=len(pids)
        parents={p["id"]:p.get("parent","root") for p in a["parts"]}
        for p in a["parts"]:
            need(len(p["pivot"])==2 and all(type(q) is int and 0<=q<SIZE for q in p["pivot"]),"Invalid pivot")
            cur,visited=p["id"],set()
            while cur!="root":
                need(cur in parents and cur not in visited,"Cyclic or unknown parent link")
                visited.add(cur)
                cur=parents[cur]
            need(not p.get("gate") or p["gate"] in GATES,"Unknown drawing gate")
            core=p["core"]
            need(bool(core) and core==sorted(set(core)) and core[0]>=0 and core[-1]<len(p["shapes"]),"Invalid core indices")
            for i,(op,c,*cols) in enumerate(p["shapes"]):
                need(valid_color(c) and all(type(q) is int and 0<=q<SIZE for q in cols),"Invalid color or coordinate")
                if op=="p":
                    need(6<=len(cols)<=48 and not len(cols)%2,"Polygon point count")
                else:
                    need(op in ("e","r") and len(cols)==(5 if op=="r" else 4),"Invalid primitive")
                    x0,y0,x1,y1=cols[:4]
                    need(x0<x1 and y0<y1,"Invalid shape box")
                    if op=="r":
                        need(0<cols[4]<=min(x1-x0,y1-y0)//2,"Invalid radius")
                if i in core:
                    palette.add(c)
                    primitive_bytes+=4+len(cols)
        sig=motion["signatures"][aid]
        need(sig["gesture"]==a["signature"] and ACTIONS[sig["gesture"]]==aid,"Gesture must match species")
        need(400<=sig["duration_ms"]<=1600 and len(set(sig["tracks"])-{"root"})<=3,"Gesture duration or parts")
        for pid,rows in sig["tracks"].items():
            need((pid=="root" or pid in pids) and valid_track(rows,sig["duration_ms"]),"Invalid signature")
            key_count+=len(rows)
        xmax=ymax=0
        xmin=ymin=255
        vis=0
        for state in motion["states"]:
            duration=sig["duration_ms"] if state["kind"]=="signature" else state.get("duration_ms",0)
            for pid,rows in state.get("tracks",{}).items():
                need((pid=="root" or pid in pids) and valid_track(rows,duration),"Invalid state track")
            times=sorted(set(range(0,duration+1,24))|{duration})
            for t in times:
                for is_voiced in ([False, True] if state["id"]=="speaking" else [False]):
                    cores=list(scene(a,motion,state,t,voiced=is_voiced))
                    vis=max(vis,len(cores))
                    frame_count+=1
                    need(len(cores)<=art["core_max_visible_primitives"]<=22,f"{aid} exceeds primitive budget")
                    for _,_,pts,_ in scene(a,motion,state,t,full=True,voiced=is_voiced):
                        for x,y in pts:
                            xmin,xmax=min(x,xmin),max(x,xmax)
                            ymin,ymax=min(y,ymin),max(y,ymax)
                            need(0<=x<SIZE and 0<=y<SIZE,f"{aid} clips {state['id']} t={t} at {x},{y}")
        print(f"PASS {aid:6}: visible core {vis:2}, all detail bounds x={xmin}..{xmax} y={ymin}..{ymax}")
    for state in motion["states"]:
        for rows in state.get("tracks",{}).values():
            key_count+=len(rows)
    print(f"PASS {frame_count} pose samples; {len(palette)} colors, {part_count} parts, {key_count} keys.")
    print(f"Packed estimate: {primitive_bytes} shape bytes + {part_count*12} part bytes + {4*len(palette)} palette bytes + {key_count*8} key bytes, excluding renderer/indexes.")
    route_tests()


def render(art,motion,previews):
    from PIL import Image, ImageDraw, ImageFont
    scl=2
    tile_w,tile_h,sp=238,250,12
    width,height=tile_w*3+4*sp,tile_h*2+3*sp+30
    stateby={s["id"]:s for s in motion["states"]}
    ids=[a["id"] for a in art["characters"]]
    font=ImageFont.load_default(size=15)
    title_font=ImageFont.load_default(size=18)

    def actor_image(a,state,t):
        im=Image.new("RGBA",(SIZE*scl,SIZE*scl))
        draw=ImageDraw.Draw(im)
        for op,c,pts,r in scene(a,motion,state,t):
            px=[(x*scl,y*scl) for x,y in pts]
            if op=="p":
                draw.polygon(px,fill=c)
            elif op=="e":
                draw.ellipse(px,fill=c)
            else:
                draw.rounded_rectangle(px,radius=r*scl,fill=c)
        need(im.getpixel((0,0))[3]==0,"Sprite should be transparent outside the animal")
        return im.resize((220,220),Image.Resampling.LANCZOS)

    def sheet(fraction=None):
        im=Image.new("RGB",(width,height),"#0A1327")
        d=ImageDraw.Draw(im)
        d.text((sp+1,9),"MOONBUD   /   XIAOZE",fill="#F5ECDC",font=title_font)
        for i,a in enumerate(art["characters"]):
            x=sp+(i%3)*(sp+tile_w)
            y=sp+30+(i//3)*(sp+tile_h)
            d.rounded_rectangle((x,y,x+tile_w,y+tile_h),radius=19,fill="#121F39",outline="#293E61",width=1)
            d.ellipse((x+40,y+180,x+205,y+201),fill="#0D182D")
            d.ellipse((x+21,y+19,x+25,y+23),fill=a["accent"])
            d.ellipse((x+213,y+30,x+216,y+33),fill="#819DC0")
            st=stateby["calm"] if fraction is None else stateby["touch_play"]
            t=0 if fraction is None else round(fraction * motion["signatures"][a["id"]]["duration_ms"])
            a_image=actor_image(a,st,t)
            im.paste(a_image,(x+9,y+3),a_image)
            d.line((x+17,y+216,x+tile_w-17,y+216),fill="#213653")
            d.text((x+19,y+226),ids[i].upper(),font=font,fill=a["accent"])
            action=a["signature"].upper()
            d.text((x+tile_w-18-d.textlength(action,font=font),y+226),action,font=font,fill="#AEBDD0")
        return im
    base_dir=HERE/".qa"
    need(base_dir.is_dir(),"Safe preview folder not found")
    still=sheet()
    png=base_dir/"characters_preview.png"
    gif=base_dir/"character_motion.gif"
    need(not png.exists() and not gif.exists(),"QA outputs already exist; never overwrite them")
    still.save(png,optimize=True)
    if previews:
        durs=[600]+[90]*15+[550]
        frames=[still]+[sheet(i/16) for i in range(1,16)]+[still]
        # Compose a fixed palette so preview hues do not flicker between frame quantizations.
        pal=still.quantize(colors=128,method=Image.Quantize.MEDIANCUT)
        seq=[im.quantize(palette=pal,dither=Image.Dither.NONE) for im in frames]
        seq[0].save(gif,save_all=True,append_images=seq[1:],duration=durs,loop=0,optimize=True,disposal=1)
        with Image.open(gif) as decoded:
            need(decoded.n_frames>=12,"Too few visible motion frames")
            preview_idx=7
            decoded.seek(preview_idx)
            need(decoded.convert("RGB").tobytes()!=seq[0].convert("RGB").tobytes(),"Motion preview must actually move")
            print(f"PASS GIF {decoded.n_frames} decoded frames, {gif.stat().st_size} bytes")
    with Image.open(png) as decoded:
        need(decoded.size==(width,height),"Preview still dimensions")
        print(f"PASS PNG {width}x{height}, {png.stat().st_size} bytes")


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--preview",action="store_true",help="render local PNG and GIF, QA only")
    args=ap.parse_args()
    art,a=read("characters.json")
    motion,m=read("motions.json")
    validate_shapes(art,motion)
    print("CHARACTERS_SHA256",a)
    print("MOTIONS_SHA256",m)
    if args.preview:
        render(art,motion,True)
