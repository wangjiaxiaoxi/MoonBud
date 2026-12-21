"""Generate MoonBud's 2-bit glyph atlas, including correctly marked Mandarin tones.

Use the exact Noto Sans CJK SC Bold identified below (SIL OFL 1.1).
No network access; the resulting assets are included in source checkouts.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from bisect import bisect_right
import csv, hashlib, json, re, struct, sys, zlib

ROOT = Path(__file__).resolve().parents[1]
font_path = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / ".sdk/refs/NotoSansCJKsc-Bold.otf"
expected = "b5f0d1a190a7f9b43c310a8850630af12553df32c4c050543f9059732d9b4c0a"
if hashlib.sha256(font_path.read_bytes()).hexdigest() != expected:
    raise SystemExit("Expected NotoSansCJKsc-Bold.otf from notofonts/noto-cjk, SHA-256 " + expected)

catalog = (ROOT / "components/voice_learning/assets/voicebank.h").read_text(encoding="utf-8")
cards = re.findall(r'\{"(.)",\s*"([a-z]+[1-5])"\}', catalog)
manifest=json.loads((ROOT / "components/voice_learning/assets/lessons.json").read_text(encoding="utf-8"))
assert cards==[(c['glyph'],c['pinyin']) for c in manifest['cards']], "Regenerate the voice table first"
groups=manifest["groups"]
glyphs="".join(c[0] for c in cards)
ordered="".join(g["glyphs"] for g in groups)
assert len(cards)==120==len(set(glyphs)) and all(len(g["glyphs"])==12 for g in groups)
assert sorted(ordered)==sorted(glyphs) and '#define VL_HANZI_LIST "'+ordered+'"' in catalog
atlas = bytearray()
rows = []
indices = []
font = {}
def face(size):
    if size not in font:
        font[size] = ImageFont.truetype(str(font_path), size=size)
    return font[size]

def marks(word):
    tone = int(word[-1])
    syll = word[:-1].replace("v","ü")
    if tone == 5:
        return syll
    vowels = dict(a="āáǎà",e="ēéěè",i="īíǐì",o="ōóǒò",u="ūúǔù",ü="ǖǘǚǜ")
    index = next((syll.index(x) for x in ("a","e","ou") if x in syll),None)
    if index is None:
        index = max(i for i,c in enumerate(syll) if c in vowels)
    return syll[:index]+vowels[syll[index]][tone-1]+syll[index+1:]

def sized(text, size, tile=0):
    f = face(size)
    l,t,r,b = f.getbbox(text)
    if tile:
        width = height = tile
        # Preserve the ideographic baseline: the horizontal stroke of 一 must
        # appear at mid-height and the dots of 雨 must not be independently stretched.
        ox = (width-size)//2
        oy = (height-size)//2 - f.getbbox("田")[1] + (size-(f.getbbox("田")[3]-f.getbbox("田")[1]))//2
    else:
        width = (r-l+7) & ~3
        height = b-t+4
        ox,oy = 2-l,2-t
    im = Image.new("L",(width,height))
    ImageDraw.Draw(im).text((ox,oy), text, font=f, fill=255)
    box = im.getbbox()
    assert box and min(box[0],box[1])>0 and box[2]<width and box[3]<height,(text,box)
    return width, height, im

def packed(im):
    pixels = im.point([int((c*3+127)//255) for c in range(256)]).tobytes()
    return bytes((a|(b<<2)|(c<<4)|(d<<6)) for a,b,c,d in zip(*[iter(pixels)]*4))

raw_atlas = hashlib.sha256()

def add_tile(raw):
    # Each glyph is independently addressable. No whole-atlas RAM copy.
    block = zlib.compress(raw, 9)
    atlas.extend(struct.pack('<H', len(block)))
    atlas.extend(block)

def sprite(name, text, size, tile=0):
    width,height,im=sized(text,size,tile)
    offset=len(atlas)
    raw=packed(im)
    raw_atlas.update(raw)
    if tile:
        add_tile(raw)
    else:
        atlas.extend(raw)
    rows.append("    {%d, %d, %d}, // %s" % (offset,width,height,text))
    indices.append("    MB_"+name+" = "+str(len(rows)-1)+",")
assert [marks(p) for p in ("lv4","shui3","liu4","yuan2","jiao3","yue4","chuang2")]==["lǜ","shuǐ","liù","yuán","jiǎo","yuè","chuáng"]
for i,(glyph,py) in enumerate(cards):
    sprite("HAN_%d"%i, glyph, 282, 312)
ui_offset=len(atlas)
for i,(glyph,py) in enumerate(cards):
    sprite("PIN_%d"%i, marks(py), 34)
for i in range(10):
    sprite("NUM_%d"%i, str(i), 21)
for i,g in enumerate(groups):
    sprite("THEME_%d" % i,g["title"],27)
labels = dict(
    GAMES=("小游戏",22), GAME_TITLE=("小游戏",27), STORY=("小兔找月亮",25),
    RIDDLES=("听谜语",26), G_STOP=("停止",21), G_EXIT=("回桌面",22),
    AGAIN=("再听",22), CHOICE=("选一个，点一点",23), ROUTE=("小兔想找月亮，怎么去？",22),
    BOAT=("坐小船",26),TRAIL=("走小路",26), REROUTE=("再选",22),
    BOAT_END=("坐小船，水中一弯月",20),TRAIL_END=("走小路，树梢一弯月",20),
    MYSTERY=("?",92),QUESTION=("我是谁？",26), CLUE=("提示",22),REVEAL=("揭晓",22),
    ASK_AGAIN=("听谜面",21), NEXT_ROUND=("下一题",22), DONE=("玩好了",22),
    ASK0=("弯弯像小船，夜里挂天边",23),ASK1=("尾巴一摆，吐个泡泡",23),ASK2=("从天上来，在屋顶敲鼓",23),
    HINT0=("有时圆又亮，身边有星星",23), HINT1=("住在水里，穿着鳞片衣",23), HINT2=("滴答滴答，出门撑小伞",23),
    FACE_TIP=("点脸看字卡",19), TALKING=("在说话",20),
    CHOOSE=("选字",22),PREV_GROUP=("上一组",23),NEXT_GROUP=("下一组",23),
    PIC_ON=("配图：开",21),PIC_OFF=("配图：关",21),NOSAVE=("未保存",18),
    ROBOT=("小月芽",24),READY=("按住说话",19),LISTEN=("正在听",20),
    THINK=("想一想",20),READING=("朗读中",20),LOCAL=("离线字卡",19),
    ERROR=("请重试",19),TALK=("按住说",26),REPLAY=("听一听",26),
    NEXT=("下一个",23),MUSIC=("音乐",23),SONGS=("音乐盒",30),
    TITLE=("小月芽  ·  桌面机器人",22),BUILTIN=("月光小调",28),SD=("我的歌曲",28),
    PREV_TRACK=("上首",23), NEXT_TRACK=("下首",23), PLAY=("播放",24), PAUSE=("暂停",24),
    VOL=("音量",21),PREFS=("家长设置",28), BACK=("返回",21), PRISM=("棱镜模式",24),
    ROT=("旋转",22),MIRROR=("镜像",22), SIZE=("字大小",21),POSITION=("位置",21),
    NORMAL=("正向",22),MIRRORED=("镜像",22), ENTER=("进入棱镜",23),
    TIP=("双按 OK 退出棱镜模式",18), BRIGHT=("亮度",21),SET=("设置",19),
    ON=("开",20), OFF=("关",20),RESET=("居中",20),
    UNSUPPORTED=("音频格式不支持",20), NOAUDIO=("声音暂不可用",20), DEMO=("内置旋律",19),
    FLASH=("跟我读",20),BACK_TO_CARDS=("字卡",22),XIAOZHI=("小智",20),PAIR=("等待配对",19),
    BOOK_TITLE=("故事书签",22),BOOK_EXPLAIN=("记住上次读到哪",26),
    BOOK_LOCAL=("只存故事位置，不存聊天或声音",18),
    BOOK_OFF=("书签：关",23),BOOK_ON=("书签：开",23),
    BOOK_CLEAR=("清除进度",23),BOOK_EMPTY=("没有故事书签",20),
    BOOK_OFF_TIP=("关闭时不保存进度",20),BOOK_ERROR=("书签未保存",19),
    BOOK_FORK=("上次：选路线",22),BOOK_BOAT=("上次：坐小船",22),BOOK_TRAIL=("上次：走小路",22),
    BOOK_QUESTION=("接着读，还是从头来？",22),
    BOOK_CONTINUE=("继续故事",23),BOOK_RESTART=("重新开始",23),
    PRISM_SETUP=("棱镜校准",22),PRISM_GUIDE=("先用小窗调整方向和大小",21),
    SCREEN_BRIGHT=("屏幕亮度",21),MUTE=("静音",22),UNMUTE=("取消静音",21),
    STUDY_HOME=("认字",22),STUDY_TITLE=("认一认",30),STUDY_START=("从头认字",28),
    STUDY_RESUME=("接着学",28),STUDY_LEGACY=("拼音字卡",19),STUDY_FIND=("按范围找字",25),
    STUDY_FIND_SHORT=("找字",23),STUDY_STOP=("停一下",22),STUDY_NEXT=("下一个",25),
    STUDY_HINT=("看拼音",23),STUDY_HINT_AGAIN=("藏拼音",21),
    STUDY_BOOK=("学习书签",22),STUDY_LOC=("上次到第",22),STUDY_OF=(" / 1000",19),
    STUDY_ALL=("1000 个离线汉字",28),STUDY_NOTE=("前 120 个字可查看拼音",20),
    STUDY_TEXT_ONLY=("文字卡 · 无语音配图",20),STUDY_LOCAL_ONLY=("离线认字 · 不开麦",20),
    STUDY_EXPLAIN=("只记停在第几个字",25),STUDY_PRIVACY=("不存录音，也不判断学会没",20),
    STUDY_NO_PLACE=("还没有续学位置",22),STUDY_NOT_KEEP=("关掉时会清除位置",20),
    STUDY_CLEAR=("清除进度",23),STUDY_END=("到这里啦",21),
)
for k,(s,sz) in labels.items():
    sprite(k,s,sz)
# Pinyin is a deliberate visual-only starter. An unreviewed clip in the
# source manifest is a build-time error, never an icon or a fallback recording.
with (ROOT/"next/pinyin_content/pinyin.json").open(encoding="utf-8") as f:
    pinyin=json.load(f)
assert pinyin["schema_version"]==1
finals=pinyin["finals"]
expected="a o e i u ü".split()
marked="āáǎà ōóǒò ēéěè īíǐì ūúǔù ǖǘǚǜ".split()
assert [r["symbol"] for r in finals]==expected and [r["key"] for r in finals]==list("aoeiuv")
assert [r["tone"] for r in pinyin["tones"]]==[1,2,3,4]
points=[r["pitch_levels"] for r in pinyin["tones"]]
assert points==[[5,5],[3,5],[2,1,4],[5,1]]
for name,s,sz in [
    ("DESK","桌面",20),("DESK_TITLE","小月芽 · 应用桌面",27),("DESK_END","点一个应用来玩",20),
    ("APP_AI","小泽 AI",26),("APP_HAN","认字",26),("APP_PIN","拼音乐园",25),
    ("APP_GAME","小游戏",26),("APP_PLAYER","音乐盒",26),("APP_SETTINGS","设置",26),
    ("PIN_PICK","选韵母",20),("PIN_TIP","点韵母，看四声",21),("PIN_NOAUDIO","本版只看声调，不播放发音",19),
    ("PIN_NOEXAMPLE","这一组先看调号",21),("PIN_DEMO","声调示意",19),("PRISM_EXIT","双击 OK 回桌面",19),
    ("PREV_CARD","上一张",22)
]:
    sprite(name,s,sz)
for i,x in enumerate(finals):
    sprite(f"PIN_LETTER_{i}",x["symbol"],68)
for i,t in enumerate(pinyin["tones"]):
    sprite(f"PIN_TONE_{i}",t["label"],22)
for i,t in enumerate(pinyin["tones"]):
    sprite(f"PIN_CUE_{i}",t["cue"],19)
for i,x in enumerate(finals):
    sprite(f"PIN_MOUTH_{i}",x["mouth_cue"],19)
for i,x in enumerate(finals):
    assert len(x["cards"])==4
    for j,card in enumerate(x["cards"]):
        assert (card["id"],card["tone"],card["marked"])==(x["key"]+str(j+1),j+1,marked[i][j])
        assert card["clip"] is None,"Pending human pronunciation review; v0.1.6 ships no pinyin audio"
        sprite(f"PIN_MARK_{i*4+j}",card["marked"],138)
for i,x in enumerate(finals):
    for j,card in enumerate(x["cards"]):
        e=card["example"]
        if e is None:
            assert i==1
            sprite(f"PIN_EX_{i*4+j}","这一组先看调号",23)
        else:
            assert len(e["focus"])==1 and e["focus"] in e["word"]
            sprite(f"PIN_EX_{i*4+j}",f'{e["word"]}  「{e["focus"]}」{e["syllable"]}',23)
for j,card in enumerate(finals[-1]["cards"]):
    note=card["example"]["note"]
    sprite(f"PIN_U_NOTE_{j}",note,17)
data_head="#pragma once\n#include <stdint.h>\n"
data_head+="static const uint8_t mb_tone_n[4]={"+",".join(str(len(p)) for p in points)+"};\n"
data_head+="static const uint8_t mb_tone_levels[4][3]={"
data_head+=",".join("{"+",".join(str(v) for v in p)+"}" for p in points)+"};\n"

role_art=json.loads((ROOT/"next/character_motion/characters.json").read_text(encoding="utf-8"))
assert [d["id"] for d in role_art["characters"]]==["duck","dog","deer","rabbit","sloth","cat"]
for i,actor in enumerate(role_art["characters"]):
    sprite(f"ROLE_NAME_{i}",actor["name"],23)
for name,label,size in [
    ("ROLE_PICK_TITLE","换个角色",26),("ROLE_PICK","换角色",22),("ROLE_RETURN","回角色",22),
    ("ROLE_REDUCED","动效：舒缓",23),("ROLE_MOTION","动效：丰富",23),
    ("ROLE_TOUCH","点它打招呼",19),("ROLE_PLAY_BTN","动一动",24),
    ("ROLE_CHEER_BTN","庆祝",20),("ROLE_LEARN","听一听",25),
]:
    sprite(name,label,size)
for name,label,size in [
    ("APP_AQUARIUM","赛博鱼缸",25),("AQ_SETUP","棱镜",22),("AQ_TITLE","棱镜准备",26),
    ("AQ_GUIDE","方向和大小沿用设置里的棱镜校准",19),
    ("AQ_KEY_ONE","单按 OK 喂鱼，双按 OK 回桌面",22),
    ("AQ_KEY_TWO","先摆稳棱镜，不用触摸玻璃",20),("AQ_START","进入黑底棱镜",25),
    ("AQ_SCENE","换场景",19),("AQ_REEF","珊瑚小镇",19),("AQ_SUMMER","昭和夏日",19),
    ("AQ_BETTA","养斗鱼",20),("AQ_SCHOOL","回鱼群",20),
    ("AQ_DRAW","画条鱼",23),("AQ_HINT","鱼头朝右画，松手可以再添一笔",19),
    ("AQ_CLEAR","重画",21),("AQ_RELEASE","放入鱼缸",22),
    ("AQ_FEED","喂一喂",25),("AQ_RESUME","继续",24),
    ("AQ_SOFT","动效：舒缓",20),("AQ_LIVELY","动效：丰富",20),
    ("MASK_NAME","小泽机器人",25),("MASK_PREPARE","准备收音",20),
    ("MASK_TAP","轻点脸，唤出操作",19),("MASK_PLAY","逗一逗",24),("MASK_ONLY","摸摸头，眨眨眼",18),
]:
    sprite(name,label,size)
for i,s in enumerate(("未连接","没找到 TF 配置","配置格式不对","正在接入","Wi-Fi 已连接","未连上，请检查","未识别 TF 卡","TF 卡读取失败","断开未确认")):
    sprite(f"NET_STATE_{i}",s,20)
for i,s in enumerate(("未开启","暂不能开启","待连接","正在验证","语音通道已验证","连接未通过")):
    sprite(f"HOST_STATE_{i}",s,20)
for name,s,sz in [
    ("NET_TITLE","联网",27),("NET_WIFI","无线网络",22),("NET_HOST_NAME","官方小智",22),
    ("NET_CONNECT","连接 TF 配置",22),("NET_DISCONNECT","断开 Wi-Fi",22),
    ("NET_HOST_ON","开启小智",23),("NET_HOST_OFF","关闭小智",23),("NET_BIND","开始绑定",23),
    ("NET_FORGET","忘记网络",21),("NET_PORTAL","小智控制台：xiaozhi.me",18),("NET_WORK","正在处理",18),
    ("BIND_FETCH","正在获取绑定信息",18),("BIND_PROBE","正在验证语音通道",18),
    ("BIND_TIMEOUT","验证超时，请重试",18),("BIND_CANCEL","取消绑定",22),
    ("BIND_WAIT","请在手机上完成绑定",18),("BIND_STOP","取消验证",22),
    ("NET_PARENT","家长确认",26),("NET_CONFIRM","确认",23),("SYS_HELP","使用帮助",24),
    ("NET_FORGET_HELP","清除已保存的网络和小智连接",21),("NET_FORGET_FILE","不会删除 TF 上的文件，也不注销账号",19),
    ("NET_REBOOT","重启后自动尝试连接",20),("NET_CONSENT_ONE","绑定后打开小泽会用设备标识恢复连接",18),
    ("NET_CONSENT_TWO","默认进入小泽就收音，识别到说话后发送",20),("NET_CONSENT_THREE","先由成人试用，不上传孩子信息",20),
    ("NET_HELP_NET","配网与绑定分开",22),("NET_HELP_TF","TF 根目录放 moonbud.json",19),
    ("NET_HELP_BIND","2.4 GHz；连 Wi-Fi 后再点开始绑定",18),
    ("NET_HELP_SOUND","声音太小时",22),("NET_HELP_HINT","检查静音和音量百分比",19),
    ("NET_HELP_TEXT","认字为离线文字卡，不播放声音",19),
    ("NET_HELP_OPTIC","退出棱镜",22),("NET_HELP_EXIT","连续短按实体 OK 两次回桌面",20),
    ("NET_HELP_WAKE","屏幕熄灭时，先短按一下唤醒",19),
    ("NET_ENTRY","联网",21),("NET_CHAT_IDLE","打个招呼",23),
    ("CHAT_POPUP","小智显示的字",25),("CHAT_CLOSE","回对话",24),
]:
    sprite(name,s,sz)
for name,label,size in [
    ("TV_APP","电视直播",24),("TV_EMPTY","还没有频道",27),
    ("TV_INVALID","电视配置有误",26),("TV_OFF","选好频道，再点播放",24),
    ("TV_WIFI","正在连接家中 Wi-Fi",24),("TV_CONNECT","正在连接电脑",25),
    ("TV_BUFFER","正在缓冲",25),("TV_DISCONNECTED","直播已断开",25),
    ("TV_SOURCE","频道未配置或暂无信号",24),("TV_FORMATNET","请检查家庭网络",25),
    ("TV_FORMAT","直播格式不匹配",25),("TV_DEVICE","声音或画面暂不可用",24),
    ("TV_PREV","上一台",23),("TV_NEXT","下一台",23),("TV_STOP","停止",24),
    ("TV_RETRY","重试",24),("TV_MUTE","静音",15),
    ("TV_NOTE","需在家中电脑开启 MoonTV",18),
    ("TV_CHECKPC","请检查电脑端频道与转码服务",18),
    ("TV_CHECKWIFI","电脑和本机须在同一家庭网络",18),
    ("TV_CHECKHW","请退出后重新打开电视",18),
    ("TV_RELOAD","电视配置已改动",25),
    ("TV_CARD","请检查 TF 卡上的 mbtv.json",20),
    ("TV_REBOOT","保存后重新启动设备",19),
]:
    sprite(name,label,size)
for code in range(33,127):
    # Keep labels within the 240-pixel centre area even for wide aliases.
    sprite("TV_ASCII_"+str(code),chr(code),14)
    if code==92: rows[-1]+=" [backslash]"


for name,label,size in [
    ("WIFI_SCAN","扫描 Wi-Fi",23),("WIFI_TF","使用 TF 配置",20),
    ("WIFI_SCAN_TITLE","选择无线网",24),("WIFI_SCANNING","正在扫描 2.4 GHz…",23),
    ("WIFI_SCAN_NOTE","请选择要连接的 2.4 GHz 网络",19),
    ("WIFI_EMPTY","没有找到可连接的网络",23),("WIFI_BUSY","无线设备正忙，请稍后重试",22),
    ("WIFI_FAIL","扫描失败，请重试",22),("WIFI_TIMEOUT","扫描超时，请重试",22),
    ("WIFI_PREV","上一页",21),("WIFI_NEXT","下一页",21),("WIFI_REFRESH","重新扫描",22),
    ("WIFI_PASS_TITLE","输入密码",24),("WIFI_PASS_HINT","8–63 位，大小写区分",19),
    ("WIFI_NOT_SAVED","密码不会保存，返回会清空",19),("WIFI_ENTER_PASS","Wi-Fi 密码",20),
    ("WIFI_LOWER","abc",21),("WIFI_UPPER","ABC",21),("WIFI_NUM","123",21),
    ("WIFI_SYM","符号",20),("WIFI_DEL","删",21),("WIFI_SPACE","空格",20),
    ("PET_MENU","陪伴",22),("PET_TITLE","小泽的日常",25),("PET_BOND","亲密度",22),
    ("PET_FEED","喂一口",24),("PET_FULL","吃饱啦",23),("PET_TREAT","小饼干",21),
    ("PET_WAKE","语音唤醒",22),("PET_WORD","说「你好小智」叫醒我",20),
    ("PET_NOTE","仅在小泽页面本地听唤醒词",18),
    ("PET_PRIVACY","唤醒词只在本机识别",18),
    ("PET_LISTEN","本地唤醒",17),("PET_FAIL","唤醒不可用，请重试",18),
    ("PET_CUDDLE","摸摸我吧",20),("PET_HELLO","我在呀",21),
    ("PET_YUM","真好吃",20),("PET_PLAY","陪我玩吧",20),
    ("XZ_TITLE","小智",26),("CHAT_CONT","连续对话",23),("CHAT_NEXT","请接着说",20),
    ("CHAT_AUTO","进入小泽自动听",22),("CHAT_BEGIN","开始对话",22),("CHAT_CHECK","重新验证",22),
    ("CHAT_CONNECT","连接中",20),("CHAT_NOT_READY","请在设置中连接小智",19),
    ("CHAT_ISSUE_0","连接正常",18),("CHAT_ISSUE_1","获取配置失败，请重试",18),
    ("CHAT_ISSUE_2","语音连接失败，请检查网络",18),("CHAT_ISSUE_3","语音握手未通过，请重新验证",18),
    ("CHAT_ISSUE_4","授权失效，请重新验证",18),("CHAT_ISSUE_5","语音发送失败，请重试",18),
    ("CHAT_ISSUE_6","没收到语音回复，请重试",18),("CHAT_ISSUE_7","语音播放失败，请重试",18),
    ("CHAT_ISSUE_8","收音失败，请重试",18),("CHAT_ISSUE_9","请在手机上完成绑定",18),
    ("CHAT_ISSUE_10","回复中断，可以再问一次",18),("CHAT_ISSUE_11","没听清，请再说一次",18),
    ("CHAT_CONNECTING","正在连接",23),
    ("CHAT_NOTE","回答后自动听下一句，静候 30 秒结束",18),
    ("CAP_LISTEN","正在听",27),("CAPTION_PREF","显示对话字幕",22),
    ("CAPTION_YOU","你",17),("CAPTION_XZ","小泽",17),
    ("CHAT_MANUAL","每次按住说，松开发送",18),("XZ_NEED_WIFI","请先在设置里联网",19),
    ("WIFI_OPTIONS","更多选项",18),("WIFI_PICK","选择 2.4 GHz 网络",19),
    ("NE_OPEN","网易云",22),("NE_TITLE","网易云音乐",25),("NE_SCAN","用网易云音乐 App 扫码",22),
    ("NE_CONFIRM","已扫码，请在手机上确认",22),("NE_GET","正在获取二维码",23),
    ("NE_FETCH","正在读取每日推荐",23),("NE_OFF","请先在设置里连接 Wi-Fi",21),
    ("NE_EXPIRED","二维码已过期",23),("NE_FAIL","暂时无法连接网易云",22),
    ("NE_EMPTY","暂时没有推荐歌曲",22),("NE_RETRY","重新获取",22),("NE_LOGIN","扫码登录",22),
    ("NE_LEAVE","退出登录",20),("NE_DAILY","每日推荐",25),("NE_LOADING","正在缓冲",20),
    ("NE_BLOCKED","这首歌暂时无法播放",20),("NE_GO","开始播放",22),
    ("NE_SESSION","插入 TF 卡可加密保存登录",18),("NE_PLAYING","播放中",20),
    ("NE_PAUSED","已暂停",20),("NE_AGAIN","重新登录",22),("NE_STOPPED","播放结束",20),
    ("NE_INVALID","登录已失效，请重新扫码",21),("NE_NOW","继续播放",21),
    ("WIFI_CANCEL","取消",22),("WIFI_CONNECT","连接",22),("WIFI_DONE","完成",22),
    ("WIFI_JOIN_TITLE","连接无线网",24),("WIFI_JOIN_WAIT","正在连接无线网络",23),
    ("WIFI_JOIN_FAIL","连接超时，请重试",22),
    ("WIFI_NO_AP","未找到热点，请检查 2.4 GHz 信号",20),
    ("WIFI_AUTH","认证未通过，请核对密码或加密方式",20),
    ("WIFI_SECURITY","加密方式不兼容，请检查路由器",20),
    ("WIFI_FULL","热点连接数已满",22),("WIFI_IP_FAIL","未能获取 IP，请检查路由器",21),
    ("WIFI_DROP","无线连接中断，请靠近热点重试",20),
    ("WIFI_DRIVER","无线网络启动失败，请重试",21),
    ("WIFI_DENIED","热点列表已失效，请重新扫描",21),
    ("WIFI_IP_WAIT","已接入，正在获取 IP",22),
    ("WIFI_TF_MISSING","请检查卡根目录的 moonbud.json",18),
    ("WIFI_TF_FIELDS","请核对 wifi_ssid 和 wifi_password",18),
    ("WIFI_TF_CARD","请检查 TF 卡及 FAT32 格式",18),
    ("WIFI_JOIN_NOTE","返回后可重新扫描并输入密码",18),
    ("WIFI_JOIN_OK","Wi-Fi 已连接",25),("WIFI_XZ_NEXT","网络已保存，开机自动连接",19),
    ("WIFI_RETRY","返回重试",22),("WIFI_CLIP","…",19),("WIFI_FALLBACK","□",19),
    ("WIFI_HELP_PICK","扫描 Wi-Fi，在屏幕输入密码",19),
    ("WIFI_HELP_TF","使用 TF 后，开机自动读卡",18),
]:
    sprite(name,label,size)
for code in range(33,127):
    sprite("WIFI_ASCII_"+str(code),chr(code),22)
    if code==92:rows[-1]+=" [backslash]"

starts=[0,120,*range(240,1000,100),1000]
for b,(begin,end) in enumerate(zip(starts,starts[1:])):
    prefix = "拼音 " if b==0 else "生活 " if b==1 else ""
    sprite(f"STUDY_BAND_{b}",f"{prefix}{begin+1}-{end}",21)

# Check the single-codepoint catalog against the pinned font's actual Unicode
# cmap, not Pillow's non-empty .notdef image. Only format 12 is needed for this
# exact OT font. ID order of the rich bank, voice MCP and prism stays unchanged.
def cmap12(raw):
    ntable=struct.unpack_from(">H",raw,4)[0]
    directory=struct.iter_unpack(">4sIII",raw[12:12+16*ntable])
    _,_,cmap,nbytes=next(rec for rec in directory if rec[0]==b"cmap")
    records=struct.unpack_from(">H",raw,cmap+2)[0]
    for plat,enc,off in struct.iter_unpack(">HHI",raw[cmap+4:cmap+4+8*records]):
        sub=cmap+off
        if (plat==0 or (plat,enc)==(3,10)) and struct.unpack_from(">H",raw,sub)[0]==12:
            size,_,count=struct.unpack_from(">III",raw,sub+4)
            assert size==16+12*count and off+size<=nbytes
            groups=list(struct.iter_unpack(">III",raw[sub+16:sub+size]))
            gstarts=[g[0] for g in groups]
            def nonzero(ch):
                code=ord(ch)
                i=bisect_right(gstarts,code)-1
                return i>=0 and code<=groups[i][1] and groups[i][2]+code-groups[i][0]!=0
            return nonzero
    raise ValueError("Expected Unicode format 12 in the pinned Noto font")

with (ROOT/"components/voice_learning/catalog/supplemental_hanzi.tsv").open(encoding="utf-8",newline="") as f:
    table=list(csv.reader(f,delimiter="\t"))
assert table[0]==["id","hanzi"] and len(table)==881, "Expected 880 reviewed catalog entries"
extra=[]
for i,row in enumerate(table[1:],120):
    assert len(row)==2 and row[0]==str(i) and len(row[1])==1 and 0x4E00<=ord(row[1])<=0x9FFF,row
    extra.append(row[1])
assert len(set(glyphs+"".join(extra)))==1000
in_font=cmap12(font_path.read_bytes())
assert all(in_font(c) for c in glyphs+"".join(extra)+"".join(marked)+"ü"), "Some catalog or pinyin glyphs are not in the pinned font"
# Small additions for names on nearby networks, not extra study cards.
ssid_added=sorted(c for c in set("网络無線網絡无线热点熱點路由器家中客厅卧室厅臥廳書房会议办公室辦辦公室會議楼层樓層宾馆旅店賓館酒店咖啡测试測試访客訪客连線連接临时臨時公共宿舍宽带寬帶手机手機校园校園宽频寬頻公司研发研發实验實驗室")-set(glyphs+"".join(extra)) if in_font(c))
# One baseline and one native size for streaming text. Shrinking 312px
# study cards independently gave different stroke weights inside one word.
common={bytes([hi,lo]).decode("gb2312",errors="ignore")
        for hi in range(0xb0,0xf8) for lo in range(0xa1,0xff)}
symbols="｡◕＿ヽ‿ﾉﾟ，。！：；？、（）《》“”‘’·…—｜【】～〈〉「」『』〔〕＋－＝／＃＆％＠￥℃°×÷★☆♥♡♪♫→←✓•–‐‑▶〇ü"+"".join(marked)
latin={chr(cp) for cp in range(33,127)}|{chr(cp) for cp in range(192,256)}
text_chars=sorted(c for c in common|set(ssid_added)|set(glyphs)|set("".join(extra))|set(symbols)|latin|set("연애의조건")
                  if c and in_font(c))
assert len(common-{""})==6763
text_font=face(20)
_,asc,_,desc=text_font.getbbox("田")
text_y=(32-asc-desc)//2
advances=[]
for i,c in enumerate(text_chars):
    width=24 if ord(c)>=0x3000 else 28
    im=Image.new("L",(width,32))
    advance=round(text_font.getlength(c))
    ImageDraw.Draw(im).text(((width-advance)//2,text_y),c,font=text_font,fill=255)
    bounds=im.getbbox()
    assert bounds and bounds[0]>0 and bounds[1]>0 and bounds[2]<width and bounds[3]<32,(c,bounds)
    advances.append(advance+1)
    # Remove transparent margins symmetrically, never resize the glyph.
    half_w=(max(width//2-bounds[0],bounds[2]-width//2)+1)&~1
    half_h=max(16-bounds[1],bounds[3]-16)
    tile=im.crop((width//2-half_w,16-half_h,width//2+half_w,16+half_h))
    offset=len(atlas)
    raw=packed(tile)
    assert len(raw)*4==tile.width*tile.height and any(raw),c
    raw_atlas.update(raw)
    atlas.extend(raw)
    rows.append("    {%d, %d, %d}, // U+%04X"%(offset,tile.width,tile.height,ord(c)))
    indices.append("    MB_TEXT_%d = %d,"%(i,len(rows)-1))
print("Dynamic text:",len(text_chars),"characters, 20px Noto, common baseline")
sprite("NE_EXPERIMENT","实验功能，扫码尚未实测",18)
sprite("NE_QR_FAIL","没有取到登录二维码",22)
sprite("NE_TV","电视直播",19)
for name,s,size in [
    ("RADIO","收音机",23),("PODCAST","儿童播客",22),("RADIO_LIVE","直播中",19),
    ("RADIO_PREV","上一台",21),("RADIO_NEXT","下一台",21),("FEED_PREV","上一集",21),("FEED_NEXT","下一集",21),
    ("POD_BACK","后退 15 秒",21),("POD_FORWARD","快进 15 秒",21),
    ("FEED_LOADING","正在读取最新节目",22),("MEDIA_LIST","节目单",21),("MEDIA_BACK","回到播放",20),
    ("MEDIA_ERROR","暂时无法播放，请重试",20),("MEDIA_RETRY","重新加载",21),("RADIO_STOP","停止",22),
    ("FEED_LIST","喜马拉雅 · 3–6 岁精选",20),("RADIO_LIST","选择电台收听",20),("MEDIA_PLAY","点节目播放",20),
    ("FEED_BED","睡前",17),("FEED_SCI","科普",17),
    ("AR_MERGE","星光 2048",24),("AR_SNAKE","贪吃蛇",24),("AR_PAIRS","翻翻配对",24),
    ("AR_MERGE_TIP","滑动合并相同数字",18),("AR_SNAKE_TIP","滑动出发和转向",18),
    ("AR_PAIRS_TIP","找到相同的图案",18),("AR_WIN","挑战成功",26),("AR_OVER","本局结束",26),
    ("AR_PAUSED","已暂停",24),("AR_RESTART","重新开始",20),("AR_STEPS","步数",19),
    ("JUMP","跳一跳",27),("JUMP_HINT","按住蓄力，松手起跳",20),("JUMP_START","开始游戏",22),
    ("JUMP_SCORE","得分",20),("JUMP_BEST","最高",20),("JUMP_RETRY","再来一局",23),
    ("JUMP_OVER","没跳上去",25),("JUMP_TIP","落在中心得双分",18),("JUMP_PRESS","按住跳跃",23)]:
    sprite(name,s,size)
sprite("RADIO_SLEEP","定时",19)
for i,s in enumerate(("经典老歌","轻松旋律","粤语音乐","城市资讯","电子音乐","财经资讯")):
    sprite("STATION_"+str(i),s,17)
for i,s in enumerate(("怀旧音乐","清晨音乐","两广之声","羊城交通","静谧电子乐","第一财经")):
    sprite("RADIO_"+str(i),s,23)
sprite("POD_PREV","上一类",20)
sprite("POD_NEXT","下一类",20)
for i,s in enumerate(("网易云音乐","收音机","喜马拉雅","认字","拼音乐园","赛博鱼缸","网易云播客")):
    sprite("PHONE_APP_"+str(i),s,21)
for i,s in enumerate(("小泽 AI","音乐盒","小游戏","设置")):
    sprite("PHONE_DOCK_"+str(i),s,18)
sprite("PHONE_HOME","小月芽",19)
sprite("PHONE_KIDS","听一听",19)
sprite("XZ_REMEMBERED","已记住，打开小泽后连接",18)
sprite("NE_PODS","网易云播客",23)
sprite("NE_POD_EMPTY","还没有订阅专辑",20)
sprite("IMM_ENTRY","熏听",21)
sprite("IMM_SETUP","熏听设置",22)
sprite("IMM_START","开始熏听",23)
sprite("IMM_DONE","熏听结束",19)
sprite("IMM_CHANGE","换一集",18)
sprite("IMM_PLAYMODE","播放方式",18)
sprite("IMM_TIMER","定时停止 · 暂停也计时",18)
for i,s in enumerate(("顺序听","列表循环","单集循环")):
    sprite("IMM_MODE_"+str(i),s,20)
for i,s in enumerate(("15 分钟","30 分钟","60 分钟")):
    sprite("IMM_TIME_"+str(i),s,20)
for i,s in enumerate(["睡前故事","科学启蒙","亲子绘本","恐龙世界","成长与安全","儿歌与英语"]):
    sprite("GROUP_"+str(i),s,22)
for i,s in enumerate(["温馨睡前故事","儿童睡前故事","晚安妈妈","奇妙科学小故事","科学百科故事","科普智慧故事","多纳百科绘本","获奖绘本故事","经典绘本故事","小鸡球球成长绘本","恐龙宝宝睡前故事","恐龙王国大百科","小泼猴和恐龙朋友","动物萌宝好习惯","蓝蓝的安全超能力","小瓶子情商启蒙","奇奇情商故事","儿歌大全","早教儿歌三百首","英文儿歌磨耳朵","英文字母儿歌"]):
    sprite("FEED_"+str(i),s,21)
sprite("NE_SAVED","网易云 · 已保存",20)
sprite("NE_TEMP","网易云 · 临时登录",19)
sprite("NE_ERASE_ERR","退出失败，请重试",19)
sprite("NE_TIMER","定时关闭",19)
sprite("NE_FISH","赛博鱼缸",19)
sprite("NE_GUEST","免登录听歌",23)
sprite("NE_LIMIT","仅播放网易云允许游客收听的歌曲",18)
sprite("TF_AUTO","已记住 TF 配置，开机自动读卡",19)
sprite("THEME_WARM","切换暖光庭院",20)
sprite("THEME_NIGHT","切换月夜",20)
sprite("GLASS_AI","小泽 AI",25)
sprite("PANEL_TITLE","控制中心",24)
sprite("POWER_TITLE","电量",21)
sprite("LINK_TITLE","网络",21)
sprite("SHADE_CLOSE","上滑收起",19)
sprite("BAT_NONE","未检测到电池",18)
for i,s in enumerate(("每日推荐","我喜欢的音乐","我的歌单","搜索歌曲","热歌榜","新歌榜","飙升榜","原创榜","歌单曲目","私人 FM","我的播客","播客节目","布鲁伊","布鲁伊选集")):
    sprite("NE_SRC_"+str(i),s,21)
for i,s in enumerate(("顺序播放","列表循环","单曲循环","随机播放")):
    sprite("NE_MODE_"+str(i),s,19)
for key,s in [("LIB","音乐库"),("QUEUE","播放列表"),("FIND","搜索"),("INPUT","输入歌名或歌手的拼音、英文或数字"),
              ("BUSY","正在获取列表"),("NONE","没有找到歌曲或歌单"),("LOADERR","加载失败，请重试"),
              ("AUDIOERR","播放中断，请重试"),("SEARCHING","正在搜索"),("OUT","退出登录"),("PICK","点歌名播放")]:
    sprite("NE_"+key,s,18 if key=="INPUT" else 21)
study_offset=len(atlas)
study_tile=128
study_stride=study_tile*study_tile//4
study_offsets=[]
glyph_images=set()
for c in extra:
    w,h,im=sized(c,114,study_tile)
    r=packed(im)
    assert len(r)==study_stride and any(r) and r not in glyph_images,(c,w,h)
    glyph_images.add(r)
    raw_atlas.update(r)
    study_offsets.append(len(atlas))
    add_tile(r)
head = """// Generated by tools/glyphs.py. Font artwork: Noto Sans CJK SC Bold, SIL OFL 1.1.
#pragma once
#include <stdint.h>
typedef struct { uint32_t offset; uint16_t w,h; } mb_sprite_t;
enum {
""" + "\n".join(indices) + "\n    MB_COUNT = %d, MB_DECK = %d, MB_ATLAS_BYTES = %d\n};\n"%(len(rows),len(cards),len(atlas))
head += f"enum {{ MB_STUDY_ATLAS_OFFSET = {study_offset}, MB_STUDY_ATLAS_TILE = {study_tile}, MB_STUDY_ATLAS_STRIDE = {study_stride}, MB_STUDY_ATLAS_ADDITIONS = {len(extra)} }};\n"
head += f"enum {{ MB_UI_OFFSET = {ui_offset}, MB_TILE_BYTES = {312*312//4} }};\n"
head += f'#define MB_RAW_ATLAS_SHA256 "{raw_atlas.hexdigest()}"\n'
head += "static const uint32_t mb_study_offsets[] = {\n"
for i in range(0,len(study_offsets),12):
    head += "    "+", ".join(map(str,study_offsets[i:i+12]))+",\n"
head += "};\n"
head += "static const mb_sprite_t mb_sprites[MB_COUNT] = {\n"+"\n".join(rows)+"\n};\n"
head += "static const char *const mb_hanzi[MB_DECK] = {\n    "+", ".join('"'+c[0]+'"' for c in cards)+"\n};\n"
head += "enum { MB_GROUPS = %d, MB_SLOTS = 12 };\n"%len(groups)
head += "static const uint8_t mb_order[MB_DECK] = {"+",".join(str(glyphs.index(g)) for g in ordered)+"};\n"
head += "static const uint8_t mb_slot[MB_DECK] = {"+",".join(str(ordered.index(g)) for g in glyphs)+"};\n"
# Unicode lookup and layout advances refer to the same sorted alphabet.
ssid_codes=[(ord(c),i) for i,c in enumerate(text_chars)]
head+="static const uint8_t mb_text_width[]={\n"
for i in range(0,len(advances),32):
    head+="    "+",".join(map(str,advances[i:i+32]))+",\n"
head+="};\n"
head += "static const uint16_t mb_wifi_unicode[][2] = {\n"
for i in range(0,len(ssid_codes),10):
    head += "    "+",".join("{%d,%d}"%p for p in ssid_codes[i:i+10])+",\n"
head += "};\n"
(ROOT/"main/pinyin_data.h").write_text(data_head,encoding="ascii")
(ROOT/"main/glyphs.h").write_text(head,encoding="utf-8")
(ROOT/"main/glyphs.bin").write_bytes(atlas)
print(f"{len(cards)} enriched + {len(extra)} text-only glyphs verified in Noto cmap; {len(rows)} sprites and {len(atlas)} bytes. SHA256={hashlib.sha256(atlas).hexdigest()}")
