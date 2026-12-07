"""Replay survival and adventure creation, then verify actions against the save on disk."""
from pathlib import Path
from shutil import copyfile
import sys
from check_world_flow import arrival_time
from check_cape_art import Replay


def profile(source, dest):
    dest.mkdir(parents=True,exist_ok=True)
    for name in ["character.name","appearance.cfg","character-library.cfg"]:
        copyfile(source/name,dest/name)


def new_game(exe,folder,mode):
    a=Replay();a.key(257);a.key(257);a.f+=40;a.click(200+mode*373,365)
    a.text(["Hearth","Origin","Vọng âm"][mode])
    a.click(830,267);a.click(814,341);a.text("138921");a.click(810,551)
    a.shot(1450);a.shot(round((arrival_time(exe)+4)*60)-1450)
    a.key(256);a.click(630,447);a.key(265);a.key(257)
    a.run(exe,folder,"--resume-replay")
    copyfile(folder/"frame-01.png",folder/"origin-caption.png")
    path,=list((folder/"worlds").glob("*.realm"))
    assert path.read_text("utf8").splitlines()[1].endswith(f" {mode} 138921 1 1 0")
    return path


def interact(exe,folder,path,mode):
    # Fix the starting pose to exercise actual targeting and controller dispatch.
    lines=path.read_text("utf8").splitlines()
    before=list(map(int,lines[3].split()[:4]))
    volume=sum(int(row.split()[1]) for row in lines[4+before[0]:4+before[0]+before[1]])
    pose=lines[2].split()
    if mode==2:pose[:3]=["73.55","150","72.5"]
    pose[3:5]=["0","-0.86"]
    lines[2]=" ".join(pose);path.write_text("\n".join(lines)+"\n","utf8")
    b=Replay();b.key(257);b.key(264);b.key(257);b.key(257);b.shot(110)
    if mode==2:
        b.f+=353;b.event(b.f,6,0);b.event(b.f+1,5,0);b.key(82);b.shot()
    elif mode==1:
        b.key(51);b.f+=3;b.event(b.f,6,1);b.event(b.f+1,5,1);b.shot(35)
    else:
        b.f+=3;b.event(b.f,9,0);b.event(b.f,12,0,11);b.f+=76;b.event(b.f,11,0,11);b.shot(5)
    b.key(256);b.click(630,447);b.key(265);b.key(265);b.key(257)
    b.run(exe,folder,"--resume-replay")
    lines=path.read_text("utf8").splitlines()
    player=lines[2].split();edits=int(lines[3].split()[0])
    if mode==0:assert (int(player[5])==1 or 'drops 1' in lines) and edits>=1,(player,edits)
    if mode==1:assert sum(int(row.split()[1]) for row in lines[4+edits:4+edits+int(lines[3].split()[1])])==volume+16
    if mode==2:assert player[-1]=="1" and edits==0,(player,edits)


if __name__=="__main__":
    exe,source,out=map(lambda v:Path(v).resolve(),sys.argv[1:4])
    mode=int(sys.argv[4]);out.mkdir(parents=True,exist_ok=True)
    folder=out/("survival","creative","adventure")[mode];profile(source,folder)
    if mode==2:
        # An old menu-only preferences file must load with default gameplay bindings.
        pairs=[(265,1),(264,3),(263,4),(262,2),(257,7),(256,6),(258,10),(32,8),(81,9),(82,12),(69,5),(80,15),(78,0),(73,0),(67,0),(76,0),(90,0),(88,0),(291,0)]
        (folder/"preferences.cfg").write_text("ashen input 1\n1 30\n"+"".join(f"{k} {b}\n" for k,b in pairs))
    if mode==1:
        (folder/"worlds").mkdir(exist_ok=True)
        path=folder/"worlds"/"creative.realm"
        saved,=list((source/"worlds").glob("*.realm"));copyfile(saved,path)
    else:path=new_game(exe,folder,mode)
    interact(exe,folder,path,mode)
    print(f"PASS: mode {mode}, world actions persisted")
