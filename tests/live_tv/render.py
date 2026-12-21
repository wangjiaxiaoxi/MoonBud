"""Actual MoonBud RGB565 frame buffers; deliberately no fake live channel."""
from pathlib import Path
from PIL import Image
root=Path(__file__).resolve().parents[2]
out=Image.new('RGB',(3*480+24,2*480+12),'#FFFFFF')
for i,title in enumerate(['hidden','enabled','ready','empty','source','disconnected']):
    raw=(root/'.sdk/check/live-tv'/('tv-'+title+'.raw')).read_bytes()
    assert len(raw)==460800
    im=Image.frombytes('RGB',(480,480),raw,'raw','BGR;16')
    out.paste(im,((i%3)*492,(i//3)*492))
path=root/'docs/tv-preview.png'
out.save(path)
with Image.open(path) as png:
    assert png.size==(1464,972)
    png.verify()
print('Saved six verified live-TV navigation and fallback frames (not broadcast pictures)')
