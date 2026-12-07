"""Drive world creation through the Windows build, capture the intro and resume the saved realm."""
from pathlib import Path
import sys
import wave
from PIL import Image, ImageChops, ImageOps, ImageStat
from check_cape_art import Replay


def arrival_time(exe):
    duration=21.8+.4
    for i in range(1,4):
        with wave.open(str(exe.parent/f"assets/audio/genesis/en_{i}.wav")) as wav:
            duration+=wav.getnframes()/wav.getframerate()+.15
    return duration

def main(exe, directory, story=False):
    directory.mkdir(parents=True, exist_ok=True)
    session=directory/("origin" if story else "voyage")
    a=Replay()
    a.key(257);a.text("Phu\u031bo\u031bng");a.key(257);a.click(480,647)
    a.key(257);a.shot(39);a.event(a.f+2,7,403,193);a.shot()
    a.click(200 if story else 575,365);a.text("Firstlight")
    a.click(830,267);a.click(814,341);a.text("138921");a.shot()
    a.click(810,551)
    create=a.f
    if story:
        arrival=arrival_time(exe)
        moments=(1.85,5.95,10.15,12.14,14.40,19.2,20.75,24.4,arrival+.45,arrival+1.24,arrival+3.6)
    else:
        moments=(.65,6.5)
    for seconds in moments:
        a.shot(create+round(seconds*60)-a.f-3)
    a.f+=5;a.event(a.f,2,87);a.f+=28;a.event(a.f,1,87)
    a.key(256);a.click(630,447);a.key(264);a.key(257);a.shot()
    a.key(257);a.shot(110);a.key(256);a.click(630,447)
    a.key(265);a.key(265);a.key(257)
    a.run(exe,session,"--replay")
    assert (session/"character.name").read_text("utf8").strip()=="Phương"
    files=list((session/"worlds").glob("*.realm"));assert len(files)==1,files
    lines=files[0].read_text("utf-8").splitlines()
    assert lines[1]==f'"Firstlight" {0 if story else 1} 138921 1 1 0',lines[:3]
    assert abs(float(lines[2].split()[2])-104.5)>.1,lines[2]
    if not story:
        with Image.open(session/"frame-04.png") as shot, Image.open(exe.parent/"assets/ui/creative_landscape.png") as art:
            expected=ImageOps.fit(art.convert("RGB"),shot.size,method=Image.Resampling.NEAREST)
            region=(0,0,shot.width,int(shot.height*.65))
            diff=ImageChops.difference(shot.convert("RGB").crop(region),expected.crop(region))
            assert max(ImageStat.Stat(diff).mean)<8, "Creative loading artwork did not render"
    print(f"PASS: {'Survival' if story else 'Creative'}, seed, loading, keyboard travel, save-to-title and reopen")


if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
