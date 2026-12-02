"""Mine a stone from a flush wall. Its six adjacent blocks must be textured during recoil."""
from pathlib import Path
import sys
from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay
from check_inventory import open_world, quit_world
from check_swim_actions import key, save_test_world

def run(exe,source,root):
    folder=root/'wall';save=save_test_world(source,folder,False)
    lines=save.read_text("utf8").splitlines();fields=lines[3].split()
    edits=dict(tuple(map(int,r.split())) for r in lines[4:4+int(fields[0])])
    for x in range(82,87):
        for y in range(15,19):
            for z in (94,95):edits[key(x,y,z)]=4 if z==94 else 3
    fields[0]=str(len(edits));lines[3]=' '.join(fields)
    lines[2]="84.5 15.001 96.84 0 0 1 100 0"
    save.write_text("\n".join(lines[:4]+[f"{k} {v}" for k,v in edits.items()])+"\n","utf8")
    a=Replay();open_world(a);a.key(50);a.shot(20)
    a.f+=3;a.event(a.f,6,0);a.shot(1);a.shot(2);a.f+=70;a.event(a.f,5,0);a.shot(20)
    quit_world(a);a.run(exe,folder,"--resume-replay")
    def image(i):return Image.open(folder/f'frame-{i:02d}.png').convert("RGB").crop((130,105,1120,545))
    movement=ImageStat.Stat(ImageChops.difference(image(2),image(3))).mean
    assert max(movement)>1.5,movement
    lines=save.read_text("utf8").splitlines();edits=dict(tuple(map(int,r.split())) for r in lines[4:4+int(lines[3].split()[0])])
    assert edits[key(84,16,95)]==0 and edits[key(84,16,94)]==4
    assert max(ImageStat.Stat(ImageChops.difference(image(2),image(5))).mean)>8
    print("PASS: animated face moved, center block broke, backing slate remained.")

if __name__=="__main__":run(*(Path(a).resolve() for a in sys.argv[1:]))
