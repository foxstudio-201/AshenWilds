"""Compile RU 0.6.3 overworld placement/surface data against the game's palette."""
import argparse
import json
import re
import struct
from pathlib import Path

def compile_rules(mod, placements, base):
    data = mod / "data/regions_unexplored"
    rules = data / "lithostitched/surface_rule"
    names = base["biome_names"].copy()
    biomes, targets = [], []
    entries = placements.read_text(encoding="utf-8").split("Map.entry(RUBiomes.")[1:]
    axes = ["TEMPERATURE", "HUMIDITY", "CONTINENTALNESS", "EROSION", "DEPTH", "WEIRDNESS"]
    for entry in entries:
        name, target = entry.split(", BiomeTarget.", 1)
        if target.startswith(("nether", "ofSpecial")):
            continue
        target = target.split("), 1.0f);")[0]
        hosts = re.findall(r"\bBiomes\.([A-Z_]+)", target)
        if not hosts:
            raise ValueError(name)
        key = "regions_unexplored:" + name.lower()
        info = json.loads((data / "worldgen/biome" / (name.lower() + ".json")).read_text())
        index = len(names)
        names.append(key)
        biomes.append(dict(name=key, temperature=int.from_bytes(struct.pack(">f",info["temperature"]),"big"),
                           temperature_modifier=info.get("temperature_modifier","none")))
        weight = re.match(r"ofWeighted\((\d+)",target)
        bounds = []
        for axis, mode, args in re.findall(r"ClimateParameter\.(\w+), BiomeTarget.DoubleRange\.(\w+)\(([^)]+)\)",target):
            values = [round(float(x)*10000) for x in args.split(",")]
            bounds.append([axes.index(axis), -100000 if mode=="below" else values[0],
                           100000 if mode=="above" else values[-1]])
        for host in hosts:
            targets.append(dict(base=names.index("minecraft:"+host.lower()), biome=index,
                                weight=int(weight[1]) if weight else 100, bounds=bounds))
    palette = [p.split("[")[0].split(":")[1] for p in base["palette"]]
    def state(s):
        n=s.split(":")[-1]
        if n not in palette:
            if "grass" in n or "moss" in n or "nylium" in n: n="grass_block"
            elif "mud" in n: n="mud"
            elif "podzol" in n: n="podzol"
            elif "dirt" in n: n="dirt"
            elif "chalk" in n: n="calcite"
            elif "deepslate" in n: n="deepslate"
            elif "ash" == n: n="gravel"
            else: n="stone"
        return palette.index(n)
    def ids(spec):
        if isinstance(spec,list): return sorted({i for s in spec for i in ids(s)})
        if spec.startswith("#"):
            tag = mod / "data" / spec[1:].replace(":","/tags/worldgen/biome/")
            return ids(json.loads(tag.with_suffix(".json").read_text())["values"])
        return [names.index(spec)] if spec in names else []
    def condition(c, then):
        typ=c["type"].split(":")[-1]
        if typ=="all_of":
            for sub in reversed(c["conditions"]): then=condition(sub,then)
            return then
        if typ=="any_of":
            return dict(t="sequence", rules=[condition(sub,then) for sub in c["conditions"]])
        def pred(c):
            t=c["type"].split(":")[-1]
            if t=="biome": return dict(t=t,biomes=ids(c.get("biomes",c.get("biome_is"))))
            if t=="not": return dict(t=t,cond=pred(c["invert"]))
            if t=="slope": return dict(t="slope",min_height=c["height_difference"][0],max_height=c["height_difference"][1])
            if t=="noise_threshold":
                return dict(t=t,noise=c["noise"],is_3d=False,**{s:"0x"+struct.pack(">d",c[s+"_threshold"]).hex() for s in ("min","max")})
            out=dict(t=t,**{k:(v["absolute"] if isinstance(v,dict) else v) for k,v in c.items() if k not in ("type","surface_type")})
            if t=="stone_depth": out["ceiling"]=c["surface_type"]=="ceiling"
            return out
        return {"t":"condition","if":pred(c),"then":then}
    def rule(r):
        t=r["type"].split(":")[-1]
        if t=="config": return rule(r["on_disabled"])
        if t=="block": return dict(t=t,state=state(r["result_state"]["Name"]))
        if t=="condition": return condition(r["if_true"],rule(r["then_run"]))
        if t=="sequence": return dict(t=t,rules=[rule(s) for s in r["sequence"]])
        if t=="reference":
            refs=r["rules"] if isinstance(r["rules"],list) else [r["rules"]]
            return dict(t="sequence",rules=[rule(json.loads((rules/(s.split(":")[1]+".json")).read_text())) for s in refs])
        raise ValueError(t)
    return dict(biomes=biomes, targets=targets, surface=rule(json.loads((rules/"overworld.json").read_text())))

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mod",type=Path)
    parser.add_argument("placements",type=Path)
    args=parser.parse_args()
    dest=Path(__file__).resolve().parents[1]/"assets/worldgen/26.3"
    overlay=compile_rules(args.mod,args.placements,json.loads((dest/"surface.json").read_text()))
    (dest/"regions.json").write_text(json.dumps(overlay,separators=(",",":"))+"\n",encoding="utf-8")
    print(f"{len(overlay['biomes'])} regional biomes, {len(overlay['targets'])} placement entries")
