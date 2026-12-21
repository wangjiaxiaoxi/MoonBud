"""Local JPEG / PCM fixtures; not a real or shipped channel."""
import io, math, struct
from pathlib import Path
from PIL import Image, ImageDraw
check = Path(__file__).resolve().parents[2]/'.sdk/check/live-tv'
def item(kind,pts,payload):
    return struct.pack('<4sc3xII',b'MTV1',kind,pts,len(payload))+payload
with (check/'stream.bin').open('wb') as f:
    f.write(b'HTTP/1.0 200 OK\r\nContent-Type: application/x-moontv\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n')
    for i in range(20):
        im=Image.new('RGB',(320,180),(5*i,48,75))
        ImageDraw.Draw(im).rectangle((i*12,20,i*12+24,140),fill='#72ECD4')
        b=io.BytesIO()
        im.save(b,'JPEG',quality=65,progressive=False,subsampling=2)
        f.write(item(b'V',100*i,b.getvalue()))
        for j in range(2):
            p=struct.pack('<800h',*(round(4000*math.sin(t*math.pi/40)) for t in range(800)))
            f.write(item(b'A',100*i+50*j,p))
print('Prepared 20 local, non-shippable frames and 40 PCM blocks')
