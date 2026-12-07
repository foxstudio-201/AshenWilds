"""Compare square end faces in the actual timber GLBs, including both arms of a fork."""
from pathlib import Path
from itertools import product
import json,struct,sys

root=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/"assets/models/blocks"
for shape in range(59):
    raw=(root/f"tree_link_{shape:02}.glb").read_bytes()
    length,=struct.unpack_from("<I",raw,12)
    doc=json.loads(raw[20:20+length])
    attrs=doc["meshes"][0]["primitives"][0]["attributes"]
    def attribute(name):
        acc=doc["accessors"][attrs[name]];view=doc["bufferViews"][acc["bufferView"]]
        off=28+length+view.get("byteOffset",0)+acc.get("byteOffset",0)
        return [struct.unpack_from("<3f",raw,off+i*12) for i in range(acc["count"])]
    xyz=attribute("POSITION");norm=attribute("NORMAL")
    ports={}
    for i in range(0,len(xyz),4):
        n=norm[i];assert sum(abs(x) for x in n)==1 and max(abs(x) for x in n)==1
        p=[[k*16 for k in q] for q in xyz[i:i+4]]
        assert all(k==round(k) for q in p for k in q)
        ax=next(j for j in range(3) if n[j])
        if ax==1 or p[0][ax]!=8*n[ax]:continue
        u=2-ax
        ports.setdefault((int(n[0]),int(n[2])),set()).update(product(
            range(int(min(q[u] for q in p)),int(max(q[u] for q in p))),
            range(int(min(q[1] for q in p)),int(max(q[1] for q in p)))))
    if shape<54:family,stage,turn,rise=shape//27,shape//9%3,shape//3%3-1,shape%3-1
    elif shape<58:family,stage,turn,rise=0,1+(shape>=56),(-1,1)[shape%2],0
    else:family,stage,turn,rise=0,3,0,0
    levels=(7,7,7,7,7) if not family else (5,3,2,1)
    def socket(index,y):
        r=(6,4,2,1,1)[index];return set(product(range(-r,r),range(y-r,y+r)))
    expect={(-1,0):socket(stage,levels[stage]),((0,1),(1,0),(0,-1))[turn+1]:socket(stage+1,levels[stage+1]+rise*16)}
    if 54<=shape<58:expect[(1,0)]=socket(stage+1,levels[stage+1])
    assert ports==expect,(shape,{k:len(v) for k,v in ports.items()},{k:len(v) for k,v in expect.items()})
print("PASS: 59 rectilinear GLBs, every inlet and outlet matches its successor on the 1/16 grid.")
