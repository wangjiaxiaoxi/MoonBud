"""Pack the fixed album thumbnails for the RGB565 screen. Run only to refresh covers."""
from pathlib import Path
import re,requests,html,io,concurrent.futures
from PIL import Image
main=Path(__file__).resolve().parents[1]/'main'
ids=re.findall(r'"(\d+)"',(main/'podcast_catalog.h').read_text())
assert len(ids)==21
def thumbnail(i):
    try:
        with requests.Session() as s:
            s.headers.update({'User-Agent':'ESP32 HTTP Client/1.0','Accept-Encoding':'identity'})
            with s.get('https://www.ximalaya.com/album/'+i+'.xml',stream=True,timeout=10) as response:
                header=next(response.iter_content(32768)).decode('utf8','ignore').split('<item>')[0]
            url=html.unescape(re.search(r'<itunes:image[^>]+href="([^"]+)"',header)[1])
            assert url.startswith("https://fdfs.xmcdn.com/")
            with s.get(url,timeout=10,stream=True,allow_redirects=False) as r:
                assert r.status_code==200
                im=Image.open(io.BytesIO(r.raw.read(5000000)))
                assert im.width*im.height<=25000000
                im=im.convert("RGB").resize((90,90),Image.Resampling.LANCZOS)
                return [((r>>3)<<11)|((g>>2)<<5)|(b>>3) for r,g,b in im.getdata()]
    except Exception as e:
        print(i,type(e).__name__)
        return []
with concurrent.futures.ThreadPoolExecutor(4) as pool:
    images=list(pool.map(thumbnail,ids))
print(sum(bool(x) for x in images),'album covers')
assert all(images)
with (main/'podcast_art.inc').open('w') as out:
    out.write('static const uint16_t pod_covers[POD_ALBUMS][8100]={\n')
    for image in images:
        out.write('{\n')
        for j in range(0,len(image),90):out.write(','.join(map(str,image[j:j+90]))+',\n')
        out.write('},\n')
    out.write('};\n')
