"""Two views of the same actor, orbit without turning, sprint marks and their lifetime."""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from check_inventory import fixture,open_world,quit_world
from check_cape_art import Replay


def dress_traveler(out):
    # Dress the same actor used by title, shadow and colour passes.
    clothes=(out/'appearance.cfg').read_text().splitlines()
    for i in (1,5,6,7):clothes[i]='1 '+clothes[i].split()[1]
    (out/'appearance.cfg').write_text('\n'.join(clothes)+'\n')
    library=(out/'character-library.cfg').read_text('utf8').splitlines()
    for i,line in enumerate(library):
        if line.startswith('wayfarer '):library[i:i+len(clothes)]=clothes;break
    (out/'character-library.cfg').write_text('\n'.join(library)+'\n','utf8')


def run(exe,source,out):
    out.mkdir(parents=True,exist_ok=True)
    path=fixture(source,out)
    dress_traveler(out)
    # A level lane of sand, gravel, and mud, sun behind the player.
    lines=next((source/'worlds').glob('*.realm')).read_text('utf8').splitlines()
    fields=lines[3].split();edits={}
    for z in range(90,112):
        for x in range(65,100):
            edits[((314)*160+z)*160+x]=5 if x>=81 else 16 if x>=76 else 17
            for y in range(15,21):edits[((y+300)*160+z)*160+x]=0
    lines[:4]=['ASHEN_WORLD_4','"Footpath" 0 138921 1 1','87.5 15.001 100.5 -1.5707963 -0.39 0 100 0',
        f'{len(edits)} 0 0 8 '+'0 0 '*36+'75 0 0 15']
    path.write_text('\n'.join(lines[:4]+[f'{p} {b}' for p,b in edits.items()])+'\n','utf8')
    a=Replay();open_world(a);a.key(294);a.shot(44) # F5 -> chase
    a.f+=2;a.event(a.f,2,86);a.event(a.f+1,7,1120,346);a.shot(10)
    a.f+=2;a.event(a.f,1,86);a.shot(68)
    a.f+=3;a.event(a.f,2,341);a.event(a.f,2,87)
    a.shot(54);a.shot(58);a.shot(60)
    a.f+=2;a.event(a.f,1,87);a.event(a.f,1,341)
    a.shot(32);a.shot(590);a.key(294);a.shot(55);quit_world(a)
    a.run(exe,out,'--resume-replay')
    pose=path.read_text('utf8').splitlines()[2].split()
    assert float(pose[0])<76 and abs(float(pose[3])+1.5707963)<.03,pose
    def picture(i):
        with Image.open(out/f'frame-{i:02d}.png') as im:return im.convert('RGB')
    def diff(a,b,region):
        return max(ImageStat.Stat(ImageChops.difference(picture(a),picture(b)).crop(region)).mean)
    assert diff(1,2,(300,140,950,680))>10,'perspective'
    assert diff(2,3,(300,140,950,680))>8,'held orbit'
    assert diff(2,4,(300,140,950,680))<diff(2,3,(300,140,950,680)),'orbit release'
    assert diff(8,9,(240,420,1020,655))>.12,'fading tracks'
    print('PASS: first/third person, orbit and return, saved aim, sprint on sand/gravel/mud and fading tracks.')


if __name__=='__main__':run(*(Path(a).resolve() for a in sys.argv[1:]))
