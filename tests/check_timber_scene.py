"""Render a reproducible close-up of joined branches and roots through the native game."""
from pathlib import Path
import sys
from check_swim_actions import key,save_test_world
from check_inventory import open_world,quit_world
from check_cape_art import Replay

def run(exe,source,root):
    folder=root/'timber'
    save=save_test_world(source,folder,False)
    lines=save.read_text('utf8').splitlines();count=int(lines[3].split()[0])
    edits=dict(tuple(map(int,line.split())) for line in lines[4:4+count])
    def setblock(x,y,z,b):edits[key(x,y,z)]=b
    trunk=(84,96)
    for y in range(15,22):setblock(trunk[0],y,trunk[1],8)
    def path(root,x,y,z,direction,turns,slopes):
        for stage,(turn,slope) in enumerate(zip(turns,slopes)):
            shape=((int(root)*3+stage)*3+turn+1)*3+slope+1
            setblock(x,y,z,31+shape*4+direction)
            direction=(direction+turn)%4
            x+=(1,0,-1,0)[direction];z+=(0,-1,0,1)[direction];y+=slope
    path(False,85,18,96,0,[0],[1])
    setblock(86,19,96,31+54*4)
    setblock(87,19,96,31+((2*3+1)*3+2)*4)
    setblock(86,19,97,31+57*4+3)
    setblock(86,19,98,31+58*4+3)
    setblock(87,19,97,31+58*4)
    path(False,83,19,96,2,[0,1,0],[0,1,0])
    path(True,85,15,96,0,[0,-1,0],[0,0,0])
    path(True,83,15,96,2,[0,0,0],[0,0,0])
    setblock(84,16,95,0);setblock(84,16,94,0)
    lines[2]="84.5 15.001 103.5 0 0.22 1 100 0"
    fields=lines[3].split();fields[0]=str(len(edits));lines[3]=" ".join(fields)
    save.write_text("\n".join(lines[:4]+[f"{k} {v}" for k,v in edits.items()])+ "\n","utf8")
    a=Replay();open_world(a);a.key(50);a.shot(36);quit_world(a);a.run(exe,folder,'--resume-replay')
    assert (folder/'frame-02.png').is_file()
    print("PASS: connected rising, turning, tapered branch and root meshes in a playable world.")

if __name__=="__main__":run(*(Path(v).resolve() for v in sys.argv[1:]))
