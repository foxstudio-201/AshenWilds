"""Exercise plant picking, both camera views and the world map in the native client."""
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay
from check_inventory import open_world, quit_world
from check_swim_actions import click_block, key, save_test_world


def run(exe, source, root):
    harvest=root/'harvest'
    save=save_test_world(source, harvest, False)
    lines=save.read_text('utf8').splitlines()
    lines[2]='84.5 15.001 98.5 0 -0.40 1 100 0'
    for i in range(4,len(lines)):
        pos,value=map(int,lines[i].split())
        if pos in (key(84,16,95),key(84,16,94)):
            lines[i]=f'{pos} 0'
        if pos==key(84,15,95):
            lines[i]=f'{pos} 19'
    save.write_text('\n'.join(lines)+'\n','utf8')
    a=Replay();open_world(a);a.shot(4)
    a.key(77);a.shot(10);a.key(262);a.key(45);a.shot(30);a.key(77)
    a.key(294);a.shot(35);a.f+=3;a.event(a.f,6,0);a.f+=14;a.event(a.f,5,0);a.shot(6);quit_world(a)
    a.run(exe,harvest,'--resume-replay')
    lines=save.read_text('utf8').splitlines();fields=lines[3].split()
    edits=dict(map(int,s.split()) for s in lines[4:4+int(fields[0])])
    belt=list(zip(fields[4:76:2],fields[5:76:2]))
    assert edits[key(84,15,95)]==0 and ('19','1') not in belt and 'drops 1' in lines,(edits[key(84,15,95)],belt)
    assert lines[lines.index('drops 1')+1].split()[0]=='19'
    def capture(folder, n):
        with Image.open(folder/f'frame-{n:02d}.png') as im:
            return im.convert('RGB')
    def difference(first,second,box):
        return max(ImageStat.Stat(ImageChops.difference(first,second).crop(box)).mean)
    assert difference(capture(harvest,3),capture(harvest,4),(380,100,895,610))>7
    report=harvest.with_suffix('.log').read_text(errors='replace')
    assert '24 Foley cues, music/wind/underwater streams 111' in report
    print('PASS: flower targeted and dropped using its item ID, map pans and zooms, audio loaded',flush=True)

    camera=root/'camera'
    save=save_test_world(source,camera,False)
    lines=save.read_text('utf8').splitlines();lines[2]='84.5 15.001 98.5 0 -1.38 1 100 0'
    save.write_text('\n'.join(lines)+'\n','utf8')
    a=Replay();open_world(a);a.shot(15)
    a.key(256);a.click(630,375);a.click(160,192);a.click(600,255);a.click(410,418);a.shot(6)
    a.key(256);a.click(630,300);a.shot(24);quit_world(a);a.run(exe,camera,'--resume-replay')
    hand,body=capture(camera,2),capture(camera,4)
    assert difference(hand,body,(400,340,1100,680))>12
    print('PASS: camera settings select a visibly different full body in first person',flush=True)


if __name__=='__main__':
    run(*(Path(x).resolve() for x in sys.argv[1:]))
