"""Play the packaged game in an isolated profile and check its saved slots and clock."""
from pathlib import Path
from shutil import copyfile
import sys

from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay


def drag(replay, start, end):
    replay.f += 3
    replay.event(replay.f, 7, *start)
    replay.event(replay.f, 6, 0)
    replay.f += 3
    replay.event(replay.f, 7, *end)
    replay.f += 2
    replay.event(replay.f, 5, 0)


def open_world(replay):
    for key in (257, 264, 257, 257):
        replay.key(key)
    replay.shot(110)


def quit_world(replay):
    replay.key(256)
    replay.click(630, 447)
    replay.key(265)
    replay.key(265)
    replay.key(257)


def fixture(source, folder):
    folder.mkdir(parents=True, exist_ok=True)
    for filename in ('character.name', 'appearance.cfg', 'character-library.cfg'):
        copyfile(source/filename, folder/filename)
    # Preferences from the last release used E for the shrine and Ctrl to descend.
    menu=[(265,1),(264,3),(263,4),(262,2),(257,7),(256,6),(258,10),(32,8),(81,9),(82,12),(69,5),(80,15),
          (78,0),(73,0),(67,0),(76,0),(90,0),(88,0),(291,0)]
    old_game=[(87,1),(83,3),(65,4),(68,2),(32,7),(341,8),(340,16),(70,11),(71,12),(69,5),(86,9),(256,15)]
    (folder/'preferences.cfg').write_text('ashen input 2\n1 30\n'+''.join(f'{k} {b}\n' for k,b in menu+old_game))
    (folder/'worlds').mkdir(exist_ok=True)
    return folder/'worlds'/'inventory.realm'


def swim_to_bank(exe, source, root, original):
    folder=root/'shore'
    path=fixture(source,folder)
    lines=original.copy()
    fields=lines[3].split()
    count=int(fields[0])
    edits=dict(tuple(map(int,line.split())) for line in lines[4:4+count])
    water=dict(tuple(map(int,line.split())) for line in lines[4+count:4+count+int(fields[1])])
    # Shape a known lip into the generated river. The same blocks, meshes,
    # volumetric water and character controller are used in normal gameplay.
    for x in range(62,77):
        for z in range(82,87):
            for y in range(0,10):
                k=((y+300)*160+z)*160+x
                bed=y==0 or (x>=68 and y<=4)
                edits[k]=5 if bed else 0
                if not bed and y<=3:
                    water[k]=16
                else:
                    water.pop(k,None)
    fields[:2]=[str(len(edits)),str(len(water))]
    fields[76:]=['300','0','0','15']
    lines[2]=f"63.5 2.0 84.5 1.5707963 0.045 {lines[2].split()[5]} 100 0"
    lines[3]=' '.join(fields)
    lines=lines[:4]+[f'{k} {v}' for table in (edits,water) for k,v in table.items()]
    path.write_text('\n'.join(lines)+'\n','utf8')
    a=Replay();open_world(a)
    a.f+=3;a.event(a.f,2,341);a.event(a.f,2,87)
    a.shot(25)
    a.f+=2;a.event(a.f,2,32)
    a.f+=115
    for key in (87,341,32):a.event(a.f,1,key)
    a.shot(65);quit_world(a);a.run(exe,folder,'--resume-replay')
    x,y,z=map(float,path.read_text('utf8').splitlines()[2].split()[:3])
    assert 69<x<77 and y>=4.99 and 82<z<87,(x,y,z)


def run(exe, source, root):
    folder=root/'day'
    path=fixture(source,folder)
    lines=next((source/'worlds').glob('*.realm')).read_text('utf8').splitlines()
    lines[0]='ASHEN_WORLD_2'
    lines[1]='"Túi đồ" 0 138921 1 1'
    lines[2]='80.5 15.001 104.5 -0.34 0.23 36 100 0'
    # Old hotbar contains stone, timber and two stacks of sand. Bag begins empty.
    lines[3]=' '.join(lines[3].split()[:3])+' 0 3 8 8 12 5 5 5 7 1 4'+' 0 0'*4
    path.write_text('\n'.join(lines)+'\n','utf8')
    a=Replay()
    open_world(a)                    # stone
    a.key(69);a.shot(12)             # pack
    drag(a,(456,498),(395,243))      # timber into pack
    drag(a,(395,243),(395,498))      # swap timber and stone
    drag(a,(395,243),(456,498))      # stone back into belt
    drag(a,(580,498),(519,498))      # merge sand
    drag(a,(519,498),(260,350))
    drag(a,(640,498),(395,243))
    a.click(395,243);a.click(260,350)
    a.shot();a.key(69);a.key(81);a.shot(25)    # held timber
    a.key(57);a.shot(20)             # empty right hand
    a.key(256);a.shot(15);a.click(635,375);a.shot(15)  # esc > settings
    a.key(256);a.shot(15);a.click(635,300);a.shot(12)  # pause > resume
    quit_world(a)
    a.run(exe,folder,'--resume-replay')
    saved=path.read_text('utf8').splitlines()
    fields=saved[3].split()
    assert saved[0]=='ASHEN_WORLD_4' and fields[3]=='8',fields[:8]
    assert list(map(int,fields[4:12]))==[8,11,3,8,0,0,0,0],fields[4:12]
    assert list(map(int,fields[22:26]))==[0,0,0,0],fields[22:26]
    assert sum(map(int,fields[5:76:2]))==19 and 102.15<float(fields[76])<102.38,fields[76:]
    drop_index=next(i for i,line in enumerate(saved) if line.startswith('stackDrops '))
    count=int(saved[drop_index].split()[1])
    dropped=sorted((int(row.split()[0]),int(row.split()[8])) for row in saved[drop_index+1:drop_index+1+count])
    assert dropped==[(1,4),(5,12),(8,1)],dropped
    log=folder.with_suffix('.log').read_text(errors='replace')
    assert 'first-person right arm' in log and 'failed to compile' not in log.lower()
    for phase,name in ((300,'noon'),(900,'midnight')):
        dest=root/name
        path=fixture(source,dest);fields[76]=str(phase);fields[3]='0'
        saved[2]=f"80.5 15.001 104.5 -0.34 0.47 {saved[2].split()[5]} 100 0"
        saved[3]=' '.join(fields);path.write_text('\n'.join(saved)+'\n','utf8')
        b=Replay();open_world(b);b.key(69);b.shot(8);b.key(69);quit_world(b)
        b.run(exe,dest,'--resume-replay')
        restored=path.read_text('utf8').splitlines()[3].split()
        assert phase<float(restored[76])<phase+2 and restored[4:76]==fields[4:76],(phase,restored[76],[(i,a,b) for i,(a,b) in enumerate(zip(fields[4:76],restored[4:76])) if a!=b])
    def brightness(name):
        with Image.open(root/name/'frame-01.png') as im:
            return ImageStat.Stat(im.crop((5,10,1240,240)).convert('L')).mean[0]
    assert brightness('noon')>brightness('midnight')+30
    with Image.open(folder/'frame-04.png') as wood, Image.open(folder/'frame-05.png') as hand:
        diff=ImageChops.difference(wood.convert('RGB'),hand.convert('RGB')).crop((750,380,1170,660))
        assert max(ImageStat.Stat(diff).mean)>3
    swim_to_bank(exe,source,root,saved)
    print('PASS: playable river exit, drag/drop, swap, merge, Q, outside drag and click drop, held/empty hand, settings return, legacy save and day/night rendering.')


if __name__=='__main__':
    run(*(Path(arg).resolve() for arg in sys.argv[1:4]))
