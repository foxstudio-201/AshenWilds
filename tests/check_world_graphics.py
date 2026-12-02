"""Compare bloom on/off in the same playable world through the actual Settings screen."""
from pathlib import Path
import shutil
import sys
from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay


def capture(exe, source, folder, disable):
    folder.mkdir(parents=True,exist_ok=True)
    for filename in ('character.name','appearance.cfg','character-library.cfg'):
        shutil.copyfile(source/filename,folder/filename)
    realm,=list((source/'worlds').glob('*.realm'))
    world=realm.read_text('utf8').splitlines()
    # Exercise 0.2.0 migration and place the camera on the landing terrace.
    world[1]=world[1].rsplit(' ',4)[0]+' 0 '+' '.join(world[1].split()[-3:]);world[0]='ASHEN_WORLD_1';world[2]='80.5 15.02 104.5 -0.34 0.045 17 100 0'
    world[3]=' '.join(world[3].split()[:3])
    saves=folder/'worlds';saves.mkdir(exist_ok=True)
    (saves/'legacy.realm').write_text('\n'.join(world)+'\n','utf8')
    a=Replay();a.key(257)
    for _ in range(4):a.key(264)
    a.key(257);a.key(263)
    if disable:a.key(257);a.key(257)
    else:a.f+=6
    a.key(256);a.key(265);a.key(265);a.key(265);a.key(257);a.key(257)
    a.shot(120);a.key(57);a.shot(10);a.key(256);a.click(630,447);a.key(265);a.key(265);a.key(257)
    a.run(exe,folder,'--resume-replay')
    saved=(saves/'legacy.realm').read_text().splitlines()
    data=list(map(int,saved[3].split()[:76]))
    assert saved[0]=='ASHEN_WORLD_4' and data[3:6]==[8,3,17],data
    with Image.open(folder/'frame-01.png') as im:return im.convert('RGB')


if __name__=='__main__':
    exe,source,out=map(lambda s:Path(s).resolve(),sys.argv[1:])
    lit=capture(exe,source,out/'on',False)
    off=capture(exe,source,out/'off',True)
    diff=ImageChops.difference(lit,off).crop((0,140,1280,580))
    assert sum(ImageStat.Stat(diff).sum)>10000, 'Gameplay bloom has no measurable effect'
    assert sum(ImageStat.Stat(lit).sum)>sum(ImageStat.Stat(off).sum),'Bloom did not brighten the scene'
    print('PASS: gameplay bloom, nine slots, version-one inventory and selection persistence')
