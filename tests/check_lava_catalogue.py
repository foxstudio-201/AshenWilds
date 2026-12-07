from pathlib import Path
import sys

from PIL import Image, ImageStat

from check_cape_art import Replay
from check_inventory import fixture, quit_world


def trial(exe, profile, folder, submerged=False):
    save = fixture(profile, folder)
    blocks = {}
    for x in range(50, 63):
        for z in range(47, 58):
            for y in range(-42, -32):
                shell = x in (50, 62) or z in (47, 57) or y in (-42, -33)
                pool = 51 <= x <= 61 and 48 <= z <= 53
                kind = 4 if shell or (y <= -39 and not pool) else 0
                if pool and not shell and y <= -39:
                    kind = 283
                blocks[((y + 300) * 160 + z) * 160 + x] = kind
    position = '56.5 -41 51.5 0 0' if submerged else '56.5 -38 55.5 0 -0.27'
    lines = ['ASHEN_WORLD_5', '"Lava pool" 1 0 1 2 0', position + ' 0 100 0',
             f'{len(blocks)} 0 0 0' + ' 0 0' * 36 + ' 290 0 0 15',
             *(f'{k} {v}' for k, v in blocks.items()), 'weatherTime 290']
    save.write_text('\n'.join(lines) + '\n', encoding='utf8')
    (folder / 'graphics.cfg').write_text('AWG2\nvsync 0\nframeCap 5\nviewDistance 0\n')
    r = Replay()
    for key in (257, 264, 257, 257):
        r.key(key)
    r.shot(247)
    if not submerged:
        r.key(69)
        r.click(270, 430)
        r.click(580, 136)
        r.text('coal')
        r.click(451, 235)
        r.click(448, 581)
        r.click(270, 490)
        r.click(580, 136)
        for _ in 'coal':
            r.key(259)
        r.shot()
        r.text('iron shovel')
        r.click(451, 235)
        r.click(513, 581)
        r.key(69)
    quit_world(r)
    r.run(exe, folder, '--resume-replay')
    with Image.open(folder / 'frame-01.png') as image:
        frame = image.convert('RGB')
    if submerged:
        red, green, blue = ImageStat.Stat(frame.crop((430, 215, 810, 410))).mean
        assert red > green * 1.25 and green > blue * 1.35, (red, green, blue)
    else:
        bank = [ImageStat.Stat(frame.crop((x-10, 306, x+10, 322))).mean for x in (320, 645, 955)]
        assert all(red > 100 and red > green * 1.3 for red, green, _ in bank), bank
        assert max(s[0] for s in bank) - min(s[0] for s in bank) < 30, bank
        fields = save.read_text(encoding='utf8').splitlines()[3].split()
        assert fields[4:8] == ['1161', '1', '1286', '1'], fields[4:8]


if __name__ == '__main__':
    exe, profile, root = (Path(p).resolve() for p in sys.argv[1:4])
    trial(exe, profile, root / 'surface')
    trial(exe, profile, root / 'submerged', submerged=True)
    print('PASS: coal ore and iron shovel from Creative tabs persist on the hotbar, and submerged lava renders amber.')
