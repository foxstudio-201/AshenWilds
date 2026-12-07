"""Exercise real preview capture, page navigation, confirmation, cancel and selective delete."""
from pathlib import Path
import shutil
import sys
from PIL import Image, ImageStat
from check_cape_art import Replay
from check_inventory import fixture

def run(exe, source, root):
    folder=root/"gallery"
    original=fixture(source,folder)
    shutil.copyfile(next((source/"worlds").glob("*.realm")),original)
    data=original.read_text("utf8")
    paths=[original]
    for index in range(1,7):
        p=original.with_name(f"survey-{index}.realm")
        lines=data.splitlines()
        lines[1]='"Survey '+str(index)+'" '+lines[1].rsplit('" ',1)[1]
        pose=lines[2].split();pose[3]=str(index*.76);lines[2]=" ".join(pose)
        p.write_text("\n".join(lines)+"\n","utf8")
        paths.append(p)
    before={p.name:p.read_bytes() for p in paths}
    a=Replay();a.key(257);a.key(264);a.key(257);a.shot(159)
    a.click(206,648);a.shot(41)
    a.key(261);a.shot();a.key(256);a.shot()
    a.key(261);a.shot();a.click(767,430);a.shot(27)
    a.key(256);a.key(265);a.key(265);a.key(257)
    a.run(exe,folder,"--resume-replay")
    saves=original.parent
    assert len(list(saves.glob("*.realm")))==6
    removed,=list((saves/".trash").rglob("*.realm"))
    assert removed.name==original.name and removed.read_bytes()==before[removed.name]
    assert all(p.read_bytes()==before[p.name] for p in saves.glob("*.realm"))
    previews=list(saves.glob("*.preview.png"))
    assert len(previews)==6
    for p in previews:
        im=Image.open(p).convert("RGB")
        assert im.size==(480,270) and max(ImageStat.Stat(im).stddev)>12
    assert len({p.read_bytes() for p in previews})>=3
    assert removed.with_suffix(".preview.png").is_file()
    print("PASS: rendered seven world thumbnails, paged, canceled, removed one world with preview.")

if __name__=="__main__":run(*(Path(v).resolve() for v in sys.argv[1:]))
