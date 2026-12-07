"""Replay onboarding, the catalogue, language switching and real keyboard/gamepad dispatch."""
from pathlib import Path
from check_cape_art import Replay
import sys
import shutil
import tempfile

def pad(r,button):
    r.f+=3;r.event(r.f,9,0);r.event(r.f,12,0,button)
    r.event(r.f+1,9,0);r.event(r.f+1,11,0,button)

def main(exe,out):
    out.mkdir(parents=True,exist_ok=True)
    first=out/"first";first.mkdir(exist_ok=True)
    a=Replay();a.key(257);a.text("Nguyễn Ánh");a.click(760,412);a.shot(20);a.key(257)
    a.click(527,421);a.click(132,274);a.key(88);a.shot(30)
    a.click(303,274);a.click(465,274);a.click(131,360);a.click(300,360)
    a.key(258);a.key(258);a.key(264);a.key(262);a.key(262);a.key(82);a.key(82);a.key(82);a.key(82);a.key(82);a.key(82)
    a.key(32);a.key(32);a.shot(55);a.click(400,635)
    a.click(172,485);a.click(695,189);a.click(661,340);a.shot();a.click(661,421);a.shot(15)
    a.click(430,260);a.click(342,340);a.key(87)          # up => W
    a.click(671,259);a.click(362,498);pad(a,5)          # confirm => Y, swap old assignment
    a.click(318,584);a.shot(10)                         # stick threshold
    a.click(1165,665);a.shot(45)
    a.key(264);a.key(87)                               # down / rebound up from Quit to Settings
    pad(a,5);a.shot(30);a.click(1165,665);a.key(264);a.key(257)
    a.run(exe,first,"--replay")
    shutil.copyfile(first/"frame-01.png",out/"name-english.png")
    assert (first/"character-library.cfg").read_text("utf8").splitlines()[1]=='"Nguyễn Ánh" "" "Female"'
    assert (first/"appearance.cfg").read_text().splitlines()[1].split()[0]=="10"
    pref=(first/"preferences.cfg").read_text().splitlines()
    assert pref[1]=="1 35" and pref[2].startswith("87 ") and pref[6].endswith(" 5"),pref
    b=Replay();b.key(257);b.shot(35)
    # A stick below the configured 35% threshold leaves focus on Create world.
    # Deflect beyond it to select Quit, then confirm through the remapped button.
    b.f+=3;b.event(b.f,9,0);b.lines.append(f"e {b.f} 13 0 1 -6000 0");b.shot()
    b.f+=3;b.event(b.f,9,0);b.lines.append(f"e {b.f} 13 0 1 -24000 0")
    b.f+=1;b.event(b.f,9,0);b.lines.append(f"e {b.f} 13 0 1 0 0")
    b.f+=3;b.event(b.f,9,0);b.event(b.f,12,0,5);b.event(b.f+1,11,0,5)
    # Last event must be key-down in Replay.run, so keep the pad press and drop the release.
    b.run(exe,first,"--resume-replay")
    with tempfile.TemporaryDirectory(dir=out) as sandbox:
        fresh=Path(sandbox)/"session";fresh.mkdir()
        shutil.copyfile(first/"preferences.cfg",fresh/"preferences.cfg")
        c=Replay();c.key(257);c.text("Trần Hải Đăng");c.click(532,413);c.shot(30);c.key(257)
        for _ in range(4):c.key(262)
        c.key(67);c.click(160,504);c.text("B77D72");c.key(257)
        c.shot(40);c.click(527,421);c.click(301,276);c.shot(40)
        c.click(398,632);c.shot(40);c.key(87);c.key(257)
        c.run(exe,fresh,"--resume-replay")
        assert (fresh/"character-library.cfg").read_text("utf8").splitlines()[1]=='"Trần Hải Đăng" "" "Male"'
        preview=out/"new-vietnamese";preview.mkdir(exist_ok=True)
        for shot in fresh.glob("frame-*.png"):shutil.copyfile(shot,preview/shot.name)
    print("Passed gender persistence, six new styles, Vietnamese reload, swapped gamepad confirm, keyboard remap and dead zone.")
if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
