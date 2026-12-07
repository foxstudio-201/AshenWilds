from pathlib import Path
import sys
from PIL import Image, ImageStat
from check_cape_art import Replay
from check_inventory import fixture, quit_world


def room(exe, profile, folder, ore=False, drop=0):
    save = fixture(profile, folder)
    blocks = {}
    for x in range(50, 61):
        for z in range(47, 56):
            for y in range(-39, -33):
                key = ((y + 300) * 160 + z) * 160 + x
                wall = x in (50, 60) or z in (47, 48, 55) or y in (-39, -34)
                blocks[key] = 4 if wall else 0
                if ore and (x, y, z) == (55, -37, 48):
                    blocks[key] = 1158
    lines = ['ASHEN_WORLD_5', '"Mine glow" 0 0 1 2 0', '55.5 -38 53.5 0 -0.11 1 100 0',
             f'{len(blocks)} 0 0 0 1154 1' + ' 0 0' * 35 + ' 290 0 0 15',
             *(f'{key} {kind}' for key, kind in blocks.items()), 'weatherTime 290']
    if drop:
        lines.extend(['drops 1', f'{drop} 55.5 -37.999 49.65 0 0 0 1'])
    save.write_text('\n'.join(lines) + '\n', encoding='utf8')
    (folder / 'graphics.cfg').write_text('AWG2\nvsync 0\nframeCap 5\nviewDistance 0\nbloom 0\nbounce 0\n')
    replay = Replay()
    for key in (257, 264, 257, 257):
        replay.key(key)
    replay.shot(247)
    if drop:
        for key, wait in ((87, 4), (83, 75)):
            replay.f += wait
            replay.event(replay.f, 2, key)
            replay.f += 55
            replay.event(replay.f, 1, key)
        replay.shot(40)
    quit_world(replay)
    replay.run(exe, folder, '--resume-replay')
    if drop:
        saved = save.read_text().splitlines()
        assert not any(line.startswith(('drops ', 'stackDrops ')) for line in saved)
        slots = list(map(int, saved[3].split()[4:76]))
        assert (drop, 1) in zip(slots[::2], slots[1::2])


def green(folder, rect, frame=1):
    with Image.open(folder / f'frame-{frame:02}.png') as image:
        return ImageStat.Stat(image.convert('RGB').crop(rect)).mean[1]


def run(exe, profile, root):
    placed, neutral = root / 'placed', root / 'neutral'
    room(exe, profile, neutral, drop=1118)
    room(exe, profile, placed, ore=True)
    close_wall, far_wall = (764, 305, 782, 326), (330, 305, 350, 326)
    assert green(placed, close_wall) > green(neutral, close_wall) + 8
    assert abs(green(placed, far_wall) - green(neutral, far_wall)) < 3
    near_floor, far_floor = (660, 516, 681, 527), (775, 515, 790, 526)
    for name, kind in [('crystal', 1203), ('chip', 1243)]:
        folder = root / name
        room(exe, profile, folder, drop=kind)
        assert green(folder, near_floor) > green(neutral, near_floor) + 5
        assert abs(green(folder, far_floor) - green(neutral, far_floor)) < 3
        assert abs(green(folder, near_floor, 2) - green(neutral, near_floor, 2)) < 3
    print('PASS: bounded ore light, glowing raw and chip drops, and darkness after pickup.')


if __name__ == '__main__':
    run(*(Path(arg).resolve() for arg in sys.argv[1:4]))
