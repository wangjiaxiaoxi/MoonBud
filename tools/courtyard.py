"""Compile approved artwork to an indexed, compressed, text-free RGB565 atlas."""
from pathlib import Path
import struct,zlib
from PIL import Image

root=Path(__file__).resolve().parents[1]
src=root/'assets/courtyard'
home=Image.open(src/'home.png').convert('RGB')
assert home.size==(1254,1254)
buf=bytearray()
def sprite(im,size,n):
    tile=im.convert('RGB').resize(size,Image.Resampling.LANCZOS).quantize(n)
    p=tile.getpalette()
    for i in range(n):
        r,g,b=p[i*3:i*3+3]
        buf.extend(struct.pack('<H',(r>>3)<<11|(g>>2)<<5|(b>>3)))
    buf.extend(tile.tobytes())
sprite(Image.open(src/'wall.png'),(160,160),96)
for y in [287,648]:
    for x in [260,625,997]:
        sprite(home.crop((x-135,y-135,x+135,y+135)),(86,86),48)
for box in [(144,972,365,1132),(520,966,748,1132),(902,964,1120,1129)]:
    sprite(home.crop(box),(82,62),40)
packed=zlib.compress(buf,9)
assert zlib.decompress(packed)==buf
with (root/'main/courtyard_art.inc').open('w',encoding='ascii') as f:
    f.write(f'/* tools/courtyard.py */\nenum {{ COURT_SIZE={len(buf)} }};\nstatic const unsigned char court_z[]={{\n')
    for i in range(0,len(packed),32):f.write(','.join(map(str,packed[i:i+32]))+',\n')
    f.write('};\n')
print('Courtyard flash',len(packed),'PSRAM',len(buf))
