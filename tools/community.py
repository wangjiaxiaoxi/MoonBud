"""Package only the dedicated community build, never a device readback."""
from pathlib import Path
import hashlib, shutil, subprocess, sys, zipfile
from PIL import Image

root = Path(__file__).resolve().parents[1]
subprocess.run([sys.executable, str(root/'tools/validate.py'), '--community'], check=True)
version = (root/"main/version.h").read_text().split('"')[1]
name = f'MoonBud-{version}-community'
out = root/'dist'/name
out.mkdir(parents=True, exist_ok=True)
image = out/(name+'.bin')
shutil.copyfile(root/'.sdk/hubbuild/moonbud-merged.bin', image)
digest = hashlib.sha256(image.read_bytes()).hexdigest()
checksum = out/'SHA256.txt'
checksum.write_text(f'{digest}  {image.name}\n', encoding='ascii')
info = out/'README.md'
info.write_text(f"""# MoonBud 小泽 · 月夜与暖光双主题 AI 桌宠

适配微雪 ESP32-S3-Touch-AMOLED-2.16，480 × 480，16 MB Flash，8 MB PSRAM。社区体验版 {version}-community。默认月夜，可选暖光庭院。

[开源项目主页](https://github.com/wangjiaxiaoxi/MoonBud) · 安装前请核对包内 SHA256.txt。

## 本版更新

本版面向中国大陆，支持 2.4 GHz 信道 1–13。扫描后按信号显示最多 40 个不同的加密网络。未列出的网络可点「手动添加」输入英文、数字和符号组成的网络名。支持 WPA2 个人版、WPA3 个人版及兼容的混合模式。

本版更新了在线音乐、播客和儿童音频的图标与名称。井字棋支持人机、双人和悔棋。设置右下角显示版本号，顶部可检查签名更新。旧单分区设备需要先通过 USB 安装双分区版本。社区整合镜像会清空原设置，保留设置迁移请先阅读对应版本源码里的 README。在线升级需要 GitHub 最新 Release 提供同通道的签名附件。

小泽支持边说边传、短句停顿保护、连续对话空转写重听一次。思考或回复时轻点脸部打断。机器人下方显示麦克风输入强度。对话中可以说「小泽，声音小一点」「小泽，打开鱼缸」等完整指令，依赖云端转写。社区版不含离线唤醒词模型。开启自动聆听后进入对话页即可说话。

从顶部下拉点「锁屏」，或播放时静置 1 分钟，进入锁屏播放器。2 分钟无操作自动熄屏，音频继续。轻触亮屏，点封面打开播放器，上滑回到原页面。播客支持前后跳 15 秒，社区版使用本地绘制的唱片或编号，不下载在线封面。

播放在线音乐、播客、儿童音频或收音机时，从底边中央上滑回桌面继续听。点迷你播放器的标题返回播放页，也可以下拉控制播放。打开小泽 AI 或电视时会停止后台音频。

点桌面时间旁的时钟图标查看最近 8 条播放记录。联网后点选歌曲或节目可从上次保存的位置继续，电台返回直播。历史保存在本机，可手动清空。长节目定位可能需要等待，突然断电可能丢失最近约一分钟的进度。

左右滑动切换两屏桌面，从顶部下拉调节音量和亮度。在家长设置中可切换暖光庭院与月夜主题。试试触碰鱼缸里的斗鱼，或打开小游戏和识字卡。联网后可体验小泽语音对话、音乐歌词、儿童播客与定时熏听。社区版用编号替代预装播客封面。

## 安装前必读

仅限上述型号。先备份原固件和设置，断电取出私人 TF 卡。使用 ESP32-S3 整合镜像，烧录起始地址 0x0。此操作覆盖原系统和设置区，会清除本机网络及登录记录。不要将整合镜像写入应用地址。烧录完按复位键。

## 联网与隐私

首次使用可离线体验。由家长在设置中连接 2.4 GHz Wi-Fi。小泽使用第三方语音服务，需要家长启用和绑定，使用时语音会发送给服务端。音乐账号登录可选，持久保存需可写 TF 卡，请妥善保管卡和设备。转让前退出账号并清除个人配置。

本项目由社区开发，与微雪及内容平台无官方隶属关系。在线内容受网络、服务接口、地区和账号权限影响。儿童音频仅提供精选公开节目入口，不支持账号同步。未附带歌曲、节目音频或会员权限。

固件使用 ESP-IDF、微雪板级支持包、乐鑫组件及 Noto Sans CJK 字形。第三方许可请见 THIRD_PARTY.txt。交互参考 [Passport OS](https://github.com/manchunx7-bit/passport-os) 和 [同型号多媒体项目](https://github.com/iceyou2021/Waveshare-ESP32-S3-Touch-AMOLED-2.16-Multimedia-Play)。
""", encoding='utf-8')
licenses = [root/'.sdk/esp-idf-v5.5.4/LICENSE', root/'.sdk/refs/FONT_LICENSE',
            root/'managed_components/lvgl__lvgl/LICENCE.txt']
licenses += sorted((root/'managed_components').glob('*/LICENSE*'))
notice = out/'THIRD_PARTY.txt'
with notice.open('w', encoding='utf-8') as stream:
    for path in licenses:
        title = 'Noto Sans CJK SC Bold' if path.name=='FONT_LICENSE' else path.parent.name
        stream.write('\n==== '+title+' ====\n'+path.read_text(encoding='utf-8')+'\n')
files = [info, notice, checksum, image]
# Generate screenshots from this build's community renderer, never from standard docs.
subprocess.run([shutil.which("pwsh") or "powershell", "-NoProfile", "-File", str(root/"tests/run.ps1"), "-Community"], cwd=root, check=True)
screens = {
    "launcher": ("launcher", "launcher2"),
    "wifi": ("wifi_list", "wifi_list_warm", "wifi_named", "wifi_scanning"),
    "audio": ("ne_landing_online", "ne_bluey", "podcast_list", "ne_episode"),
    "courtyard": ("court_home", "court_radio"),
    "courtyard-controls": ("court_ai", "court_song", "court_shade", "court_settings"),
    "mini": ("mini_night", "mini_warm", "recent_night", "recent_warm"),
    "listen": ("lock_night", "lock_warm"),
    "xiaoze-voice": ("meter_night", "meter_warm", "interrupt_night", "interrupt_warm"),
    "version": ("settings", "version_warm"),
    "tic-tac-toe": ("games", "ttt_win", "ttt_warm"),
}
for stem, keys in screens.items():
    cols = 3 if len(keys) == 3 else 2
    sheet = Image.new("RGB", (480*cols, 480*(len(keys)//cols)))
    for i, key in enumerate(keys):
        raw = (root/".sdk/check"/(key+".raw")).read_bytes()
        assert len(raw) == 480*480*2
        screen = Image.frombytes("RGB", (480,480), raw, "raw", "BGR;16", 0, 1)
        sheet.paste(screen, (480*(i%cols),480*(i//cols)))
    preview = out/(stem+".png")
    sheet.save(preview)
    files.append(preview)
# Also export single-screen images for community forms with square previews.
square = out/"previews"
square.mkdir(exist_ok=True)
for key in ("launcher", "court_home", "wifi_list", "ne_landing_online", "ne_bluey", "podcast_list", "meter_night", "lock_night", "recent_warm", "ttt_win", "settings"):
    raw = (root/".sdk/check"/(key+".raw")).read_bytes()
    Image.frombytes("RGB", (480,480), raw, "raw", "BGR;16", 0, 1).save(square/(key+".png"))
draft = root/"docs/community-draft.md"
payload = image.read_bytes()
for term in ("网易", "喜马拉雅", "布鲁伊", "小智"):
    assert term.encode() not in payload, term
    for page in (draft, info, root/"main/glyphs.h", root/"main/xm_phone.html"):
        assert term not in page.read_text(encoding="utf-8"), (page.name,term)
with zipfile.ZipFile(out.parent/(name+'.zip'), 'w', zipfile.ZIP_DEFLATED) as archive:
    for path in files:
        archive.write(path, path.name)
with zipfile.ZipFile(out.parent/(name+'.zip')) as archive:
    assert archive.testzip() is None and archive.read(image.name)==image.read_bytes()
print(image.name, digest)
