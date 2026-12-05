"""Build the game's Foley banks from an extracted Dynamic Surroundings pack (numpy, soundfile)."""
import argparse
import shutil
from functools import lru_cache
from pathlib import Path

import numpy as np
import soundfile as sf

RATE = 32000
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("assets", type=Path, help="Directory containing dsurround/sounds or sounds")
parser.add_argument("output", type=Path)
args = parser.parse_args()
source = args.assets / "sounds"
if not source.is_dir():
    source = args.assets / "dsurround/sounds"
dest = args.output
dest.mkdir(parents=True, exist_ok=True)
bank = []
credits = []


@lru_cache(maxsize=64)
def decode(path):
    wave, rate = sf.read(path, always_2d=True)
    mono = wave.mean(axis=1)
    return np.interp(np.arange(0, len(mono), rate/RATE), np.arange(len(mono)), mono)


def variation(pattern, index):
    options = sorted(source.glob(pattern + ".ogg"))
    if not options:
        raise ValueError("Missing source: " + pattern)
    return options[index % len(options)]


def emit(name, audio, sources, event=None):
    path = dest / (name + ".ogg")
    path.parent.mkdir(parents=True, exist_ok=True)
    peak = np.max(np.abs(audio))
    if peak < 1e-5:
        raise ValueError("Silent effect: " + name)
    sf.write(path, audio * (.84 / peak), RATE)
    credits.append(name + ".ogg\t" + ", ".join(sorted({p.relative_to(source).as_posix() for p in sources})))
    if event:
        bank.append(event + "\t" + name + ".ogg")


def transient(path, duration, speed=1):
    audio = decode(path)
    onset = np.flatnonzero(np.abs(audio) > np.max(np.abs(audio))*.055)
    start = max(0, int(onset[0]) - RATE//200)
    data = np.interp(np.arange(start, min(len(audio), start+duration*speed*RATE), speed),
                     np.arange(len(audio)), audio)
    envelope = np.minimum(1, np.arange(len(data))/65) * np.minimum(1, np.arange(len(data))[::-1]/max(65, int(.09*len(data))))
    return data*envelope/max(1e-5, np.max(np.abs(data)))


def layer(target, start, signal, gain):
    count = min(len(target)-start, len(signal))
    if count > 0:
        target[start:start+count] += signal[:count]*gain


# Each material has separate movement, impact and fracture recordings.
materials = {
    "stone": ("stone/stone_walk", "stone/stone_run", "concrete/concrete_walk", "@ambient/underground/smallslide"),
    "masonry": ("marble/marble_walk", "marble/marble_run", "marble/marble_wander", "gravel/gravel_land"),
    "gravel": ("gravel/gravel_walk", "gravel/gravel_run", "gravel/gravel_land", "gravel/gravel_wander"),
    "earth": ("dirt/dirt_walk", "dirt/dirt_run", "dirt/dirt_land", "dirt/dirt_wander"),
    "grass": ("grass/grass_walk", "grass/grass_run", "dirt/dirt_land", "grass/grass_wander"),
    "wood": ("wood/wood_walk", "deckwood/deckwood_run", "bluntwood/bluntwood_walk", "squeakywood/squeakywood_wander"),
    "metal": ("metalbar/metalbar_walk", "metalbar/metalbar_run", "metalbar/metalbar_land", "metalbox/metalbox_wander"),
    "ice": ("muffledice/muffledice_walk", "weakice/weakice_walk", "weakice/weakice_walk", "@ambient/ice/crack"),
    "glass": ("glass/glass_hard", "armor/crystal_run", "glass/glass_hit", "@ambient/ice/crack"),
    "leaves": ("leaves/leaves_through", "brush/brush_through", "leaves/leaves_through", "brush/brush_through"),
    "mud": ("mud/mud_walk", "quicksand/quicksand_walk", "wet_slap/slap", "mud/mud_wander"),
    "sand": ("sand/sand_walk", "sand/sand_run", "sand/sand_walk", "@ambient/steve/craftsand"),
    "snow": ("snow/snow_walk", "snow/snow_run", "snow/snow_wander", "snow/snow_run"),
    "water": ("water/water_wander", "water/water_through", "wet_slap/slap", "water/water_through"),
    "lava": ("wet_slap/slap", "water/water_through", "@ambient/miscblocks/hiss", "@ambient/miscblocks/hiss")
}
for material, stems in materials.items():
    patterns = [(s[1:] if s.startswith("@") else "footsteps/"+s)+"*" for s in stems]
    for i in range(3):
        walk, run, impact, fracture = [variation(s, i) for s in patterns]
        for event, sample in (("walk",walk), ("run",run)):
            emit(f"blocks/{material}/{event}{i+1}", transient(sample,.65), [sample], f"{material}.{event}")
        for event, duration in (("hit",.22), ("break",.55), ("place",.35)):
            sound = np.zeros(int(RATE*duration))
            speed = {"hit":1.18,"break":.96,"place":.77}[event]
            layer(sound,0,transient(impact,duration,speed),.86)
            used = [impact]
            if event == "break":
                layer(sound,int(.043*RATE),transient(fracture,.49,.95+.04*i),.92)
                used.append(fracture)
            elif event == "place":
                layer(sound,int(.023*RATE),transient(walk,.30,.87),.55)
                used.append(walk)
            emit(f"blocks/{material}/{event}{i+1}", sound, used, f"{material}.{event}")

oneshots = {
    "ui": ("ambient/book/pageflip",.17,1.4), "jump": ("ambient/steve/jump",.5,1),
    "swing": ("ambient/items/blunt_swing",.5,1), "hurt": ("ambient/miscblocks/breathing",.34,1.1),
    "brush": ("footsteps/brush/brush_through",.6,1), "petals": ("footsteps/leaves/leaves_through",.5,1.12),
    "splash": ("footsteps/water/water_through",1,.86), "stroke": ("items/potion_slosh",.55,.83),
    "hammer": ("ambient/village/anvil",.86,1), "ignite": ("items/utility_zippo",.24,1),
    "flap": ("items/swoosh",.65,.62), "growl": ("ambient/crock/crocodile",2.2,.75),
    "dragonHurt": ("ambient/crock/crocodile",.77,1.2), "dragonDeath": ("ambient/underground/monster_growl",3.2,.80),
    "origin0": ("ambient/underground/bigslide",4.2,.77), "origin1": ("ambient/underground/smallslide",3,.84),
    "origin2": ("ambient/ice/crack",2,.68), "origin3": ("ambient/weather/thunder",4.7,.88),
    "thunder": ("ambient/weather/thunder",12,1)
}
for event,(stem,duration,speed) in oneshots.items():
    for i,path in enumerate(sorted(source.glob(stem+"*.ogg"))[:6 if event=="thunder" else 3]):
        emit(f"cues/{event}{i+1}",transient(path,duration,speed),[path],event)

# The short pickup tick and ascending region chime share one tuned glass timbre.
for name,notes in (("pickup",[(0,1.4,.62)]),("discovery",[(0,.87,.60),(.16,1.09,.54),(.37,1.30,.48)])):
    cue = np.zeros(int(RATE*(1.55 if name=="discovery" else .24)))
    source_clip = variation("footsteps/glass/glass_hit*",0)
    for seconds,pitch,gain in notes:
        tone = transient(source_clip,.45,pitch)
        layer(cue,int(seconds*RATE),tone,gain)
        if name=="discovery":
            for delay,level in ((.091,.22),(.183,.11),(.278,.055)):
                layer(cue,int((seconds+delay)*RATE),tone,gain*level)
    emit("cues/"+name,cue,[source_clip],name)

for name,stem in {
    "wind":"ambient/outside/wind", "gale":"ambient/outside/arctic_wind", "vortex":"ambient/outside/desert_wind",
    "underwater":"ambient/underwater/water", "plains":"ambient/outside/plains", "forest":"ambient/outside/forest",
    "jungle":"ambient/outside/sparse_jungle", "marsh":"ambient/outside/bog", "night":"ambient/outside/crickets",
    "shore":"ambient/outside/beach", "cave":"ambient/underground/ambient", "river":"ambient/outside/river"
}.items():
    path = source/(stem+".ogg")
    out = dest/("loops/"+name+".ogg")
    out.parent.mkdir(exist_ok=True)
    shutil.copyfile(path,out)
    credits.append("loops/"+name+".ogg\t"+stem+".ogg")

# Interleave rain takes with overlapping edges, including the wrap back to sample zero.
rain = np.zeros(RATE*12)
rng = np.random.default_rng(37)
rain_paths = sorted(source.glob("ambient/weather/rain_medium*.ogg"))
for i in range(8):
    clip = decode(rain_paths[i%len(rain_paths)])[:2*RATE].copy()
    fade = np.minimum(1,np.arange(len(clip))/(RATE*.35))*np.minimum(1,np.arange(len(clip))[::-1]/(RATE*.35))
    rain[(int(i*1.5*RATE)+np.arange(len(clip)))%len(rain)] += clip*fade
emit("loops/rain",rain,rain_paths)

# A continuous bed of air under small independent flame pops; both layers wrap at the seam.
fire = np.zeros(RATE*12)
fire_sources = []
for i in range(200):
    path = variation("ambient/miscblocks/hiss*" if i<40 else "footsteps/bluntwood/bluntwood_walk*",i)
    fire_sources.append(path)
    if i<40:
        clip=transient(path,.8,rng.uniform(.75,1.2))*.09
    else:
        clip=transient(path,rng.uniform(.014,.065),rng.uniform(1.6,2.8))*rng.uniform(.08,.32)
    at = rng.integers(len(fire))
    fire[(at+np.arange(len(clip)))%len(fire)] += clip
emit("loops/fire",fire,fire_sources)
# Keep the field recordings intact; the runtime places individual calls in the landscape.
field_calls = {
    "songbird": "birds/bird[0-9]*", "woodpecker": "birds/woodpecker*", "owl": "owl/owl*",
    "hawk": "birds/red_shouldered_hawk*", "gull": "seagulls/seagulls*", "loon": "birds/loon*",
    "frogs": "frog/croak*", "bullfrog": "frog/bullfrog*", "cricket": "insects/grasshopper*",
    "bee": "insects/bee*", "primate": "primate/primate*", "coyote": "coyote/coyote*",
    "drip": "droplets/drop*", "dove": "birds/turtledove*",
}
for event, pattern in field_calls.items():
    paths = sorted((source/"ambient").glob(pattern+".ogg"))[:4]
    if not paths:
        raise ValueError("Missing environment sounds: "+pattern)
    for path in paths:
        relative = "environment/"+path.parent.name+"/"+path.name
        target = dest/relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
        bank.append("environment."+event+"\t"+relative)
        credits.append(relative+"\t"+path.relative_to(source).as_posix())

for name in ("pine_forest", "savanna_day", "savanna_night", "ocean", "deep_crickets"):
    relative = "ambient/outside/"+name+".ogg"
    shutil.copyfile(source/relative, dest/("loops/"+name+".ogg"))
    credits.append("loops/"+name+".ogg\t"+relative)

(dest/"events.tsv").write_text("\n".join(bank)+"\n",encoding="utf-8")
(dest/"sources.tsv").write_text("Asset\tDynamic Surroundings source (relative to sounds/)\n"+"\n".join(credits)+"\n",encoding="utf-8")
pack = source.parents[2]
shutil.copy2(pack/"CREDITS.md",dest/"CREDITS.md")
shutil.copy2(pack/"LICENSE.md",dest/"PACK-LICENSE.md")
print(f"Built {len(credits)} audio files, {len(set(line.split()[0] for line in bank))} events.")
