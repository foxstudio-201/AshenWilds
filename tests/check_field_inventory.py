from pathlib import Path
import sys

from check_cape_art import Replay
from check_inventory import drag, open_world, quit_world
from check_swim_actions import save_test_world


def fixture(source, root, mode):
    folder = root / ("survival", "creative", "adventure")[mode]
    save = save_test_world(source, folder, False)
    lines = save.read_text("utf8").splitlines()
    lines[1] = f'"Field journal" {mode} 138921 1 1'
    fields = lines[3].split()
    items = [(8, 1), (18, 1), (14, 1), (19, 1), (3, 1), (20, 1)] if mode == 0 else []
    for i in range(36):
        item, count = items[i] if i < len(items) else (0, 0)
        fields[4+2*i:6+2*i] = [str(item), str(count)]
    pose = lines[2].split()
    pose[5] = str(len(items))
    lines[2], lines[3] = " ".join(pose), " ".join(fields)
    save.write_text("\n".join(lines)+"\n","utf8")
    return folder, save


def paint(replay,button,points):
    replay.f+=3
    replay.event(replay.f,7,*points[0])
    replay.event(replay.f,6,button)
    for point in points[1:]:
        replay.f+=2
        replay.event(replay.f,7,*point)
    replay.f+=2
    replay.event(replay.f,5,button)


def cursor_trials(exe,source,root):
    folder,save=fixture(source,root/"cursor",1)
    r=Replay();open_world(r)
    r.key(69)
    r.f+=3;r.event(r.f,2,340)
    r.click(450,235)
    r.f+=2;r.event(r.f,1,340)
    r.f+=2;r.event(r.f,7,760,505);r.shot()
    r.click(880,135)
    paint(r,0,[(395,243),(455,243),(518,243)])
    paint(r,1,[(395,498)])
    paint(r,1,[(395,243)])
    paint(r,1,[(455,498),(518,498),(578,498)])
    r.click(579,243);r.shot()
    r.click(805,158)
    paint(r,0,[(604,235),(708,581)])
    r.key(69);quit_world(r);r.run(exe,folder,"--resume-replay")
    def slots():
        values=list(map(int,save.read_text("utf8").splitlines()[3].split()[4:76]))
        return list(zip(values[::2],values[1::2]))
    items=slots()
    assert items[:5]==[(1,1)]*4+[(3,1)],items
    assert items[9:13]==[(1,10),(1,21),(1,21),(1,8)],items
    assert sum(n for _,n in items)==65,items
    initial=save.read_bytes()
    folder,save=fixture(source,root/"cursor",0)
    save.write_bytes(initial)
    r=Replay();open_world(r)
    def command(text):
        r.key(47);r.text(text);r.key(257)
    command("where");r.key(47);r.text("clear");r.shot();r.key(257)
    command("gamemode survival");command("give stone 9");r.shot()
    r.key(69)
    paint(r,1,[(395,498)])
    paint(r,1,[(395,243)])
    r.key(69)
    quit_world(r);r.run(exe,folder,"--resume-replay")
    items=slots()
    assert items[0]==(3,8) and items[9]==(3,1) and sum(n for _,n in items)==9,items
    print("Passed catalogue cursor across panels, 64-item stack conservation, left and right drag, half pickup, close with remainder, /clear and game-mode HUD.")


def run(exe, source, root):
    cursor_trials(exe,source,root)
    folder, save = fixture(source, root, 0)
    r=Replay();open_world(r);r.key(69);r.shot()
    drag(r,(395,498),(1046,224));drag(r,(456,498),(1120,224))
    r.click(1100,371);r.shot(20)
    r.f+=180
    drag(r,(1092,445),(395,242))
    r.click(290,160);drag(r,(395,242),(63,500))
    r.shot()
    for i,point in enumerate(((1046,224),(1120,224),(1046,289),(1120,289))):
        drag(r,(519+i*61,498),point)
    r.click(1100,371);r.key(69);quit_world(r);r.run(exe,folder,"--resume-replay")
    lines=save.read_text("utf8").splitlines()
    state=next(line.split() for line in lines if line.startswith("equipment "))
    assert 0<float(state[1])<4.2 and state[30:32]==["523","1"] and state[-2:]==["516","1"],state
    r=Replay();open_world(r);r.key(69);r.f+=260
    drag(r,(1092,445),(395,242));r.click(290,160);drag(r,(395,242),(62,217))
    r.key(69);quit_world(r);r.run(exe,folder,"--resume-replay")
    state=next(line.split() for line in save.read_text("utf8").splitlines() if line.startswith("equipment "))
    assert state[10:12]==["516","1"] and state[-2:]==["0","0"],state
    folder,save=fixture(source,root,1)
    r=Replay();open_world(r);r.key(69);r.shot()
    r.key(267);r.shot();r.click(270,370);r.shot()
    r.click(580,136);r.text("co kho");r.shot();r.click(451,235)
    r.click(895,136);r.click(395,498);r.shot();r.key(69);quit_world(r);r.run(exe,folder,"--resume-replay")
    fields=save.read_text("utf8").splitlines()[3].split()
    assert fields[4:6]==["273","1"],fields[4:8]
    folder,save=fixture(source,root,2)
    lines=save.read_text("utf8").splitlines()
    lines[2]='72.5 32 73.5 0 0 0 100 1'
    save.write_text("\n".join(lines)+"\n","utf8")
    r=Replay();open_world(r);r.key(82);r.f+=100;r.key(82);r.key(69);r.shot();r.click(290,160);r.shot()
    r.click(290,160);r.key(69);quit_world(r);r.run(exe,folder,"--resume-replay")
    lines=save.read_text("utf8").splitlines()
    assert "shrinePack" in lines and lines[3].split()[4:6]==["523","1"],lines[:4]
    print("Passed Survival timed crafting, back slot unlock, persisted progress, equipped circlet, Creative paging, Vietnamese search and a single field pack reward at an existing Adventure shrine.")


if __name__=="__main__":
    run(*(Path(p).resolve() for p in sys.argv[1:]))
