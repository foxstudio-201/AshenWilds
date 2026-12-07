"""Native GPU regression. Keep the camera and time fixed and modify one occluder or setting."""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from check_inventory import fixture,quit_world
from check_cape_art import Replay


def capture(exe,source,out,name,pose,phase=215,pier=False,effect=None,basin=False):
    folder=out/name
    dest=fixture(source,folder)
    lines=next((source/'worlds').glob('*.realm')).read_text('utf8').splitlines()
    lines[0]='ASHEN_WORLD_3';lines[1]='"River light" 1 138921 1 1'
    lines[2]=' '.join(map(str,pose))+' 0 100 0'
    edits_count=int(lines[3].split()[0])
    edits=dict(tuple(map(int,s.split())) for s in lines[4:4+edits_count])
    water=dict(tuple(map(int,s.split())) for s in lines[4+edits_count:])
    if basin:
        for z in range(75,91):
            for x in range(54,67):
                for y in range(-1,13):
                    k=((y+300)*160+z)*160+x
                    edits[k]=5 if y==-1 else 8 if pier and x in (59,60) and z==79 and y>=4 and y<=10 else 0
                    if 0<=y<=3:water[k]=16
                    else:water.pop(k,None)
    lines[3]=f'{len(edits)} {len(water)} 0 8 '+'0 0 '*36+f'{phase} 0 1 15'
    dest.write_text('\n'.join(lines[:4]+[f'{k} {v}' for table in (edits,water) for k,v in table.items()])+'\n','utf8')
    a=Replay();a.key(257)
    if effect:
        for _ in range(4):a.key(264)
        a.key(257);a.key(263 if effect=='rays' else 262)
        if effect=='rays':a.key(264)
        a.key(257);a.key(257);a.key(256)
        for _ in range(3):a.key(265)
    else:a.key(264)
    a.key(257);a.key(257);a.shot(115);quit_world(a);a.run(exe,folder,'--resume-replay')
    log=folder.with_suffix('.log').read_text(errors='replace')
    assert 'authored leaf cell' in log and 'failed to compile' not in log.lower() and 'failed to link' not in log.lower(),name
    with Image.open(folder/'frame-01.png') as im:return im.convert('RGB')


def main(exe,source,out):
    view=(60.5,4.1,87.5,0,-.17)
    pond=capture(exe,source,out,'open',view,basin=True)
    pier=capture(exe,source,out,'reflected',view,basin=True,pier=True)
    wet=capture(exe,source,out,'submerged',(60.5,.25,87.5,0,.08),basin=True,pier=True)
    # The wood starts above the water line. Its mirror image changes pixels well below that line.
    delta=ImageChops.difference(pond,pier).crop((488,428,694,570))
    assert max(ImageStat.Stat(delta).mean)>2,ImageStat.Stat(delta).mean
    r,g,b=ImageStat.Stat(wet.crop((140,270,1040,570))).mean
    assert min(g,b)>r*1.22,(r,g,b)
    forest=(71.5,15.8,98.5,-1.35,.085)
    lit=capture(exe,source,out,'shafts',forest,545)
    off=capture(exe,source,out,'no-shafts',forest,545,effect='rays')
    shade=capture(exe,source,out,'no-shadows',forest,545,effect='shadows')
    for other in (off,shade):
        diff=ImageStat.Stat(ImageChops.difference(lit,other).crop((70,90,1140,596)))
        assert max(diff.mean)>.3,diff.mean
    print('PASS: reflected landmark, underwater absorption, shadowed shafts, cascade shadows and authored leaf mesh.')


if __name__=='__main__':main(*(Path(a).resolve() for a in sys.argv[1:]))
