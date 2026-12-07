"""Run native replays in temporary profiles and replace the latest image for each feature."""
from pathlib import Path
import shutil
import sys
import tempfile

from check_world_flow import main as voyage
from check_inventory import run as inventory
from check_river_light import main as river, capture
from check_traveler import run as traveler
from check_swim_actions import run as swim_actions

SHOTS = {
    "world-modes": "voyage/frame-01.png",
    "world-setup": "voyage/frame-03.png",
    "creative-loading": "voyage/frame-04.png",
    "origin-supernova": "origin/frame-04.png",
    "origin-black-hole": "origin/frame-05.png",
    "origin-galaxy": "origin/frame-06.png",
    "origin-planets": "origin/frame-08.png",
    "origin-story": "origin/frame-11.png",
    "arrival": "origin/frame-12.png",
    "origin-landing": "origin/frame-09.png",
    "inventory": "inventory/day/frame-03.png",
    "first-person-item": "inventory/day/frame-04.png",
    "pause": "inventory/day/frame-06.png",
    "world-settings": "inventory/day/frame-07.png",
    "noon": "inventory/noon/frame-01.png",
    "midnight": "inventory/midnight/frame-01.png",
    "first-person-shadow": "traveler/frame-01.png",
    "third-person-orbit": "traveler/frame-03.png",
    "tread-water": "actions/pool/frame-03.png",
    "swim-slow": "actions/pool/frame-04.png",
    "swim-fast": "actions/pool/frame-05.png",
    "dive-down": "actions/pool/frame-06.png",
    "break-block": "actions/bank/frame-04.png",
    "place-block": "actions/bank/frame-05.png",
    "strafe-left": "actions/bank/frame-06.png",
    "strafe-right": "actions/bank/frame-07.png",
    "running-dust": "traveler/frame-05.png",
    "gravel-track": "traveler/frame-06.png",
    "mud-track": "traveler/frame-08.png",
    "river-reflection": "river/reflected/frame-01.png",
    "underwater-depth": "river/submerged/frame-01.png",
    "water-caustics": "river/caustics/frame-01.png",
    "godrays": "river/shafts/frame-01.png",
}

def publish(work, gallery):
    gallery.mkdir(parents=True, exist_ok=True)
    for name, path in SHOTS.items():
        target=gallery/(name+".png")
        staged=target.with_suffix(".tmp")
        shutil.copyfile(work/path,staged)
        staged.replace(target)

def run(exe, gallery):
    with tempfile.TemporaryDirectory(prefix="AshenWilds-replay-") as output:
        work=Path(output)
        voyage(exe,work)
        voyage(exe,work,story=True)
        source=work/"voyage"
        inventory(exe,source,work/"inventory")
        traveler(exe,source,work/"traveler")
        swim_actions(exe,source,work/"actions")
        river(exe,source,work/"river")
        capture(exe,source,work/"river","caustics",(60.5,1.7,87.5,-.47,-.59),300,True,basin=True)
        publish(work,gallery)

if __name__=="__main__":
    root=Path(__file__).resolve().parents[1]
    exe=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else root/"out/win64-058/Release/AshenWilds.exe"
    run(exe,root/"out/screenshots")
