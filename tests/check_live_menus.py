from pathlib import Path
import re
import sys

from check_cape_art import Replay
from check_inventory import fixture, quit_world


def play(exe, profile, directory, waits, distance):
    save = fixture(profile, directory)
    pool = [(x, 48 + z) for x in range(54, 58) for z in range(3)]
    edits = [f'{((-61 + 300) * 160 + z) * 160 + x} 283' for x, z in pool]
    save.write_text('\n'.join([
        'ASHEN_WORLD_5', '"Thermal springs" 1 0 1 2 1',
        '55.5 -60 53.5 0 -.34 0 100 0',
        f'{len(pool)} 0 0 0 ' + '0 0 ' * 36 + '287 0 1 15',
        *edits, 'calendarDay 12', 'weatherTime 150',
    ]) + '\n', encoding='utf-8')
    (directory / 'graphics.cfg').write_text(
        f'AWG2\nvsync 0\nframeCap 5\nviewDistance {distance}\n', encoding='ascii')
    replay = Replay()
    for key in (257, 264, 257, 257):
        replay.key(key)
    replay.shot(245)
    for key, wait in zip((69, 77, 84), waits):
        replay.key(key)
        replay.shot(5 + wait)
        replay.key(256 if key == 84 else key)
    replay.key(256)
    replay.shot(5 + waits[3])
    replay.click(635, 370)
    replay.shot(5 + waits[4])
    replay.key(256)
    replay.key(256)
    quit_world(replay)
    replay.run(exe, directory, '--resume-replay')
    saved = save.read_text(encoding='utf-8').splitlines()
    header = saved[3].split()
    assert sum(map(int, header[5:76:2])) == 0
    log = directory.with_suffix('.log').read_text(errors='replace')
    events = re.search(r'6 captures, (\d+)/(\d+) events', log)
    assert events and events[1] == events[2] and 'REALM: playable seed' in log
    assert 'failed to compile' not in log.lower()
    if distance == 9:
        assert re.search(r'TERRAIN: uploaded [1-9]\d* block chunks', log)
    return float(header[76]), float(next(s.split()[1] for s in saved if s.startswith('weatherTime ')))


if __name__ == '__main__':
    exe, profile, root = (Path(arg).resolve() for arg in sys.argv[1:])
    base = play(exe, profile, root / 'baseline', [0] * 5, 0)
    for i, menu in enumerate(('inventory', 'map', 'chat', 'menu', 'settings')):
        waits = [0] * 5
        waits[i] = 60
        current = play(exe, profile, root / menu, waits, 9 if menu == 'settings' else 0)
        for clock, reference in zip(current, base):
            assert abs(clock - reference - 1.0) < .055, (menu, current, base)
        print(f'PASS: {menu}, world and weather advanced by {current[0]-base[0]:.3f} and {current[1]-base[1]:.3f} seconds', flush=True)
