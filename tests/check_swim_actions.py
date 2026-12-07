"""Play third-person swim, dive, break, placement and strafe through the Windows input loop."""
from pathlib import Path
import sys
from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay
from check_traveler import dress_traveler
from check_inventory import fixture, open_world, quit_world

def key(x,y,z):
    return ((y+300)*160+z)*160+x

def save_test_world(source,folder,swimming):
    path=fixture(source,folder)
    dress_traveler(folder)
    edits,water={},{}
    if swimming:
        for x in range(55,72):
            for z in range(67,96):
                for y in range(-7,9):
                    boundary=(x in (55,71) or z in (67,95)) and y<4
                    edits[key(x,y,z)]=5 if y==-7 or boundary else 0
                    if not boundary and -7<y<4:water[key(x,y,z)]=16
        pose="63.5 3.1 88.5 0 -0.04"
    else:
        for x in range(76,94):
            for z in range(91,106):
                for y in range(14,21):edits[key(x,y,z)]=5 if y==14 else 0
        edits[key(84,16,95)]=3
        edits[key(84,16,94)]=8
        pose="84.5 15.001 98.5 0 0"
    inventory="0 0 "*36 if swimming else "8 1 "+"0 0 "*35
    header=['ASHEN_WORLD_4','"Animation" 0 138921 1 1',pose+f' {int(not swimming)} 100 0',
            f'{len(edits)} {len(water)} 0 0 '+inventory+'260 0 0 15']
    path.write_text('\n'.join(header+[f'{k} {v}' for data in (edits,water) for k,v in data.items()])+'\n','utf8')
    return path

def hold(a,code,pressed):
    a.f+=2
    a.event(a.f,2 if pressed else 1,code)

def orbit(a):
    hold(a,86,True)
    a.f+=2;a.event(a.f,7,68,348)
    a.shot(20)

def click_block(a,button):
    a.f+=3;a.event(a.f,6,button);a.event(a.f+1,5,button)

def run(exe,source,out):
    pool=out/"pool"
    saved=save_test_world(source,pool,True)
    a=Replay();open_world(a);a.key(294);a.shot(34)
    orbit(a)
    hold(a,87,True);a.shot(39)          # slow breaststroke
    hold(a,341,True);a.shot(29)         # fast crawl
    hold(a,340,True);a.shot(27)         # intentional descent
    for keycode in (340,341,87,86):hold(a,keycode,False)
    quit_world(a);a.run(exe,pool,'--resume-replay')
    p=saved.read_text('utf8').splitlines()[2].split()
    assert float(p[1])<1 and float(p[2])<85,p

    land=out/"bank"
    saved=save_test_world(source,land,False)
    b=Replay();open_world(b);b.key(294);b.shot(35);orbit(b)
    b.f+=3;b.event(b.f,6,0);b.shot(6);b.f+=65;b.event(b.f,5,0);b.f+=4
    click_block(b,1);b.shot(5);b.f+=30
    hold(b,86,False);b.f+=50
    hold(b,65,True);b.shot(35)
    hold(b,65,False);hold(b,68,True);b.shot(47)
    hold(b,68,False);quit_world(b);b.run(exe,land,'--resume-replay')
    lines=saved.read_text('utf8').splitlines()
    fields=lines[3].split()
    assert list(map(int,fields[4:8]))==[0,0,0,0] and 'drops 1' in lines,fields[4:8]
    edits=dict(tuple(map(int,row.split())) for row in lines[4:4+int(fields[0])])
    assert edits[key(84,16,95)]==8,'placed last timber, after breaking stone'
    for folder,frames in ((pool,(3,4,5,6)),(land,(3,4,5,6,7))):
        imgs=[Image.open(folder/f'frame-{idx:02d}.png').convert('RGB').crop((490,270,790,595)) for idx in frames]
        for first,second in zip(imgs,imgs[1:]):
            assert max(ImageStat.Stat(ImageChops.difference(first,second)).mean)>.75,folder
        log=folder.with_suffix('.log').read_text(errors='replace')
        assert 'Loaded animation: SwimFast' in log and 'failed to compile' not in log.lower(),folder
    print('PASS: third person swims, descends, swings, places the final held block and turns while strafing.')

if __name__=='__main__':
    run(*(Path(p).resolve() for p in sys.argv[1:4]))
