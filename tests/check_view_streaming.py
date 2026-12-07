"""Cross chunk boundaries at 8, 24 and 32 chunks using the shipping Windows renderer."""
from pathlib import Path
import re,sys
from check_cape_art import Replay
from check_inventory import fixture,open_world,quit_world

def run(exe,source,root):
    folder=root/"range";save=fixture(source,folder)
    lines=next((source/"worlds").glob("*.realm")).read_text("utf8").splitlines()
    pose=lines[2].split();pose[:5]=["14.2","155","49.5","-1.50","-.35"];lines[2]=" ".join(pose)
    values=lines[3].split();values[76:80]=["305","0","1","15"];lines[3]=" ".join(values)
    save.write_text("\n".join(lines)+"\n","utf8")
    a=Replay();open_world(a)
    def distance(clicks,travel):
        a.key(256);a.click(630,375);a.click(340,196);a.click(180,253)
        for _ in range(clicks):a.click(410,461)
        a.key(256);a.click(630,300);a.f+=5;a.event(a.f,2,87)
        a.f+=travel;a.event(a.f,1,87);a.shot(12)
    distance(2,170);distance(4,215);distance(1,200);distance(1,10)
    quit_world(a);a.run(exe,folder,"--resume-replay")
    log=folder.with_suffix(".log").read_text(errors="replace")
    stats={int(d):(int(full),float(commit)) for d,full,commit in
           re.findall(r"TERRAIN RANGE: (\d+) chunks, full (\d+), max commit ([.\d]+)",log) if int(full)}
    for d in (8,24,32):assert d in stats,(d,stats)
    player=save.read_text("utf8").splitlines()[2].split()
    assert float(player[0])<0,(player[:3],stats)
    print("PASS: crossed signed world chunks using actual settings. Block chunk uploads and longest GPU commit (ms):",stats)
if __name__=="__main__":
    run(*(Path(p).resolve() for p in sys.argv[1:]))
