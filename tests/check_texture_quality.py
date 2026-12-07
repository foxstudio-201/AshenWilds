"""Compare contrast and texel-edge registration on the same patch of the terrace."""
import math
import sys
from pathlib import Path
from graphics_replay import capture_option


TERRACE=(544,614,1178,699)


def gradients(image):
    patch=image.crop(TERRACE).convert("L")
    row=patch.width
    values=list(patch.tobytes())
    edges=[]
    for y in range(patch.height-1):
        for x in range(row-1):
            i=y*row+x
            edges.extend((values[i+1]-values[i],values[i+row]-values[i]))
    return edges


def edge_registration(base, current):
    # Correlate visible source edges. Flat texels can develop a small contrast
    # shoulder when sharpened, but distinct veins must peak at zero translation.
    width=TERRACE[2]-TERRACE[0]-1
    height=TERRACE[3]-TERRACE[1]-1
    indices=[]
    for y in range(1,height-1):
        for x in range(1,width-1):
            i=2*(y*width+x)
            indices.extend(j for j in (i,i+1) if abs(base[j])>=4)
    assert len(indices)>500, "Not enough visible surface edges in the reference."
    norm=sum(base[i]**2 for i in indices)
    def score(offset):
        other=sum(current[i+offset]**2 for i in indices)
        return sum(base[i]*current[i+offset] for i in indices)/math.sqrt(norm*other)
    aligned=score(0)
    shifted=max(score(2*(y*width+x)) for x,y in ((-1,0),(1,0),(0,-1),(0,1)))
    assert aligned>shifted, "Surface details line up better at a shifted position."
    return aligned


def main(exe, output):
    output.mkdir(parents=True, exist_ok=True)
    base=None
    previous=0.
    for level,clicks in (("low",2),("medium",3),("high",0),("ultra",1)):
        shot=capture_option("textures",level,clicks,exe,output)
        edges=gradients(shot)
        energy=sum(e*e for e in edges)
        if base is None:
            base=edges
        alignment=edge_registration(base,edges)
        contrast=math.sqrt(energy/len(edges))
        print(f"{level}: RMS gradient {contrast:.3f}, edge alignment {alignment:.4f}")
        assert alignment>.95, "The surface pattern shifted when quality changed."
        assert contrast>previous+.02, "Each level must increase visible texture definition."
        previous=contrast
        log=(output/(level+".log")).read_text(encoding="utf-8",errors="replace")
        assert log.count("loaded 16 native world tiles at 128 x 128")==1


if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
