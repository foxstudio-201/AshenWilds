from pathlib import Path
import math
import sys

from PIL import Image, ImageChops, ImageFilter, ImageStat
from check_cape_art import Replay
from check_cave_mining import voxel_key
from check_inventory import fixture, open_world, quit_world


def use(replay):
    replay.f += 3
    replay.event(replay.f, 6, 1)
    replay.event(replay.f + 1, 5, 1)


def run(exe, profile, output, facing, yaw, pitch, target, expected):
    folder = output / facing
    save = fixture(profile, folder)
    if facing=='no-bloom':
        (folder/'graphics.cfg').write_text('AWG2\nbloom 0\n','utf8')
    if facing=='no-shadows':
        (folder/'graphics.cfg').write_text('AWG2\nshadows 0\n','utf8')
    edits = {}
    for z in range(108, 119):
        for x in range(41, 52):
            for y in range(-85, -79):
                boundary = x in (41, 51) or z in (108, 118) or y in (-85, -80)
                edits[voxel_key(x, y, z)] = 3 if boundary else 0
    if facing != 'clear':
        edits[voxel_key(45, -84, 110)] = 3
        edits[voxel_key(45, -83, 110)] = 3
    belt = ' 267 1 0 0 15 1' + ' 0 0' * 33
    header = ['ASHEN_WORLD_4', '"Iron torch" 1 138921 1 1',
              f'46.5 -84 113.5 {yaw} {pitch} 2 100 0',
              f'{len(edits)} 0 0 0' + belt + ' 300 0 0 15']
    save.write_text('\n'.join(header + [f'{k} {v}' for k, v in edits.items()]) + '\n', 'utf8')
    replay = Replay()
    open_world(replay)
    replay.shot(25)
    replay.key(50)
    replay.shot(12)
    replay.key(49)
    use(replay)
    replay.key(50)
    replay.shot(20)
    if facing == 'wash':
        replay.key(51)
        use(replay)
        replay.shot(26)
    quit_world(replay)
    replay.run(exe, folder, '--resume-replay')
    rows = save.read_text('utf8').splitlines()
    count = int(rows[3].split()[0])
    saved = dict(tuple(map(int, row.split())) for row in rows[4:4+count])
    assert saved.get(voxel_key(*target)) == expected, (facing, [(k, v) for k, v in saved.items() if v>=267])
    if facing == 'wash':
        drop = next(row for row in rows if row.startswith('drops '))
        assert int(drop.split()[1]) == 1 and rows[rows.index(drop)+1].startswith('267 ')
    if facing == 'south':
        levels = []
        for frame in (2, 3, 4):
            with Image.open(folder / f'frame-{frame:02d}.png') as im:
                levels.append(ImageStat.Stat(im.convert('L').crop((400, 270, 620, 440))).mean[0])
        assert min(levels[0], levels[2]) > levels[1] + 12, levels
        print('Held / empty / mounted luminance', [round(v, 1) for v in levels])
    print('PASS', facing, flush=True)


def inspect(exe, profile, output, name):
    folder = output / name
    save = fixture(profile, folder)
    edits = {}
    water = {}
    if name == 'timber':
        for x in range(41, 52):
            for z in range(107, 119):
                edits[voxel_key(x, 145, z)] = 1
        for y in range(146, 150):
            edits[voxel_key(46, y, 110)] = 8
        for side, direction in ((-1, 2), (1, 0)):
            for stage in range(2):
                x = 46 + (stage + 1) * side
                edits[voxel_key(x, 148, 110)] = 31 + (stage*9+4)*4 + direction
                edits[voxel_key(x, 146, 110)] = 31 + (27+stage*9+4)*4 + direction
        camera = '46.5 146 115.1 0 0'
    else:
        for z in range(108, 119):
            for x in range(41, 52):
                for y in range(-85, -79):
                    edits[voxel_key(x,y,z)] = 3 if x in (41,51) or z in (108,118) or y in (-85,-80) else 0
        if name=='pool':
            for z in range(109,113):
                for x in range(44,49):
                    edits[voxel_key(x,-86,z)]=3
                    edits[voxel_key(x,-85,z)]=0
                    water[voxel_key(x,-85,z)]=16
            camera = '46.5 -84 113.5 0 -.38'
        elif name=='support':
            edits[voxel_key(47,-83,110)] = 3
            edits[voxel_key(48,-83,110)] = 270
            edits[voxel_key(48,-84,111)] = 267
            camera = '43.4 -84 110.5 1.570796 0'
        elif name=='bracket':
            edits[voxel_key(46,-83,109)] = 269
            camera = '48.0 -84 110.15 -1.06 -.065'
        else:
            camera = '46.5 -84 113.5 0 0'
    equipped = name in ('third','stride','pool')
    belt=(' 267 1' if equipped else ' 0 0')+' 0 0'*35
    header = ['ASHEN_WORLD_4', '"Torch detail" 1 138921 1 1', camera + f' {int(equipped)} 100 0',
              f'{len(edits)} {len(water)} 0 0' + belt + ' 300 0 0 15']
    save.write_text('\n'.join(header + [f'{k} {v}' for table in (edits,water) for k, v in table.items()]) + '\n','utf8')
    replay=Replay()
    open_world(replay)
    if name=='third':
        replay.key(294)
    replay.shot(42)
    if name=='support':
        replay.event(replay.f+2,6,0)
        replay.event(replay.f+3,5,0)
        replay.shot(20)
    if name=='stride':
        replay.event(replay.f+2,2,87)
        replay.shot(13)
        replay.event(replay.f+2,2,341)
        replay.shot(18)
        replay.event(replay.f+2,1,87)
        replay.event(replay.f+2,1,341)
    if equipped:
        replay.key(50)
        replay.shot(18)
    quit_world(replay)
    replay.run(exe,folder,'--resume-replay')
    assert 'REALM: playable seed' in folder.with_suffix('.log').read_text(errors='replace')
    if name=='support':
        rows=save.read_text('utf8').splitlines()
        count=int(rows[3].split()[0])
        blocks=dict(tuple(map(int,row.split())) for row in rows[4:4+count])
        assert blocks[voxel_key(47,-83,110)]==blocks[voxel_key(48,-83,110)]==0
        assert blocks[voxel_key(48,-84,111)]==267
        assert rows[rows.index('drops 1')+1].startswith('267 ')
    if name=='timber':
        with Image.open(folder/'frame-02.png') as im:
            branch=ImageStat.Stat(im.convert('RGB').crop((735,227,793,242))).mean
            trunk=ImageStat.Stat(im.convert('RGB').crop((610,275,662,320))).mean
            assert branch[0]<trunk[0]+55, (branch,trunk)
    if name=='third':
        levels=[]
        for frame in (2,3):
            with Image.open(folder/f'frame-{frame:02d}.png') as im:
                levels.append(ImageStat.Stat(im.convert('L').crop((740,280,870,390))).mean[0])
        assert levels[0]>levels[1]+10,levels
    if name=='pool':
        rows=save.read_text('utf8').splitlines()
        changed,wet=map(int,rows[3].split()[:2])
        conserved=dict(tuple(map(int,row.split())) for row in rows[4+changed:4+changed+wet])
        assert all(conserved.get(key)==units for key,units in water.items())
        with Image.open(folder/'frame-02.png') as lit, Image.open(folder/'frame-03.png') as dark:
            water_patch=(515,390,700,485)
            levels=[ImageStat.Stat(im.convert('L').crop(water_patch)).mean[0] for im in (lit,dark)]
            assert levels[0]>levels[1]+8,levels
    if name=='stride':
        positions=[]
        for frame in (2,3,4):
            with Image.open(folder/f'frame-{frame:02d}.png') as im:
                area=im.convert('RGB').crop((770,55,1040,390))
                ys=[y for y in range(area.height) for x in range(area.width)
                    if area.getpixel((x,y))[0]>246 and area.getpixel((x,y))[1]>190]
                assert ys
                positions.append(max(ys))
        assert max(positions)-min(positions)<8,positions
        assert float(save.read_text('utf8').splitlines()[2].split()[2])<113.1
    print('PASS',name,flush=True)


if __name__ == '__main__':
    exe, profile, output = (Path(arg).resolve() for arg in sys.argv[1:4])
    for case in [('south', 0, -.035, (46,-83,109), 269),
                 ('north', math.pi, -.035, (46,-83,117), 268),
                 ('east', -math.pi/2, -.035, (42,-83,113), 270),
                 ('west', math.pi/2, -.035, (50,-83,113), 271),
                 ('floor', 0, -.65, (46,-84,111), 267),
                 ('no-bloom', 0, -.035, (46,-83,109), 269),
                 ('no-shadows', 0, -.035, (46,-83,109), 269),
                 ('clear', 0, -.035, (46,-83,109), 269),
                 ('wash', 0, -.035, (46,-83,109), 0)]:
        run(exe, profile, output, *case)
    shadow=[]
    for name in ('south','clear','no-shadows'):
        with Image.open(output/name/'frame-04.png') as im:
            shadow.append(ImageStat.Stat(im.convert('L').crop((150,650,240,680))).mean[0])
    assert shadow[1]>shadow[0]+20,shadow
    assert shadow[2]>shadow[0]+15,shadow
    print('Pillar shadow / unobstructed floor / shadows disabled',[round(v,1) for v in shadow],flush=True)
    for frame in (2,4):
        with Image.open(output/'south'/f'frame-{frame:02d}.png') as on, Image.open(output/'no-shadows'/f'frame-{frame:02d}.png') as off:
            lit=(700,220,777,288)
            rgb=[ImageStat.Stat(im.convert('RGB').crop(lit)).mean for im in (on,off)]
            assert max(abs(a-b) for a,b in zip(*rgb))<6,(frame,rgb)
            if frame==2:
                behind=(250,330,295,440)
                values=[ImageStat.Stat(im.convert('L').crop(behind)).mean[0] for im in (on,off)]
                assert values[1]>values[0]+15,values
    print('PASS carried shadow and unoccluded stone color',flush=True)
    for frame,area in [(2,(780,65,1140,415)),(4,(590,238,692,349))]:
        with Image.open(output/'south'/f'frame-{frame:02d}.png') as on, Image.open(output/'no-bloom'/f'frame-{frame:02d}.png') as off:
            a,b=on.convert('L').crop(area),off.convert('L').crop(area)
            core=b.point(lambda v:255 if v>205 else 0)
            ring=ImageChops.subtract(core.filter(ImageFilter.MaxFilter(21)),core.filter(ImageFilter.MaxFilter(5)))
            assert ring.getbbox(),('no bright flame in region',frame)
            gain=ImageStat.Stat(ImageChops.subtract(a,b),ring).mean[0]
            assert gain>3,('missing bloom surrounding flame',frame,gain)
            print('Bloom halo gain',frame,round(gain,1),flush=True)
    for name in ('support','timber','bracket','third','stride','pool'):
        inspect(exe, profile, output, name)
