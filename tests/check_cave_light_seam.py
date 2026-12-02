from pathlib import Path
import sys

from PIL import Image, ImageStat
from check_cape_art import Replay
from check_inventory import fixture, open_world, quit_world
from check_cave_mining import voxel_key


def run(exe, profile, folder, source):
    path = fixture(profile, folder)
    edits = {}
    for z in range(102, 118):
        for x in range(39, 54):
            for y in range(-85, -79):
                wall = x in (39, 53) or z in (102, 117) or y in (-85, -80)
                edits[voxel_key(x, y, z)] = 3 if wall else 0
    target = voxel_key(46, -84, 110)
    camera = '46.5 -84 115.1 0 -0.25 0 100 0'
    if source == 'sky':
        for y in range(-80, 81):
            edits[voxel_key(46, y, 110)] = 0
    elif source == 'entrance':
        for y in range(-84, 81):
            edits[voxel_key(38, y, 110)] = 0
        target = voxel_key(39, -83, 110)
        camera = '43.2 -84 110.5 -1.570796 0 0 100 0'
    else:
        edits[target] = 267
    header = ['ASHEN_WORLD_4', '"Light seam" 1 138921 1 1',
              camera,
              f'{len(edits)} 0 0 0' + ' 0 0' * 36 + ' 300 0 0 15']
    path.write_text('\n'.join(header + [f'{k} {v}' for k, v in edits.items()]) + '\n', 'utf-8')
    replay = Replay()
    open_world(replay)
    replay.shot(24)
    if source != 'sky':
        replay.f += 3
        replay.event(replay.f, 6, 0)
        replay.event(replay.f + 1, 5, 0)
        replay.shot(24)
    quit_world(replay)
    replay.run(exe, folder, '--resume-replay')
    assert 'REALM: playable seed' in folder.with_suffix('.log').read_text(errors='replace')
    def brightness(frame, rect):
        with Image.open(folder / f'frame-{frame:02d}.png') as img:
            return ImageStat.Stat(img.convert('L').crop(rect)).mean[0]
    if source != 'sky':
        rows = path.read_text('utf-8').splitlines()
        count = int(rows[3].split()[0])
        saved = dict(tuple(map(int, r.split())) for r in rows[4:4 + count])
        assert saved[target] == 0, (source, target)
    if source == 'entrance':
        rect = (440, 410, 550, 460)
        before, after = (brightness(frame, rect) for frame in (2, 3))
        assert before < 22 and after > before + 15, (before, after)
        print(f'PASS: mined side entrance, cave wall {before:.1f} -> {after:.1f}')
        return
    with Image.open(folder / 'frame-02.png') as image:
        floor = image.convert('L')
        profile_values = [ImageStat.Stat(floor.crop((x, 390, x + 18, 402))).mean[0]
                          for x in range(708, 900, 18)]
    steps = [left - right for left, right in zip(profile_values, profile_values[1:])]
    if source == 'sky':
        assert max(map(abs, steps)) < 12 and profile_values[0] > profile_values[-1] + 3, profile_values
    else:
        assert min(steps) > -3 and max(steps) < 25 and sum(steps) > 45, profile_values
    for name, rect in [('source chunk', (540, 418, 565, 439)),
                       ('east chunk', (850, 408, 879, 431))]:
        lit = brightness(2, rect)
        if source == 'sky':
            assert lit > 18, (name, lit)
        else:
            dark = brightness(3, rect)
            assert dark < 20 and lit > dark + 10, (name, lit, dark)
            print(f'{name}: {lit:.1f} -> {dark:.1f}')
    print('PASS:', 'daylit shaft' if source == 'sky' else 'removed torch across chunk seam')


if __name__ == '__main__':
    exe, profile, output = (Path(arg).resolve() for arg in sys.argv[1:4])
    for source in ('torch', 'sky', 'entrance'):
        run(exe, profile, output / source, source)
