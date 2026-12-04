from pathlib import Path
import sys

from PIL import Image, ImageChops
from check_cape_art import Replay
from check_inventory import fixture, quit_world


def reflected_wall(exe, profile, directory, wall_material, river):
    save = fixture(profile, directory)
    cells, fluid = {}, {}
    for x in range(34652, 34691):
        for z in range(19915, 19940):
            cells[x, -60, z] = 3 if x < 34672 else 297
            if river and 34653 <= x < 34672 and 19923 < z < 19939:
                cells[x, -61, z] = 3
                cells[x, -60, z] = 0
                fluid[x, -60, z] = 16
        for y in range(-60, -43):
            cells[x, y, 19923] = wall_material
    data = [
        'ASHEN_WORLD_5', '"Rain terraces" 1 0 1 2 1',
        '34671.5 -58.5 19936.5 0 -.24 0 100 0',
        f'{len(cells)} {len(fluid)} 0 0 ' + '0 0 ' * 36 + '287 0 1 15',
    ]
    for table in (cells, fluid):
        for (x, y, z), value in table.items():
            key = (1 << 60) | (x << 34) | (z << 10) | (y + 300)
            data.append(f'{key} {value}')
    # This seed has saturated soil on both terraces as rain tapers off.
    save.write_text('\n'.join(data + ['calendarDay 12', 'weatherTime 1984']) + '\n', encoding='utf-8')
    (directory / 'graphics.cfg').write_text(
        'AWG2\nvsync 0\nframeCap 5\nbounce 0\nbloom 0\nrays 0\n', encoding='ascii')
    replay = Replay()
    for key in (257, 264, 257, 257):
        replay.key(key)
    replay.shot(250)
    replay.f += 2
    replay.event(replay.f, 2, 68)
    replay.shot(7)
    replay.shot(5)
    replay.f += 2
    replay.event(replay.f, 1, 68)
    quit_world(replay)
    replay.run(exe, directory, '--resume-replay')
    captures = []
    for frame in range(1, 4):
        with Image.open(directory / f'frame-{frame:02}.png') as image:
            captures.append(image.convert('RGB'))
    return captures


def check_surfaces(exe, profile, output, river):
    wood = reflected_wall(exe, profile, output / 'wood', 8, river)
    snow = reflected_wall(exe, profile, output / 'snow', 6, river)
    left = 'river' if river else 'full block'
    for frame, (wood_frame, snow_frame) in enumerate(zip(wood, snow), 1):
        difference = ImageChops.difference(wood_frame, snow_frame).convert('L')
        for terrace, box in [(left, (100, 405, 600, 580)), ('half', (710, 390, 950, 550))]:
            changed = sum(difference.crop(box).histogram()[7:])
            assert changed > 120, f'frame {frame}, {terrace}: only {changed} reflected pixels changed'
            print(f'PASS: frame {frame}, {terrace}, {changed} pixels responded to wall material')


if __name__ == '__main__':
    exe, profile, output = (Path(arg).resolve() for arg in sys.argv[1:])
    check_surfaces(exe, profile, output / 'terraces', False)
    check_surfaces(exe, profile, output / 'riverbank', True)
