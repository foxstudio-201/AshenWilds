from pathlib import Path
import shutil
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay


def run(exe, profile, preview, saved, skip=False):
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary) / 'profile'
        folder.mkdir()
        if saved:
            for name in ('character.name', 'appearance.cfg', 'character-library.cfg'):
                shutil.copyfile(profile / name, folder / name)
            (folder / 'graphics.cfg').write_text('AWG2\naspect 4\n', encoding='ascii')
        replay = Replay()
        if skip:
            replay.key(32, 228)
            replay.shot(42)
        else:
            for frame in (60, 167, 185, 240, 329, 347, 362, 402):
                replay.f = frame - 3
                replay.shot(0)
        if not saved:
            replay.text('Aster')
            replay.key(257)
            replay.key(257, 10)
        replay.key(265, 10)
        replay.key(257)
        replay.run(exe, folder, '--resume-replay' if saved else '--replay')
        frames = []
        for file in sorted(folder.glob('frame-*.png')):
            with Image.open(file) as shot:
                frames.append(shot.convert('RGB'))
        if not skip:
            studio, between, rising, logos, falling, transition, reveal, next_page = frames
            width, height = logos.size
            assert studio.getbbox() and studio.getpixel((width//2, height//2)) != (0,0,0)
            assert max(between.getextrema()[0]) <= 1 and max(transition.getextrema()[0]) <= 1
            scale = min((height * 4/3 if saved else width)/1280, height/720)
            start = .5 * (width-770*scale)
            for logo_width in (150, 220, 232):
                rect = (round(start), 0, round(start+logo_width*scale), height)
                bounds = logos.crop(rect).getbbox()
                assert bounds and abs(bounds[1]+bounds[3]-height) <= 3
                assert bounds[2]-bounds[0] >= logo_width*scale*.93
                energies = [ImageStat.Stat(im.crop(rect).convert('L')).sum[0] for im in (rising,logos,falling)]
                assert all(.35 < v/energies[1] < .65 for v in (energies[0],energies[2])), energies
                start += (logo_width+84)*scale
            assert sum(ImageStat.Stat(reveal).mean) < sum(ImageStat.Stat(next_page).mean)*.8
            if not saved:
                preview.parent.mkdir(parents=True, exist_ok=True)
                logos.save(preview)
        assert (folder/'character.name').read_text('utf8').strip()
        print('PASS', 'skip' if skip else 'automatic fade', 'saved' if saved else 'new profile', flush=True)
        return frames[-1]


if __name__ == '__main__':
    exe, profile, preview = (Path(arg).resolve() for arg in sys.argv[1:])
    run(exe, profile, preview, False)
    title = run(exe, profile, preview, True)
    skipped = run(exe, profile, preview, True, True)
    menu = (75, 95, 450, 555)
    assert sum(ImageStat.Stat(ImageChops.difference(title, skipped).crop(menu)).mean)/3 < 12
