"""Make a local, credential-free, ready-to-test release. No live device I/O."""
from pathlib import Path
import json,zipfile,hashlib,subprocess,sys
base=Path(__file__).resolve().parents[1]
subprocess.run([sys.executable,str(base/'tools/validate.py')],check=True)
# A family may have edited the local example. Do not inspect or package it.
sample=dict(xiaozhi_enabled=False,wifi_ssid="",wifi_password="",ota_url="https://api.tenclass.net/xiaozhi/ota/")
blank_ai=(json.dumps(sample,indent=2)+'\n').encode('utf-8')
tv=dict(enabled=False,wifi_ssid='',wifi_password='',host='',port=8754,channels=[])
blank_tv=(json.dumps(tv,indent=2)+'\n').encode('utf-8')
settings=(base/'sdkconfig').read_text(encoding='utf-8')
assert "CONFIG_VL_BRIDGE_ENABLE=y" not in settings, "Cannot package a private build"
members={}
for image in ("update","tic-tac-toe","version"):
    members["docs/"+image+".png"]=base/"docs"/(image+".png")
members['docs/xiaoze-voice.png']=base/'docs/xiaoze-voice.png'
members['docs/listen.png']=base/'docs/listen.png'
members['docs/mini.png']=base/'docs/mini.png'
members['docs/podcast-controls.png']=base/'docs/podcast-controls.png'
members['docs/xm-library.png']=base/'docs/xm-library.png'
members['docs/xiaoze-role.txt']=base/'docs/xiaoze-role.txt'
members['docs/netease-library.png']=base/'docs/netease-library.png'
members['docs/netease-podcasts.png']=base/'docs/netease-podcasts.png'
members['docs/netease-bluey.png']=base/'docs/netease-bluey.png'
for name in ('courtyard.png','courtyard-controls.png'):
    members['docs/'+name]=base/'docs'/name
members['docs/moon-controls.png']=base/'docs/moon-controls.png'
members['docs/arcade.png']=base/'docs/arcade.png'
members['docs/lyrics.png']=base/'docs/lyrics.png'
for name in ('betta.gif','reef.png','summer.png','aq_betta.png'):
    members['docs/'+name]=base/'docs'/name
members['docs/lyrics-source.png']=base/'docs/lyrics-source.png'
members['docs/passport-review.md']=base/'docs/passport-review.md'
members['docs/media.png']=base/'docs/media.png'
members['docs/kids.png']=base/'docs/kids.png'
members['docs/podcasts.png']=base/'docs/podcasts.png'
members['docs/listening.png']=base/'docs/listening.png'
members['docs/text-preview.png']=base/'docs/text-preview.png'
members['docs/shade.png']=base/'docs/shade.png'
for path in ["bootloader/bootloader.bin","partition_table/partition-table.bin","ota_data_initial.bin"]:
    members["build/"+path]=base/"build"/path
for path in ['README.md','build/moonbud.bin','build/moonbud-merged.bin','build/moonbud-merged.bin.sha256',
             'docs/xiaoze-chat-sync.png','docs/voice-diagnostics.png','docs/netease.png','docs/netease-entry.png','docs/settings.png','docs/bookmarks.png','docs/study.png','docs/launcher.png','docs/pinyin.png','docs/aquarium.png','docs/aquarium-controls.png','docs/aquarium-motion.gif','docs/games.png','docs/characters.png','docs/character-states.png','docs/characters-motion.gif','docs/minimal-face.png','docs/reply-emotions.png','docs/pet.png','docs/pet-home.png','docs/minimal-controls.png','docs/minimal-face.gif','docs/live-tv.md','docs/tv-preview.png','docs/wifi-setup.png','docs/cards.png','docs/framebuffers.png','docs/FONT-OFL.txt']:
    members[path]=base/path
license_source=base/'managed_components/lvgl__lvgl/src/libs/qrcode/qrcodegen.h'
members['docs/QR-MIT.txt']=(license_source.read_text(encoding='utf-8').split('*/',1)[0]+'*/\n').encode()
members.pop('docs/bookmarks.png',None)
members['docs/moonbud.example.json']=blank_ai
members['docs/mbtv.example.json']=blank_tv
for name in ('aquarium.json','README.md','validate_aquarium.py'):
    path='next/aquarium_content/'+name
    members[path]=base/path
for name in ('characters.json','motions.json'):
    path='next/character_motion/'+name
    members[path]=base/path
for name in ('README.md','pinyin.json','validate_pinyin.py'):
    path='next/pinyin_content/'+name
    members[path]=base/path
for name in ('README.md','supplemental_hanzi.tsv','UNICODE-LICENSE.txt','build_catalog.py'):
    path='components/voice_learning/catalog/'+name
    members[path]=base/path
members['licenses/espressif__zlib/zlib/LICENSE']=base/'managed_components/espressif__zlib/zlib/LICENSE'
members['licenses/esp-idf/LICENSE']=base/'.sdk/esp-idf-v5.5.4/LICENSE'
for comp in (base/'managed_components').iterdir():
    if not comp.is_dir():continue
    for p in comp.iterdir():
        if p.is_file() and p.name.upper().startswith(('LICENSE','LICENCE','NOTICE','COPYRIGHT')):
            members['licenses/'+comp.name+'/'+p.name]=p
for sub in ('json/cJSON/LICENSE','lwip/lwip/COPYING','mbedtls/mbedtls/LICENSE','freertos/FreeRTOS-Kernel/LICENSE.md',
            'fatfs/src/00readme.txt','wpa_supplicant/README.md','esp_wifi/lib/LICENSE','esp_phy/lib/LICENSE'):
    p=base/'.sdk/esp-idf-v5.5.4/components'/sub
    if p.is_file(): members['licenses/esp-idf/'+sub]=p
out=base/'dist'
out.mkdir(exist_ok=True)
old_expected={
    '0.1.58':'d5f87b3df0fe4e319eb2f2eef43de809d43eb0ff2ebf7351f248f22a3b3719e6',
    '0.1.57':'fbc4b3a719bea147c863bd6c84990a9ce2a637b1568231b39f37bf24befcb862',
    '0.1.56':'ce225b2bdc4f7b74a3c74562d31d37823d71b733b5e21e49134c72f734d4e56b',
    '0.1.55':'66309c94fe1f7e9d22113449953608991c936e90316efa672f9c9aec4ce389a5',
    '0.1.54':'610a7600bd93d6af6866d4d1a866569b62d12f5f676e75d92b52a6b69cfa015e',
    '0.1.53':'bc62fe53d1bb2626b4329765b931bec543b57e8c5fb635b31d549d5c33e6c8e2',
    '0.1.52':'23ed025897bf00ded8c30824981937d58b3691dfe3f9b3bcd14e3ebafeb2f19b',
    '0.1.51':'3be5c0ae83e2a5c46d8731224f0c32b7e0e809221979a7f494fb69618f278c8a',
    '0.1.49':'f411f343aa4c6d6cbb4db36bd1bc5d7dfd10bb6bfd5a863515bbf6e6a0dfb90b',
    '0.1.48':'386253439304a66ae14bd1b3988c78c7d732d9d387ffe4475af8fc0820774e43',
    '0.1.47':'a8b7bd017e6ca58dc0d5af1c889fef3018ea00f9d475aa150edd40371d5ae580',
    '0.1.46':'3bb07f324f36d43dc826b1c854ff95de668c68577a4656905fcae7680feaeaa9',
    '0.1.45':'e0f7d93f1922c99c075bb2132c4bd86847147b9ac106f0770f25189c8adb4ccf',
    '0.1.44':'ecd850e0e4f297d892c051fc5480f69892b1793d977e2faedfa817282236da0a',
    '0.1.43':'c67bd94624a8eea5bd5c23f638eedea055f6532cb99238d63c2a7eb355c4dc7a',
    '0.1.42':'2aa6073ba44316a524249b55539f8a2ee1f0f6b0796f1221fdd4412f2b0f0aa3',
    '0.1.41':'c15dc5c0b0da6e22b2b4473be4cadf56c81720af10b4c4f581884ae54c7bb60a',
    '0.1.40':'d4412b3cbb62063dd1bd91571ccefb23c3e382aac23e8b2958352297515162b3',
    '0.1.39':'a67fb6a56af7f32771ca961ddd8b04b965595c9cde34b17f9b5d36a5d789302a',
    '0.1.38':'fd19c39c2c6f131723589d3071ff255593b89c9072872cbe148bcdfa20463218',
    '0.1.37':'87a355876933d35f17ac1a6c75915e5ca201bde589cdf373b211c3e3877e7ada',
    '0.1.36':'165820e75e26f4c9a80d72d2366b078cc9bf48647110ceac440d5282dcb6f24d',
    '0.1.35':'feed18eba0a9206453efaa97ef4764298d20d76b9c99bcdb89a6ae9aafeedcf0',
    '0.1.34':'803fce2f256befc62796096d6192d7625023dcfcdcaf788e6955a595a6517214',
    '0.1.33':'4f7ca1179d7366baaef4686099409f71d7331cb00832902ba13d787585caf490',
    '0.1.32':'4095d31d9ceb2606ef9f71d8bbb8b0722c5bfc7ac1cd7f91497c0e465d649fe2',
    '0.1.31':'3c9c2ef437cd48f3924cb00905947ec949455a9d8e905343a695bd1d78b26088',
    '0.1.30':'9d7b1f842173748f5a3fde8e0116ebe3502015025f301567d6ed3132585d7faf',
    '0.1.29':'920f939fd9423e0e846f44483c9f02c9d9ad862481f35678cd2ba2a923fca5e8',
    '0.1.28':'4d0e98120325449db8a675a49d59b8b758504bb4bf788b7f5a3e5970313f7dd2',
    '0.1.27':'82b4830649e7cb13401db29d1fee48d7396f9327ecc90ee08e1e21df9c491296',
    '0.1.26':'6d95e8f705bb72e48bae84881f2b510202a9229d7514f8718e6b73b38abb8eb0',
    '0.1.25':'c09afdc73e9c1c62e5d0742b330ab4abc162c6c43e29b4a679991205657d9a44',
    '0.1.24':'34e75b7b19b4cafea35b2d44b443a058e0196dfcbdb522e0140bd3fca6a4947b',
    '0.1.23':'940c2c8fe18ff040ad5435dd289d86aef19b3159f4ea44e2b3c6ed3bff6ee229',
    '0.1.22':'39481d8e70c0e516c7e172130d5e8af1bdc22849ed6318596232ebd1d452325c',
    '0.1.0':'b882b0ad2092c5550da40e14af281d5109ca31a13ed77093e548d117450f804b',
    '0.1.1':'b362f0c406ef3fed850f2a92eb8911152f548946148ead7028b06f9a09208b81',
    '0.1.2':'e422e72e44aa3c03a6b9f7a43c46242a4099da8bfe7f321819d9224101b0b72f',
    '0.1.3':'592f4379f2342de72bea9c85b582cb9738fefa38c1e3aea744931527fc14128b',
    '0.1.4':'7be09366836333433e4ac1422ec4a68ca9750047e85544d739d1d82e136db5a0',
    '0.1.5':'7a188ccfd186c6971f2169094cb4944a716b8df32994f12910b4809f3c4cff9c',
    '0.1.6':'1665b7ad8258c4f4bf943e7a4234c0247e1f89fe8cc6ab51e46bc59ff6681e85',
    '0.1.7':'2c31c3a66e6bf80937d6cb8f55b2d214628c45a65f66afbb1f1d12558635780f',
    '0.1.8':'91b4b2de0dc8f496634611e4ed9bf434fae9dcf0dd6e51cf37834f9f0b47474f',
    '0.1.9':'2ceeb09acb8efab68b8a1162b1b2b0c0edf80251d35b839787550ce1237fdded',
    '0.1.10':'5682e50852bfeb30fdfcccbfdba86aa056294820cd75c18c1976301c0da9288c',
    '0.1.20':'2d0f1b7036078e7661403c362b457e6d5d46488b515c5f82fc48ef32327d4e3c',
    '0.1.19':'28930876e75a97bdcf6d2d7d55209830062abb91bca2d2d32fd070a09004bc9a',
    '0.1.18':'7a717ad2062c8153fe3b6bacb8d88732070ab5e0d342d3a32419a96738eccecb',
    '0.1.17':'0de14b761073f0772c70955ed29db11a09de5d3ebc6a563f66d72cd0621c6575',
    '0.1.16':'5350c25e5dbed7e3b039877ca96f95f369ec43195710a67dd28b3e64dcce6433',
    '0.1.15':'13809928b87284ba426e6dc3e4bbc10d3452b584c7633dccccb811c80fba3cdf',
    '0.1.14':'06dbe416452d01f86505ae4a60b3dacce1a158660879c13502fb2ed3f0616f38',
    '0.1.12':'06596a7d73028eb9f1cc0f43e7311aae6164f14b8d81162b3bc21a77afe0f2bf',
    '0.1.11':'90d2e8e52a9210eb4e4ad37dd3a0c41d3dfb06a2ff92e15a8aa0e8054d633349',
}
def verify_previous():
    for version,digest in old_expected.items():
        old=out/f'MoonBud-{version}-ESP32-S3-Touch-AMOLED-2.16.zip'
        assert old.is_file() and hashlib.sha256(old.read_bytes()).hexdigest()==digest,old.name
verify_previous()
version=(base/"main/version.h").read_text().split('"')[1]
archive=out/f'MoonBud-{version}-ESP32-S3-Touch-AMOLED-2.16.zip'
sidecar=out/(archive.name+'.sha256')
assert not archive.exists() and not sidecar.exists(), 'Never overwrite release artifacts'
staged=base/'build'/(archive.name+'.pending')
staged_sum=base/'build'/(sidecar.name+'.pending')
with zipfile.ZipFile(staged,'x',compression=zipfile.ZIP_DEFLATED,compresslevel=7) as z:
    for rel,src in members.items():
        if isinstance(src,bytes):
            z.writestr(rel,src)
        else:
            assert src.is_file() and src.resolve().is_relative_to(base)
            z.write(src,rel)
with zipfile.ZipFile(staged) as z:
    assert z.testzip() is None
    assert set(z.namelist())==set(members)
    assert all(z.read(rel)==(src if isinstance(src,bytes) else src.read_bytes()) for rel,src in members.items())
    assert json.loads(z.read('docs/moonbud.example.json'))==sample
    assert json.loads(z.read('docs/mbtv.example.json'))==tv
verify_previous()
print(f'PASS {len(members)} allowlisted files, ZIP CRC, image identity, disabled XiaoZhi/TV, all old archives preserved')
digest=hashlib.sha256(staged.read_bytes()).hexdigest()
with staged_sum.open('x',encoding='ascii') as f:
    f.write(f"{digest}  {archive.name}\n")
# This is the Windows local release flow. Path.rename does not replace an existing target on Windows.
assert sys.platform=='win32' and not archive.exists() and not sidecar.exists()
staged.rename(archive)
staged_sum.rename(sidecar)
verify_previous()
print(archive.name, archive.stat().st_size, digest)
