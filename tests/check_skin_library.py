"""Exercise the model slots, skin library, profile and title navigation on a native build."""
from pathlib import Path
import sys
import shutil
import tempfile
from PIL import Image, ImageChops
from check_cape_art import Replay


def quit_title(r):
    r.key(265);r.key(257)


def main(exe, root):
    root.mkdir(parents=True,exist_ok=True)
    session=root/"session"
    a=Replay()
    a.key(257);a.text("Aster");a.key(257)
    a.click(295,275)                 # Side sweep
    a.click(289,166)                 # Clothing
    a.click(292,275)                 # Ranger tunic
    a.click(289,211)                 # Legwear
    a.click(292,275)                 # Field trousers
    a.shot(40);a.click(398,633)
    a.shot(40)                       # Title
    a.click(1210,59);a.click(521,141)
    a.text("Lư An");a.key(268);a.key(262);a.key(262);a.text("\u0303")
    a.key(258);a.text("2");a.click(595,323);a.text("3")
    a.key(258);a.click(178,429);a.key(262);a.text("Nam");a.shot(20)
    a.click(457,581)
    a.click(180,624)                 # Create another skin
    a.click(290,364)                 # High knot
    a.key(67);a.click(165,504);a.text("923B64");a.key(257)
    a.click(290,168);a.click(463,276) # Court doublet
    a.click(413,508)                 # Dye
    a.click(471,208);a.click(464,276) # High greaves
    a.click(398,633);a.shot(45)       # Second active
    a.click(160,341);a.shot(35)       # Apply first, no editor
    a.click(180,624);a.click(460,276);a.click(110,636) # Cancel third
    a.click(1160,666);a.shot(40)      # Back at title
    quit_title(a);a.run(exe,session,"--replay")
    manifest=session/"character-library.cfg"
    lines=manifest.read_text("utf-8").splitlines()
    assert lines[1]=='"Lữ An" "23" "Female"' and lines[2]=="0 2",lines[:3]
    looks=[i for i,x in enumerate(lines) if x=="wayfarer 4"]
    assert len(looks)==2
    assert lines[looks[0]+1].startswith("1 ") and lines[looks[1]+1].startswith("4 ")
    assert lines[looks[0]+5].startswith("1 ") and lines[looks[1]+5].startswith("2 ")
    assert lines[looks[1]+13].split()[0]==str(0x923B64)
    assert (session/"character.name").read_text("utf-8").strip()=="Lữ An"
    # Model pixels, away from selection outlines, must distinguish these two outfits.
    with Image.open(session/"frame-04.png") as im:
        first=im.crop((122,290,198,391)).convert("RGB")
        second=im.crop((310,290,386,391)).convert("RGB")
        delta=ImageChops.difference(first,second)
        raw=delta.tobytes()
        assert sum(max(raw[i:i+3])>35 for i in range(0,len(raw),3))>400
    reopened=root/"reopened";reopened.mkdir(exist_ok=True)
    # Reopen from the library alone and equip the second model.
    (reopened/manifest.name).write_bytes(manifest.read_bytes())
    b=Replay();b.key(257);b.key(80);b.click(354,347);b.shot(40)
    b.click(520,144);b.click(178,429);b.click(465,429)
    b.click(595,323);b.key(268);b.key(261);b.key(261);b.shot();b.shot(37)
    b.text("25");b.shot();b.click(178,429);b.key(256)
    b.click(1167,665)
    b.key(264);b.key(264);b.key(257);b.shot(35)       # Character
    b.click(1166,665);b.key(264);b.key(257);b.shot(35) # Mods
    b.click(1166,665);b.key(264);b.key(257);b.shot(35) # Settings
    b.click(1166,665);b.key(264);b.key(257)            # Quit from title
    b.run(exe,reopened,"--resume-replay")
    for shot,visible,empty in ((2,True,True),(3,False,True),(4,True,False)):
        with Image.open(reopened/f"frame-{shot:02}.png") as im:
            area=im.convert("RGB").crop((70,305,170,342))
            columns=[x for x in range(area.width) if sum(area.getpixel((x,y))==(217,179,119)
                         for y in range(area.height))>=18]
            assert bool(columns)==visible,(shot,columns)
            if visible: assert (columns[0]<12)==empty,(shot,columns)
    final=(reopened/manifest.name).read_text("utf-8").splitlines()
    assert final[1]==lines[1] and final[2]=="1 2" and final[3:]==lines[3:]
    assert (reopened/"appearance.cfg").read_text("utf-8").splitlines()==lines[looks[1]:]
    # Start with only a legacy version-one skin and create enough real skins to page.
    with tempfile.TemporaryDirectory(dir=root) as temporary:
        legacy=Path(temporary)/"legacy";legacy.mkdir()
        (legacy/"character.name").write_text("Wayfarer\n",encoding="utf-8")
        old=lines[looks[0]+1:looks[0]+10]
        (legacy/"appearance.cfg").write_text("wayfarer 1\n"+"\n".join(old)+"\n",encoding="utf-8")
        c=Replay();c.key(257);c.key(80)
        for i in range(6):
            c.key(78)
            style=(i+2)%5;c.click(133+(style%3)*164,275+(style//3)*86)
            c.key(67);c.click(165,504);c.text(["C39148","392B38","AA7154","C4A47B","704957","543C33"][i]);c.key(257)
            c.click(290,168);c.click(133+((i%3+1)%3)*164,275+((i%3+1)//3)*86)
            c.click(72+(i+2)%9*39,501)
            c.click(471,210);c.click(295,275)
            c.click(398,632)
        c.shot(35)                          # Seventh skin on the second page
        c.click(480,250);c.click(527,347)     # Back a page, equip third
        c.shot(35);c.key(69);c.key(88);c.click(398,632)
        c.click(1167,665);quit_title(c)
        try:
            c.run(exe,legacy,"--resume-replay")
        finally:
            shutil.copyfile(legacy.with_suffix(".log"),root/"pagination.log")
            for shot in legacy.glob("frame-*.png"):shutil.copyfile(shot,root/("pagination-"+shot.name))

        collection=(legacy/manifest.name).read_text("utf-8").splitlines()
        assert collection[2]=="2 7" and collection.count("wayfarer 4")==7
        assert collection[4:13]==old
        shutil.copyfile(legacy/"frame-02.png",root/"gallery-full.png")
    print("Passed model slots, profile edits, activation, cancel, reopen, corner navigation, v1 migration and seven saved skins.")


if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
