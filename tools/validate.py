"""Verify IDF-produced images without opening any device, and publish local checksums."""
from hashlib import sha256
from pathlib import Path
import csv,json,struct,re,zlib

root=Path(__file__).resolve().parents[1]
import argparse
parser=argparse.ArgumentParser()
parser.add_argument('--community',action='store_true')
community=parser.parse_args().community
build=root/('.sdk/hubbuild' if community else 'build')
# Fail closed on a stale trial image or an unintended release configuration.
# Inspect generated build data, not just sdkconfig.defaults.
import subprocess
cfg=(build/'config/sdkconfig.h').read_text(encoding='utf-8')
effective=dict(re.findall(r'^#define CONFIG_(\w+) (\S+)',cfg,re.M))
for key in ('IDF_TARGET_ESP32S3','SPIRAM_USE_MALLOC','FREERTOS_TASK_CREATE_ALLOW_EXT_MEM',
            'MBEDTLS_INTERNAL_MEM_ALLOC','MBEDTLS_DYNAMIC_BUFFER','MBEDTLS_SSL_KEEP_PEER_CERTIFICATE',
            'MBEDTLS_CERTIFICATE_BUNDLE','MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL'):
    assert effective.get(key)=='1',key
for key in ('MBEDTLS_EXTERNAL_MEM_ALLOC','MBEDTLS_DYNAMIC_FREE_CONFIG_DATA',
            'ESP_TLS_INSECURE','ESP_TLS_SKIP_SERVER_CERT_VERIFY','VL_BRIDGE_ENABLE'):
    assert key not in effective,key
assert effective.get('MBEDTLS_SSL_IN_CONTENT_LEN')=='16384'
assert effective.get('MBEDTLS_SSL_OUT_CONTENT_LEN')=='4096'
def sdk_tool(tool,*args):
    bins=list((root/'.sdk/tools/tools/xtensa-esp-elf').glob('*/xtensa-esp-elf/bin/xtensa-esp-elf-'+tool+'.exe'))
    assert len(bins)==1,('SDK tool mismatch',tool)
    return subprocess.check_output([str(bins[0]),*args],text=True,encoding='utf-8',errors='replace',stderr=subprocess.PIPE)
# An isolated worker can invoke only the fixed Opus operations and RTOS primitives.
# Retain the compiled-code boundary check: never log, touch flash or do board I/O here.
obj=build/'esp-idf/voice_learning/CMakeFiles/__idf_voice_learning.dir/vl_codec_lane.c.obj'
relocs=sdk_tool('objdump','-r',str(obj))
task_calls=set()
section=''
for line in relocs.splitlines():
    if line.startswith('RELOCATION RECORDS FOR '):section=line
    if '[.text.codec_task]' in section and 'R_XTENSA_ASM_EXPAND' in line:
        task_calls.add(line.split()[-1])
expected={'xQueueReceive','xQueueGenericSend','vTaskSuspend',
          'esp_opus_enc_open','esp_opus_enc_get_frame_size','esp_opus_enc_process','esp_opus_enc_close',
          'esp_opus_dec_open','esp_opus_dec_decode','esp_opus_dec_close'}
assert task_calls==expected,('Unexpected codec task dependencies',task_calls^expected)
# Audit direct external symbols of prebuilt Opus objects independently. Some
# vendor objects may log on failure; they must never reach storage or hardware.
codec_archive=root/'managed_components/espressif__esp_audio_codec/lib/esp32s3/libesp_audio_codec.a'
vendor=sdk_tool('nm','-A','-u',str(codec_archive))
opus_refs=[line.split()[-1] for line in vendor.splitlines() if re.search(r':[^:]*opus[^:]*\.obj:',line,re.I)]
blocked=re.compile(r'^(?:nvs_|esp_flash_|spi_flash_|esp_partition_|esp_http_|esp_ota_|esp_wifi_|esp_websocket|esp_tls|i2s_|gpio_|bsp_|fopen$|fwrite$|read$|write$|socket$|connect$|esp_http_client_|xTaskCreate|vTaskDelete)')
assert len(opus_refs)>20 and not any(blocked.search(sym) for sym in opus_refs),'Review codec dependencies before release'
elf_symbols={line.split()[-1] for line in sdk_tool('nm',str(build/'moonbud.elf')).splitlines() if line.split()}
for sym in ('esp_crt_bundle_attach','__wrap_mbedtls_ssl_setup','__wrap_mbedtls_ssl_read',
            '__wrap_mbedtls_ssl_write','esp_http_client_get_and_clear_last_tls_error',
            'esp_websocket_client_start','esp_websocket_client_stop','esp_websocket_client_destroy'):
    assert sym in elf_symbols,('Missing required ELF symbol',sym)
print('PASS SDK/ELF: internal TLS allocator, dynamic buffers, trust bundle and bounded Opus task call set')
manifest=json.loads((build/'flasher_args.json').read_text())
assert manifest['extra_esptool_args']['chip']=='esp32s3'
assert manifest['flash_settings']['flash_size']=='16MB'
files={int(k,0):v for k,v in manifest['flash_files'].items()}
assert files=={0:'bootloader/bootloader.bin',32768:'partition_table/partition-table.bin',65536:'moonbud.bin',0x7f0000:'ota_data_initial.bin'}
merged=build/'moonbud-merged.bin'
data=merged.read_bytes()
assert len(data)<16*1024*1024
for address,path in sorted(files.items()):
    part=(build/path).read_bytes()
    assert data[address:address+len(part)]==part,path
    if address==0x7f0000:
        assert part==b'\xff'*8192
    elif address!=32768:
        assert part[0]==233 and struct.unpack_from('<H',part,12)[0]==9, "ESP32-S3 image header"
        assert part[23]==1 and sha256(part[:-32]).digest()==part[-32:], "SHA256 image hash"
    print(f"0x{address:05x}  {len(part):>8}  {path} OK")
app=(build/'moonbud.bin').read_bytes()
assert len(data)==0x7f2000 and len(app)<0x7e0000
assert effective.get('BOOTLOADER_APP_ROLLBACK_ENABLE')=='1'
assert data[0x9000:0x10000]==b'\xff'*0x7000
table=(build/'partition_table/partition-table.bin').read_bytes()
for i,entry in enumerate([(1,2,0x9000,0x6000),(1,1,0xf000,0x1000),(0,16,0x10000,0x7e0000),
                          (1,0,0x7f0000,0x2000),(0,17,0x800000,0x7e0000)]):
    assert struct.unpack_from('<HBBII',table,i*32)==(0x50aa,*entry)
base_version=re.search(r'#define MB_VERSION "([0-9.]+)"',(root/'main/version.h').read_text()).group(1)
version=base_version+('-community' if community else '')
assert not any(key in effective for key in ('SECURE_BOOT','SECURE_FLASH_ENC_ENABLED'))
for symbol in ('esp_ota_begin','esp_ota_set_boot_partition','esp_ota_mark_app_valid_cancel_rollback'):
    assert symbol in elf_symbols,symbol
assert app[48:80].split(b'\0',1)[0]==version.encode(), "ESP app version"
if community:
    assert 'pod_covers' not in elf_symbols
    assert data[0x9000:0x10000]==b'\xff'*0x7000, "nonempty settings"
model_name='wn9_nihaoxiaozhi_tts'
weights=root/'managed_components/espressif__esp-sr/model/wakenet_model'/model_name
assert b"pet_v1" in app
if community:
    assert model_name.encode() not in app and b'_binary_wake_bin_start' not in app
    assert '_binary_wake_bin_start' not in elf_symbols
    for part in ('wn9_data','wn9_index','_MODEL_INFO_'):
        assert (weights/part).read_bytes() not in app
    print("PASS community: no WakeNet model")
else:
    start=app.index(struct.pack('<I32sI',1,model_name.encode(),3))
    assert start%16==0
    for i,expected in enumerate(('wn9_data','wn9_index','_MODEL_INFO_')):
        name,offset,size=struct.unpack_from('<32sII',app,start+40+i*40)
        assert name.rstrip(b'\0').decode()==expected and offset%16==0
        assert app[start+offset:start+offset+size]==(weights/expected).read_bytes()
    print("Embedded WakeNet: aligned weights, index and wake word verified against ESP-SR")
lessons=json.loads((root/'components/voice_learning/assets/lessons.json').read_text(encoding='utf-8'))
displayed=''.join(g['glyphs'] for g in lessons['groups'])
assert len(displayed)==len(set(displayed))==120
assert displayed.encode('utf-8') in app, "MCP tool list"
assert all(k in app for k in (b'view_v2',b'view_v1',b'study_v1',b'role_v1',b'caption_v1')), "independent settings keys"
assert b'story_v1' not in app, "retired story game should not access saved bookmarks"
assert all(k in app for k in (b'www.ximalaya.com/album/',b'lhttp.qingting.fm',b'/api/v6/playlist/detail',b'/api/cloudsearch/pc')), "music and broadcast features"
assert b'feeds.fireside.fm' not in app, "only children's album feeds are enabled"
with (root/'components/voice_learning/catalog/supplemental_hanzi.tsv').open(encoding='utf-8',newline='') as f:
    table=list(csv.reader(f,delimiter='\t'))
assert table[0]==['id','hanzi'] and len(table)==881
assert [row[0] for row in table[1:]]==list(map(str,range(120,1000)))
assert all(len(row)==2 and len(row[1])==1 for row in table[1:])
assert len(set(displayed+''.join(row[1] for row in table[1:])))==1000
h=(root/'main/glyphs.h').read_text(encoding='utf-8')
o,t,s,n=(int(re.search(r'MB_STUDY_ATLAS_'+k+r' = (\d+)',h)[1]) for k in ('OFFSET','TILE','STRIDE','ADDITIONS'))
atlas=(root/'main/glyphs.bin').read_bytes()
assert t==128 and s==t*t//4 and n==880
ui=int(re.search(r'MB_UI_OFFSET = (\d+)',h)[1])
assert 0<ui<o<len(atlas)==int(re.search(r'MB_ATLAS_BYTES = (\d+)',h)[1])
sprites=[tuple(map(int,row)) for row in re.findall(r'^    \{(\d+), (\d+), (\d+)\}, //',h,re.M)]
assert len(sprites)==int(re.search(r'MB_COUNT = (\d+)',h)[1])
assert sprites[120][0]==ui
# Check the binary-search table used for titles, captions and SSIDs.
codepoints=[int(x,16) for x in re.findall(r'^    \{\d+, \d+, \d+\}, // U\+([0-9A-F]{4})$',h,re.M)]
mapping=h.split('mb_wifi_unicode[][2] = {')[1].split('};')[0]
assert [(int(a),int(b)) for a,b in re.findall(r'\{(\d+),(\d+)\}',mapping)]==list(zip(codepoints,range(len(codepoints))))
assert codepoints==sorted(set(codepoints))
widths=list(map(int,re.findall(r'\d+',h.split('mb_text_width[]={')[1].split('};')[0])))
assert len(widths)==len(codepoints) and all(0<w<=32 for w in widths)
hanzi={bytes([a,b]).decode('gb2312',errors='ignore') for a in range(176,248) for b in range(161,255)}-{''}
assert len(hanzi)==6763 and hanzi.union(set('月芽小泽蝌蚪刺猬，。《》ǎü♪ABC123'))<=set(map(chr,codepoints))
print(f"PASS text lookup: {len(codepoints)} native glyphs including {len(hanzi)} GB2312 Hanzi")
for i,(offset,w,height) in enumerate(sprites[120:],120):
    assert offset+(w*height+3)//4==(sprites[i+1][0] if i+1<len(sprites) else o)
offsets=list(map(int,re.findall(r'\d+',h.split('mb_study_offsets[] = {')[1].split('};')[0])))
assert len(offsets)==n and offsets[0]==o and sprites[0][0]==0
raw=sha256()
def verify_tiles(positions,end,size):
    tiles=set()
    for pos,limit in zip(positions,positions[1:]+[end]):
        assert pos+2+struct.unpack_from('<H',atlas,pos)[0]==limit
        stream=zlib.decompressobj()
        tile=stream.decompress(atlas[pos+2:limit],size+1)
        assert stream.eof and not stream.unused_data and len(tile)==size
        assert any(tile) and tile not in tiles, "blank or duplicate glyph"
        tiles.add(tile)
        raw.update(tile)
assert all((w,height)==(312,312) for _,w,height in sprites[:120])
verify_tiles([p for p,_,_ in sprites[:120]],ui,312*312//4)
raw.update(atlas[ui:o])
verify_tiles(offsets,len(atlas),s)
assert raw.hexdigest()==re.search(r'MB_RAW_ATLAS_SHA256 "([a-f0-9]{64})"',h)[1]
print(f"1000 lossless glyphs and all UI sprites verified, {len(atlas)} bytes, decoded SHA256={raw.hexdigest()}")
vectors=(root/'main/picture_data.inc').read_text(encoding='utf-8')
pictures=re.findall(r'^    /\* (.) \*/$',vectors,re.M)
assert pictures==[c["glyph"] for c in lessons["cards"]], "picture/card index drift"
commands=b''.join(bytes(map(int,line.split(','))) for line in re.findall(r'^    \{([,\d]+)\},$',vectors,re.M))
assert len(commands)>120*8 and commands not in app, "legacy illustrations still embedded"
bankdir=root/'components/voice_learning/assets'
for name in ('voicebank.bin','prefix_ima.bin'):
    bank=(bankdir/name).read_bytes()
    assert all(bank[i:i+2048] not in app for i in range(0,len(bank)-2048,65536) if len(set(bank[i:i+2048]))>16), name
print(f"Legacy audio and vector cards omitted; app free: {0x7e0000-len(app)} bytes")
for symbol in (b'moonbud.json',b'self.learning.show_hanzi',b'xiaozhi/ota/',b'MoonBud',b'/sdcard/music'):
    assert symbol in app, symbol
assert (root/'main/glyphs.bin').read_bytes() in app
pinyin=(root/'next/pinyin_content/pinyin.json').read_bytes()
assert sha256(pinyin).hexdigest()=='cdf80af89941d9764e6798d800624c1c50a7231bf558cfb81c9aed362121933f'
finals=json.loads(pinyin)['finals']
assert [r['symbol'] for r in finals]==list('aoeiuü')
assert all(len(r['cards'])==4 and all(c['clip'] is None for c in r['cards']) for r in finals)
assert all('MB_PIN_MARK_'+str(i)+' =' in h for i in range(24)), "pinyin visible marks"
role_src=root/'next/character_motion'
assert sha256((role_src/'characters.json').read_bytes()).hexdigest()=='9408cfe0c5359de0188e64e21cce4aca860e1526569864d9a6496c0a44df895b'
assert sha256((role_src/'motions.json').read_bytes()).hexdigest()=='f75d874025c047ba71d2b45cb4dd8567f014a09ab862a04294185d0ed07ba768'
roles=json.loads((role_src/'characters.json').read_text(encoding='utf-8'))['characters']
assert [r['id'] for r in roles]==['duck','dog','deer','rabbit','sloth','cat']
assert json.loads((role_src/'motions.json').read_text(encoding='utf-8'))['external_actions_enabled'] is False
aquarium=(root/'next/aquarium_content/aquarium.json').read_bytes()
assert sha256(aquarium).hexdigest()=='5f5188f7e3b4b54133b55335e94614b5feff4f8abfa06694c13e590520a91cc0'
a=json.loads(aquarium)
assert len(a['fish'])==3 and a['profiles']['prism']['background']=='#000000'
assert a['profiles']['prism']['ink_only']==['fish','food']
assert not any(a['limits'][x] for x in ('network','audio','microphone','persist_progress'))
assert all(s in h for s in ("MB_MASK_NAME","MB_MASK_PREPARE","MB_MASK_PLAY"))
assert all(k in app for k in (b'/sdcard/mbtv.json',b'application/x-moontv',b'GET /moon/'))
assert all(k not in app for k in (b'iptv-org.github.io',b'station.example',b'testsrc2='))
assert all(s in h for s in ("MB_TV_APP","MB_TV_RELOAD","MB_TV_DISCONNECTED"))
prefix=(bankdir/'prefix_ima.bin').read_bytes()
assert sha256(prefix).hexdigest()=='226e93873a292ae991c03aa4bc8f8287023394c203bad676d878f2432ad1d436' and prefix not in app
assert (bankdir/'voicebank.bin').read_bytes() not in app
assert len(app)<5*1024*1024, "unexpected increase after removing offline audio"
assert sha256((bankdir/'study_prefix_offsets.h').read_bytes()).hexdigest()=='4620a1c627516646311a47efe210f1a269ccc1c26acf9de0c0506129f02bb9bb'
assert b'wss://api.tenclass.net/xiaozhi/v1/' in app
assert all(s in h for s in ("MB_WIFI_SCAN_TITLE","MB_WIFI_ASCII_33","MB_WIFI_ASCII_126","MB_WIFI_JOIN_OK"))
assert "mb_wifi_unicode[][2]" in h
print(f"PASS v{version} target / explicit touch Wi-Fi, preserved TF and opt-in hosted binding and TV / local literacy and projection / sizes and SHA")
digest=sha256(data).hexdigest()
print(f"{len(data)} bytes SHA256 {digest}")
(merged.parent/'moonbud-merged.bin.sha256').write_text(f"{digest}  {merged.name}\n",encoding='ascii')
