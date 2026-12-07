"""Render a natural shoreline, compare view distances and verify the chart frame at each zoom."""
from pathlib import Path
from shutil import copyfile
from PIL import Image,ImageChops,ImageStat
from check_cape_art import Replay
from check_inventory import fixture,open_world,quit_world,drag
import re
import sys

def run(exe,source,root):
    folder=root/'chart';save=fixture(source,folder);original=next((source/'worlds').glob('*.realm'))
    data=original.read_text('utf8').splitlines()
    pose=data[2].split();pose[:5]=['88.5','31.2','106.5','-0.71','-0.21'];data[2]=' '.join(pose)
    fields=data[3].split();fields[76:80]=['305','0','1','15'];data[3]=' '.join(fields)
    save.write_text('\n'.join(data)+'\n','utf8')
    a=Replay();open_world(a);a.shot(16);a.key(77);a.shot(100)
    a.key(61);a.shot(35);a.key(45);a.key(45);a.shot(240)
    for i in range(32):
        if i==0:
            a.f+=2;a.event(a.f,7,600,330);a.event(a.f,6,0)
        a.f+=2;a.event(a.f,7,600+i*6,330+i)
    a.f+=2;a.event(a.f,5,0);a.shot(20);a.key(268);a.shot(18);a.key(77)
    def settings():
        a.key(256);a.click(630,375);a.click(340,196);a.click(180,253)
    def resume():
        a.key(256);a.click(630,300);a.shot(16)
    settings()
    for _ in range(7):a.click(410,461)
    a.shot(6);a.key(256);a.click(630,300);a.shot(250)  # 32 chunks with distant terrain
    settings();a.click(410,461);a.shot(6);resume()   # wraps to two chunks
    quit_world(a);a.run(exe,folder,'--resume-replay')
    load=lambda n:Image.open(folder/f'frame-{n:02d}.png').convert('RGB')
    # The frosted margins retain the paused frame throughout drag and recenter.
    for n in (3,4,5,6,7):
        im=load(n)
        assert max(ImageStat.Stat(im.crop((10,90,50,610))).stddev)>1,n
    center=(385,240,860,525)
    assert max(ImageStat.Stat(ImageChops.difference(load(5),load(6)).crop(center)).mean)>4
    assert max(ImageStat.Stat(ImageChops.difference(load(5),load(7)).crop(center)).mean)<1
    log=folder.with_suffix('.log').read_text(errors='replace')
    assert any(int(n)>8 for n in re.findall(r'(\d+) camera pans reusing every tile',log)),log[-500:]
    area=(50,100,1190,625)
    assert max(ImageStat.Stat(ImageChops.difference(load(3),load(4)).crop(area)).mean)>8
    assert max(ImageStat.Stat(ImageChops.difference(load(9),load(11)).crop((150,180,1070,430))).mean)>2
    print('PASS: blurred overlay, zoom, cached drag, Home recenter and view distance change.')
if __name__=='__main__':run(*(Path(s).resolve() for s in sys.argv[1:]))
