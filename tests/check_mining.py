"""Native Survival regression: continuous mining, retained item identity, inspection and pickup."""
from pathlib import Path
from shutil import copyfile
from math import atan2,hypot
import sys
from PIL import Image,ImageChops,ImageStat
from check_cape_art import Replay
from check_inventory import open_world,quit_world
from check_swim_actions import save_test_world,key,click_block

def rows(path):return path.read_text('utf8').splitlines()
def write(path,lines):path.write_text('\n'.join(lines)+'\n','utf8')
def edits(lines):
    count=int(lines[3].split()[0])
    return dict(map(int,r.split()) for r in lines[4:4+count])
def bag(lines):
    f=list(map(int,lines[3].split()[4:76]));return list(zip(f[::2],f[1::2]))
def hold(a,frames):
    a.f+=3;a.event(a.f,6,0);a.f+=frames;a.event(a.f,5,0)
def run(exe,source,root):
    folder=root/'mining';save=save_test_world(source,folder,False)
    a=Replay();open_world(a);hold(a,14);a.shot(4);quit_world(a);a.run(exe,folder,'--resume-replay')
    data=rows(save)
    assert edits(data)[key(84,16,95)]==3 and ('drops 1' not in data),'cancel should leave stone intact'
    a=Replay();open_world(a);a.key(294);a.shot(40)
    a.f+=3;a.event(a.f,6,0);a.shot(25);a.f+=45;a.event(a.f,5,0);a.shot(65)
    quit_world(a);a.run(exe,folder,'--resume-replay')
    data=rows(save);assert edits(data)[key(84,16,95)]==0 and (3,1) not in bag(data)
    drop=data[data.index('drops 1')+1].split();assert drop[0]=='3' and abs(float(drop[2])-15.005)<.02,drop
    # Aim at the persisted resting item, then actually move close enough to pick it up.
    x,y,z=map(float,drop[1:4]);pose=data[2].split()
    px,py,pz=map(float,pose[:3]);pose[3:5]=[str(atan2(x-px,pz-z)),str(atan2(y+.16-py-1.62,hypot(x-px,z-pz)))]
    data[2]=' '.join(pose)
    index=data.index('drops 1')
    data[index]='drops 3'
    for offset in (-.22,.22):
        duplicate=drop.copy();duplicate[1]=str(x+offset)
        data.insert(index+2,' '.join(duplicate))
    write(save,data)
    a=Replay();open_world(a);a.shot(10);a.shot(35)
    a.f+=3;a.event(a.f,2,87);a.f+=24;a.event(a.f,1,87);a.shot(45);quit_world(a)
    a.run(exe,folder,'--resume-replay')
    data=rows(save)
    px,_,pz=map(float,data[2].split()[:3])
    pickupDistance=hypot(x-px,z-pz)
    assert .83<pickupDistance<=2 and (3,3) in bag(data) and not any(r.startswith(('drops ','stackDrops ')) for r in data),'picked up the merged stack from a neighboring block'
    # Holo preview rotates inside the fixed card while the player stands still.
    shot=lambda i:Image.open(folder/f'frame-{i:02d}.png').convert('RGB')
    frame=shot(2);frame.save(root/'item-hologram.png')
    roi=(674,212,747,319)
    assert max(ImageStat.Stat(ImageChops.difference(frame,shot(3)).crop(roi)).mean)>.3
    plant=root/'replacement';save=save_test_world(source,plant,False)
    data=rows(save);data[2]='84.5 15.001 98.5 0 -0.40 1 100 0'
    for i in range(4,len(data)):
        k,v=map(int,data[i].split())
        if k in (key(84,16,94),key(84,16,95)):data[i]=f'{k} 0'
        if k==key(84,15,95):data[i]=f'{k} 19'
    write(save,data)
    a=Replay();open_world(a);click_block(a,1);a.shot(15);quit_world(a);a.run(exe,plant,'--resume-replay')
    data=rows(save);assert edits(data)[key(84,15,95)]==8 and (8,1) not in bag(data)
    print(f'PASS: interrupted strike, completed Blender impact, ground drop, restored ID, rotating hologram, three stones collected from {pickupDistance:.2f} blocks away and direct flower replacement.')

if __name__=='__main__':run(*(Path(s).resolve() for s in sys.argv[1:]))
