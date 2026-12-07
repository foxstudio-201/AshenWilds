"""Exercise the hardware settings and a lethal fall using a disposable real save."""
from pathlib import Path
from shutil import copyfile
import sys
from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay
from check_inventory import quit_world
from check_swim_actions import save_test_world


def hardware(exe, source, root):
    folder=root/'hardware'
    folder.mkdir(parents=True,exist_ok=True)
    for name in ('character.name','appearance.cfg','character-library.cfg'):
        copyfile(source/name,folder/name)
    (folder/'worlds').mkdir(exist_ok=True)
    copyfile(next((source/'worlds').glob('*.realm')),folder/'test.realm')
    (folder/'test.realm').replace(folder/'worlds'/'hardware.realm')
    a=Replay();a.key(257)
    for _ in range(4):a.key(264)
    a.key(257);a.key(258);a.key(263)
    a.click(420,418);a.shot(5)          # contact shadows alone
    a.click(420,377);a.shot(12)         # DLSS Quality plus DXR
    a.click(420,377);a.shot(9);a.click(420,377);a.shot(9)
    a.click(420,377);a.click(420,418);a.shot(5)  # release both features
    a.click(420,377);a.click(420,418);a.shot(8)   # recreate targets and history
    a.key(256)
    for _ in range(3):a.key(265)
    a.key(257);a.key(257);a.shot(135);a.key(294);a.event(a.f+2,2,87);a.shot(38);a.event(a.f+2,1,87)
    quit_world(a);a.run(exe,folder,'--resume-replay')
    log=folder.with_suffix('.log').read_text(errors='replace')
    assert 'NGX evaluated=1, DXR dispatched=1' in log and log.count('DXR: built')>=2,log[-1800:]
    for shot in folder.glob('frame-*.png'):
        assert max(ImageStat.Stat(Image.open(shot).convert('RGB')).stddev)>18,shot
    assert 'failed to compile' not in log.lower() and 'dispatch failed' not in log.lower()
    assert '853x480' in log and '640x360' in log
    # Compare the exact same title frame with the same camera and only DXR toggled.
    shots=[]
    for enabled in (False,True):
        sample=root/('rays-on' if enabled else 'rays-off')
        sample.mkdir(exist_ok=True)
        for name in ('character.name','appearance.cfg','character-library.cfg'):
            copyfile(source/name,sample/name)
        take=Replay();take.key(257)
        for _ in range(4):take.key(264)
        take.key(257);take.key(258);take.key(263)
        if enabled:take.click(420,418)
        else:take.f+=3
        take.key(256);take.event(take.f+2,7,900,200);take.shot(42);take.key(264);take.key(257)
        take.run(exe,sample,'--resume-replay')
        with Image.open(sample/'frame-01.png') as im:shots.append(im.convert('RGB').crop((540,430,1220,690)))
    delta=ImageStat.Stat(ImageChops.difference(*shots)).sum
    assert sum(delta)>10000 and sum(ImageStat.Stat(shots[0]).sum)>sum(ImageStat.Stat(shots[1]).sum),delta
    print('PASS: three DLSS modes, switch off/on, third-person gameplay and measurable DXR shadows')


def passage(exe,source,root):
    folder=root/'death';path=save_test_world(source,folder,False)
    lines=path.read_text('utf8').splitlines()
    lines[2]='84.5 25.1 98.5 0 0 1 35 0'
    path.write_text('\n'.join(lines)+'\n','utf8')
    a=Replay()
    for key in (257,264,257,257):a.key(key)
    a.shot(72);a.shot(40);a.shot(55);a.shot(125);a.shot(110)
    a.key(257);a.shot(45);a.shot(120);a.shot(150);a.shot(85)
    a.shot(90);a.event(a.f+2,2,87);a.shot(53);a.shot(81);a.event(a.f+2,1,87);a.shot(90)
    quit_world(a);a.run(exe,folder,'--resume-replay')
    log=folder.with_suffix('.log').read_text(errors='replace')
    assert 'HEALTH: 35 -> 0' in log and 'PASSAGE: death' in log and 'PASSAGE: player control restored' in log
    save=path.read_text('utf8').splitlines()
    assert save[2].split()[6]=='100' and save[3].split()[4:6]==['8','1'],save[:4]
    x,_,z=map(float,save[2].split()[:3])
    assert abs(x-80.5)<.03 and abs(z-104.5)<.03
    print('PASS: lethal fall, ragdoll, star, locked arrival, inventory retained')


def wounds(exe,source,root):
    folder=root/'hurt';path=save_test_world(source,folder,False)
    lines=path.read_text('utf8').splitlines();lines[2]='84.5 21.1 98.5 0 0 1 35 0'
    path.write_text('\n'.join(lines)+'\n','utf8')
    a=Replay()
    for key in (257,264,257,257):a.key(key)
    a.shot(65);a.shot(44);a.shot(27)
    for _ in range(7):a.shot(5)
    quit_world(a);a.run(exe,folder,'--resume-replay')
    hp=int(path.read_text('utf8').splitlines()[2].split()[6]);assert 0<hp<35,hp
    redness=[]
    for f in sorted(folder.glob('frame-*.png'))[1:]:
        image=Image.open(f).convert('RGB')
        red,green,_=ImageStat.Stat(image.crop((0,image.height-45,65,image.height))).mean
        redness.append(red-green)
    assert max(redness)>30 and max(redness)-min(redness)>10,redness
    print('PASS: damage vignette and low-health pulse, HP',hp)


if __name__=='__main__':
    method,executable,source,root=sys.argv[1:]
    globals()[method](*(Path(x).resolve() for x in (executable,source,root)))
