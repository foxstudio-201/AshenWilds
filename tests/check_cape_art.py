"""Drive the native editor, save two overlapping image layers, reopen without source images."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageChops
import tempfile
import subprocess
import sys


class Replay:
    def __init__(self):
        self.lines=[]
        self.f=0
    def event(self,f,kind,x,y=0):
        self.lines.append(f"e {f} {kind} {x} {y} 0 0")
    def key(self,k,wait=0):
        self.f+=3+wait
        self.event(self.f,2,k)
        self.event(self.f+1,1,k)
    def click(self,x,y):
        self.f+=3;self.event(self.f,7,x,y);self.event(self.f,6,0);self.event(self.f+1,5,0)
    def text(self,string):
        self.f+=3
        for char in string:self.event(self.f,100,ord(char))
    def shot(self,wait=4):self.key(298,wait)
    def run(self,exe,output,mode):
        self.lines.pop()  # Quit closes the window at key-down.
        fixture=output.with_suffix(".rae")
        fixture.write_text(f"c {len(self.lines)}\n"+"\n".join(self.lines)+"\n",encoding="ascii")
        with output.with_suffix(".log").open("w") as log:
            subprocess.run([exe,mode,fixture,output],stdout=log,stderr=subprocess.STDOUT,check=True,timeout=210)


def main(exe,root):
    root.mkdir(parents=True,exist_ok=True)
    sources=tempfile.TemporaryDirectory(dir=root)
    sun=Path(sources.name)/"Sun crest.png";ribbon=Path(sources.name)/"Lụa.tif"
    im=Image.new("RGBA",(120,120));d=ImageDraw.Draw(im)
    for r,c in ((56,"#ecc778"),(44,"#344055"),(38,"#f4dac0")):
        d.polygon(((60,60-r),(60+r,60),(60,60+r),(60-r,60)),fill=c)
    d.polygon(((60,31),(66,53),(78,58),(68,64),(60,88),(53,66),(41,59),(54,52)),fill="#b05e44")
    im.save(sun)
    im=Image.new("RGBA",(120,38));d=ImageDraw.Draw(im)
    d.polygon(((0,6),(40,10),(60,19),(80,10),(119,6),(103,19),(78,22),(60,32),(40,22),(17,19)),fill="#e8c281")
    im.save(ribbon)
    a=Replay();a.key(257);a.text("Aster");a.key(257)
    for _ in range(3):a.key(262)
    a.key(67);a.click(150,505);a.text("#B77033");a.shot();a.key(257)
    a.key(258);a.key(262);a.key(258);a.key(264);a.key(262);a.key(262)
    a.key(67);a.click(100,500);a.text("294568");a.key(257)
    a.key(76);a.click(330,150);a.text(str(sun));a.key(257);a.click(192,300)
    a.click(330,150);a.text(str(ribbon));a.key(257);a.click(178,343)
    a.click(350,525);a.click(362,561);a.click(488,601);a.click(355,421)
    a.shot(70)
    first=root/"first";a.click(480,647)
    for _ in range(3):a.key(82)
    a.shot(3);a.shot(30);a.key(257);a.shot(30);a.key(265);a.key(257)
    a.run(exe,first,"--replay")
    saved=(first/"appearance.cfg").read_text("utf-8").splitlines()
    assert saved[0]=="wayfarer 4" and saved[13].split()[0]==str(0xB77033) and str(0x294568) in saved[13].split(),saved
    assert saved[14].split()[-1]=="2" and "Lụa" in saved[15] and "Sun crest" in saved[16],saved
    assert len(list((first/"cape-images").glob("*.png")))==2
    values=saved[15].rsplit('"',1)[-1].split()
    assert .05<float(values[2])<2 and float(values[2])!=.55 and float(values[-1])<1
    saved_bytes=(first/"appearance.cfg").read_bytes()
    sources.cleanup()
    import shutil
    again=root/"reopen";again.mkdir(exist_ok=True)
    for name in ("character.name","appearance.cfg","character-library.cfg"):shutil.copy(first/name,again/name)
    shutil.copytree(first/"cape-images",again/"cape-images",dirs_exist_ok=True)
    b=Replay();b.key(257);b.key(264);b.key(264);b.key(257);b.key(69)
    b.key(258);b.key(258);b.key(264);b.key(76);b.shot(70)
    b.click(400,463);b.click(485,647);b.key(256);b.key(256)
    for _ in range(3):b.key(265)
    b.key(257);b.run(exe,again,"--resume-replay")
    assert (again/"appearance.cfg").read_bytes()==saved_bytes
    area=(112,213,255,496)
    with Image.open(first/"frame-02.png") as before,Image.open(again/"frame-01.png") as after:
        # The selected-layer cursor can move; the actual print should match.
        diff=ImageChops.difference(before.crop(area).convert("RGB"),after.crop(area).convert("RGB"))
        raw=diff.tobytes();changed=sum(max(raw[i:i+3])>2 for i in range(0,len(raw),3))
        assert changed<400,changed
    print("Passed HEX colors, PNG/TIFF import, placement, scale, rotation, opacity, ordering and offline reopen.")


if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
