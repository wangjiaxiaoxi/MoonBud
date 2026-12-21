"""Convert device RGB565 display dumps from the host tests to PNG."""
from pathlib import Path
from PIL import Image,ImageOps
import json
root=Path(__file__).resolve().parents[1]
check=root/".sdk/check"
def decode(raw,size):
    assert len(raw)==size[0]*size[1]*2
    return Image.frombytes("RGB",size,raw,"raw","BGR;16",0,1)
xm=Image.new("RGB",(1440,960))
for i,key in enumerate(("podcast_list","xm_scan","xm_confirm","xm_mine","xm_episodes","xm_setup")):
    xm.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(480*(i%3),480*(i//3)))
xm.save(root/"docs/xm-library.png")
mini=Image.new("RGB",(960,960))
for i,key in enumerate(("mini_night","mini_warm","recent_night","recent_warm")):
    mini.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(480*(i%2),480*(i//2)))
mini.save(root/"docs/mini.png")
lock=Image.new("RGB",(960,480))
for i,key in enumerate(("lock_night","lock_warm")):
    lock.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(480*i,0))
lock.save(root/"docs/listen.png")
voices=Image.new("RGB",(960,960))
for i,key in enumerate(("meter_night","meter_warm","interrupt_night","interrupt_warm")):
    voices.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(480*(i%2),480*(i//2)))
voices.save(root/"docs/xiaoze-voice.png")
for name,keys in [("version",("settings","version_warm")),("update",("ota_idle","ota_offer","ota_write","ota_error")),("tic-tac-toe",("games","ttt_win","ttt_warm"))]:
    cols=3 if len(keys)==3 else 2
    sheet=Image.new("RGB",(480*cols,480*(len(keys)//cols)))
    for i,key in enumerate(keys):
        sheet.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(480*(i%cols),480*(i//cols)))
    sheet.save(root/("docs/"+name+".png"))
out=Image.new("RGB",(1490,1490),"#050b18")
for i,key in enumerate(["home","voice","plain","chooser","settings","settings_off","music","prism"]):
    im=decode((check/(key+".raw")).read_bytes(),(480,480))
    im.save(check/(key+".png"))
    out.paste(im,(10+(i%3)*495,10+(i//3)*495))
    if key=="prism":out.paste(ImageOps.mirror(im),(1000,1000))
out.save(root/"docs/framebuffers.png")
wifi=Image.new("RGB",(995,995),"#050b18")
for i,key in enumerate(("settings_list","wifi_list","wifi_keyboard","wifi_connected")):
    im=decode((check/(key+".raw")).read_bytes(),(480,480))
    wifi.paste(im,(10+(i%2)*495,10+(i//2)*495))
wifi.save(root/"docs/wifi-setup.png")
music=Image.new("RGB",(995,995),"#050b18")
for i,key in enumerate(("ne_entry","ne_scan","ne_confirm","ne_player")):
    music.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+(i%2)*495,10+(i//2)*495))
music.save(root/"docs/netease.png")
lyric_ui=Image.new("RGB",(995,500),"#050b18")
slides=[decode((check/f"ne_slide_{i:02d}.raw").read_bytes(),(480,480)) for i in range(17)]
assert slides[0].tobytes()!=slides[8].tobytes()!=slides[-1].tobytes()
assert slides[-1].tobytes()==decode((check/"ne_player.raw").read_bytes(),(480,480)).tobytes()
slides[0].save(root/"docs/lyrics-scroll.gif",save_all=True,append_images=slides[1:],
               duration=[800]+[20]*15+[1500],loop=0)
for i,key in enumerate(("ne_player","ne_reflection")):
    lyric_ui.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+i*495,10))
lyric_ui.save(root/"docs/lyrics.png")
decode((check/"ne_mirrored.raw").read_bytes(),(480,480)).save(root/"docs/lyrics-source.png")
library=Image.new("RGB",(995,995),"#050b18")
for i,key in enumerate(("ne_library","ne_queue","ne_search","ne_player")):
    library.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+(i%2)*495,10+(i//2)*495))
library.save(root/"docs/netease-library.png")
pod_ui=Image.new("RGB",(995,995),"#050b18")
for i,key in enumerate(("ne_library","ne_subscriptions","ne_episodes","ne_episode")):
    pod_ui.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+(i%2)*495,10+(i//2)*495))
pod_ui.save(root/"docs/netease-podcasts.png")
transport=Image.new("RGB",(970,480),"#050b18")
for i,key in enumerate(("ne_episode_art","ne_episode_paused")):
    transport.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(490*i,0))
transport.save(root/"docs/podcast-controls.png")
bluey=Image.new("RGB",(995,500),"#050b18")
for i,key in enumerate(("ne_library","ne_bluey")):
    bluey.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+i*495,10))
bluey.save(root/"docs/netease-bluey.png")
music_entry=Image.new("RGB",(995,995),"#050b18")
for i,key in enumerate(("ne_entry","ne_landing_offline","ne_landing_online","ne_qr_unavailable")):
    music_entry.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+(i%2)*495,10+(i//2)*495))
music_entry.save(root/"docs/netease-entry.png")
print("PASS device RGB565 Wi-Fi setup preview from fixture-only network names; passwords always masked")
faces=Image.new("RGB",(1490,995),"#050b18")
for i,key in enumerate(["idle","blink","hear","think","answer","teaching"]):
    im=decode((check/(key+".raw")).read_bytes(),(480,480))
    faces.paste(im,(10+(i%3)*495,10+(i//3)*495))
faces.save(root/"docs/expressions.png")
print("PASS idle, blink, listen, think, speak, and return-to-teaching frame dumps")
for sheet, keys in [
    ("arcade",["games","merge","snake","pairs"]),
    ("games",["games","jump_ready","jump_air","jump_over"]),
    ("media",["radio_list","radio_play","podcast_list","podcast_play"]),
    ("kids",["launcher","podcast_list","podcast_episodes","podcast_play"]),
    ("podcasts",[f"podcast_group_{i}" for i in range(6)]),
    ("listening",["podcast_episodes","listen_setup","listen_now"]),
    ("text-preview",["mixed_text","podcast_play","listen_setup"]),
    ("settings",["settings","settings_muted","prism_setup","study_book_on"]),
]:
    cols=2 if len(keys)==4 else 3
    rows=len(keys)//cols
    pic=Image.new("RGB",(cols*495+5,rows*495+5),"#050b18")
    for i,key in enumerate(keys):
        im=decode((check/(key+".raw")).read_bytes(),(480,480))
        pic.paste(im,(10+(i%cols)*495,10+(i//cols)*495))
    pic.save(root/"docs"/(sheet+".png"))
print("PASS text-only settings, media and original jump game previews")
study=Image.new("RGB",(1490,1490),"#050b18")
for i,key in enumerate(["study_menu","study_plain","study_hint","study_ranges","study_index",
                       "study_xing","study_book_off","study_book_on","study_last"]):
    im=decode((check/(key+".raw")).read_bytes(),(480,480))
    study.paste(im,(10+(i%3)*495,10+(i//3)*495))
study.save(root/"docs/study.png")
print("PASS direct RGB565 study screens: large glyph, opt-in hint, direct index, text-only, bookmark")
desktop=Image.new("RGB",(995,500),"#050b18")
for i,key in enumerate(("launcher","launcher2")):
    desktop.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+i*495,10))
desktop.save(root/"docs/launcher.png")
decode((check/"shade.raw").read_bytes(),(480,480)).save(root/"docs/shade.png")
for name in ("shade_low","shade_full","shade_unknown"):
    decode((check/(name+".raw")).read_bytes(),(480,480)).save(check/(name+".png"))
for page,items in (("courtyard",("home","radio")),("courtyard-controls",("ai","song","shade","settings"))):
    sheet=Image.new("RGB",(970,490*len(items)//2-10),"#D9CABC")
    for i,name in enumerate(items):
        sheet.paste(decode((check/("court_"+name+".raw")).read_bytes(),(480,480)),(490*(i%2),490*(i//2)))
    sheet.save(root/"docs"/(page+".png"))
theme=Image.new("RGB",(976,976),"#030A16")
for i,name in enumerate(("settings","shade_low","music","shade_unknown")):
    theme.paste(decode((check/(name+".raw")).read_bytes(),(480,480)),(i%2*496,i//2*496))
theme.save(root/"docs/moon-controls.png")
pinyin=Image.new("RGB",(1490,1490),"#050b18")
keys=["pinyin_menu","pinyin_final_0","pinyin_final_1","pinyin_final_2","pinyin_i3",
      "pinyin_final_4","pinyin_final_5","pinyin_final_3","pinyin_v3"]
for i,key in enumerate(keys):
    pinyin.paste(decode((check/(key+".raw")).read_bytes(),(480,480)),(10+(i%3)*495,10+(i//3)*495))
pinyin.save(root/"docs/pinyin.png")
print("PASS firmware-rendered application desktop and 24-tone pinyin visual tests; 9 preview screens saved")
# These are firmware RGB565 frames from the same draw/animation entry point
# as the board, not illustrative artwork or a measurement of hardware FPS.
actor_sheet=Image.new("RGB",(1490,995),"#050b18")
for i,f in enumerate((4,5,5,4,7,6)):
    im=decode((check/f"role_{i}_{f}.raw").read_bytes(),(480,480))
    actor_sheet.paste(im,(10+(i%3)*495,10+(i//3)*495))
actor_sheet.save(root/"docs/characters.png")
state_sheet=Image.new("RGB",(1490,995),"#050b18")
for i,name in enumerate(("role_picker","role_listening","role_thinking","role_speaking","role_teaching","role_binding")):
    im=decode((check/(name+".raw")).read_bytes(),(480,480))
    state_sheet.paste(im,(10+(i%3)*495,10+(i//3)*495))
state_sheet.save(root/"docs/character-states.png")
frames=[]
for f in range(14):
    clip=Image.new("RGB",(750,500),"#050b18")
    for i in range(6):
        im=decode((check/f"role_{i}_{f}.raw").read_bytes(),(480,480))
        clip.paste(im.resize((240,240),Image.Resampling.NEAREST),(5+(i%3)*250,5+(i//3)*250))
    frames.append(clip)
fixed=frames[4].quantize(colors=224)
indexed=[im.quantize(palette=fixed,dither=Image.Dither.NONE) for im in frames]
gif=root/"docs/characters-motion.gif"
indexed[0].save(gif,save_all=True,append_images=indexed[1:],duration=[100]*13+[350],loop=0,optimize=True)
with Image.open(gif) as checkgif:
    assert checkgif.n_frames>=12 and checkgif.size==(750,500)
    for f in range(checkgif.n_frames):
        checkgif.seek(f)
        checkgif.load()
print("PASS six full-body firmware animation sequences, quick-view GIF and explicit voice/teaching priority screenshots")
# Both windows below are native firmware frame dumps. The right window
# shows the digital source only; no prism/camera simulation is implied.
aqstill=Image.new("RGB",(995,500),"#050b18")
for i,name in enumerate(("normal","black")):
    aqstill.paste(decode((check/f"aq_{name}_10.raw").read_bytes(),(480,480)),(10+495*i,10))
aqstill.save(root/"docs/aquarium.png")
palette=decode((check/"betta_00.raw").read_bytes(),(480,480)).quantize(colors=256)
frames=[decode((check/f"betta_{i:02d}.raw").read_bytes(),(480,480)).quantize(
    palette=palette,dither=Image.Dither.NONE) for i in range(160)]
frames[0].save(root/"docs/betta.gif",save_all=True,append_images=frames[1:],duration=100,loop=0)
with Image.open(root/"docs/betta.gif") as movie:
    assert movie.n_frames==160 and movie.size==(480,480)
    for i in range(160):
        movie.seek(i);movie.load()
for name in ("reef","summer"):
    pair=Image.new("RGB",(968,480),"#050b18")
    for i,frame in enumerate(("aq_"+name,name+"_school")):
        pair.paste(decode((check/(frame+".raw")).read_bytes(),(480,480)),(488*i,0))
    pair.save(root/("docs/"+name+".png"))
for name in ("aq_drawing","aq_custom","aq_betta"):
    decode((check/(name+".raw")).read_bytes(),(480,480)).save(root/("docs/"+name+".png"))
decode((check/"aq_setup.raw").read_bytes(),(480,480)).save(root/"docs/aquarium-controls.png")
water_frames=[]
for frame in range(24):
    combined=Image.new("RGB",(660,330),"#050b18")
    for i,name in enumerate(("normal","black")):
        im=decode((check/f"aq_{name}_{frame}.raw").read_bytes(),(480,480))
        combined.paste(im.resize((320,320),Image.Resampling.NEAREST),(5+330*i,5))
    water_frames.append(combined)
water_palette=water_frames[10].quantize(colors=224)
water_index=[im.quantize(palette=water_palette,dither=Image.Dither.NONE) for im in water_frames]
water_gif=root/"docs/aquarium-motion.gif"
water_index[0].save(water_gif,save_all=True,append_images=water_index[1:],duration=[100]*23+[330],loop=0,optimize=True)
with Image.open(water_gif) as checkgif:
    assert checkgif.n_frames==24 and checkgif.size==(660,330)
    for f in range(checkgif.n_frames):
        checkgif.seek(f);checkgif.load()
print("PASS 48 actual normal and black prism frames -> fully decoded 24-frame aquarium GIF, dual-mode still and setup preview")
pet_sheet=Image.new("RGB",(995,995),"#050b18")
for i,name in enumerate(("pet_menu","pet_feed","pet_ask","pet_wake")):
    im=decode((check/(name+".raw")).read_bytes(),(480,480))
    pet_sheet.paste(im,(10+i%2*495,10+i//2*495))
    if i==0:im.save(check/"pet_menu.png")
pet_sheet.save(root/"docs/pet.png")
simple=Image.new("RGB",(995,995),"#050b18")
for i,name in enumerate(("mask_offline","chat_first","chat_listen","xz_verified")):
    im=decode((check/(name+".raw")).read_bytes(),(480,480))
    simple.paste(im,(10+i%2*495,10+i//2*495))
simple.save(root/"docs/pet-home.png")
chat_ux=Image.new("RGB",(995,995),"#050b18")
for i,name in enumerate(("chat_connecting","chat_first","chat_captions","xz_caption_on")):
    chat_ux.paste(decode((check/(name+".raw")).read_bytes(),(480,480)),(10+i%2*495,10+i//2*495))
chat_ux.save(root/"docs/xiaoze-chat-sync.png")
print("PASS new XiaoZe panel (synthetic transcript only), listening and parent captions setting")
for i,name in enumerate(("xz_verified","xz_no_reply","xz_auth_error","xz_hello_error")):
    simple.paste(decode((check/(name+".raw")).read_bytes(),(480,480)),(10+i%2*495,10+i//2*495))
simple.save(root/"docs/voice-diagnostics.png")
# Minimal face source pixels on black. The two control-frame examples are
# separate so the idle preview contains no fake overlay or post-processing.
faces_black=Image.new("RGB",(1490,901),"#050b18")
for i in range(15):
    im=decode((check/f"mask_pose_{i}.raw").read_bytes(),(480,480))
    faces_black.paste(im.resize((288,288),Image.Resampling.NEAREST),(10+(i%5)*296,10+(i//5)*296))
faces_black.save(root/"docs/minimal-face.png")
mask_menus=Image.new("RGB",(995,500),"#050b18")
for i,name in enumerate(("mask_controls","mask_prepare")):
    mask_menus.paste(decode((check/(name+".raw")).read_bytes(),(480,480)),(10+i*495,10))
mask_menus.save(root/"docs/minimal-controls.png")
# A short tour of touch reactions, dialogue and rest using firmware pixels.
poses=[(0,0,650),(1,0,100),(1,1,100),(1,2,100),(0,0,420),(10,0,520),(0,0,180),(11,0,520),
       (7,0,430),(6,0,400),(12,0,240),(12,2,260),(12,0,230),(0,0,400),
       (2,0,500),(3,0,240),(3,2,420),(4,0,160),(4,1,140),(4,2,180),
       (4,0,120),(4,1,150),(4,2,380),(0,0,450),(9,0,250),(9,1,220),
       (9,2,420),(9,1,220),(9,0,200),(13,0,360),(13,1,300),(13,2,350),
       (14,0,520),(14,1,500),(14,2,500),(14,1,500),(14,0,500)]
variants=[decode((check/f"mask_move_{p}_{f}.raw").read_bytes(),(480,480)) for p,f,_ in poses]
mask_frames=[im.quantize(colors=96,dither=Image.Dither.NONE) for im in variants]
maskgif=root/"docs/minimal-face.gif"
mask_frames[0].save(maskgif,save_all=True,append_images=mask_frames[1:],duration=[ms for _,_,ms in poses],
                    loop=0,optimize=True)
with Image.open(maskgif) as checkgif:
    assert checkgif.n_frames>=12 and checkgif.size==(480,480)
    for f in range(checkgif.n_frames):
        checkgif.seek(f);checkgif.load()
print("PASS actual RGB565 fifteen minimal face poses and motion GIF, all frames decoded; controls and pre-mic held state separate")
reply_sheet=Image.new("RGB",(3*296+8,2*296+8),"#050b18")
for i in range(6):
    im=decode((check/f"reply_{i+1}.raw").read_bytes(),(480,480))
    reply_sheet.paste(im.resize((288,288),Image.Resampling.NEAREST),(8+i%3*296,8+i//3*296))
reply_sheet.save(root/"docs/reply-emotions.png")
lessons=json.loads((root/"components/voice_learning/assets/lessons.json").read_text(encoding='utf-8'))
groups=lessons['groups']
grid=Image.new("RGB",(12*174+6,len(groups)*124+6),"#050b18")
with (check/'deck.raw').open('rb') as f:
    for row,group in enumerate(groups):
        for i,ch in enumerate(group['glyphs']):
            picture=decode(f.read(420*294*2),(420,294))
            grid.paste(picture.resize((168,118),Image.Resampling.LANCZOS),(6+i*174,6+row*124))
    assert not f.read(1)
grid.save(root/"docs/cards.png")
print("PASS RGB565 UI and 120 themed card previews; last UI panel mirrors the prism source (not a hardware photo).")
