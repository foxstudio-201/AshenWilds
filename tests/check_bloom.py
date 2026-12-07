"""Run the packaged game at four bloom levels and compare its actual framebuffer (Pillow)."""
from pathlib import Path
import sys
from PIL import Image, ImageChops, ImageFilter, ImageStat
from graphics_replay import capture_option


def main(exe, output):
    output.mkdir(parents=True, exist_ok=True)
    levels = {name: capture_option("bloom", name, clicks, exe, output).crop((1090,165,1280,390))
              for name, clicks in (("off",2),("subtle",3),("standard",0),("strong",1))}
    base = levels["off"]
    core = Image.new("L", base.size)
    for y in range(base.height):
        for x in range(base.width):
            r,g,b=base.getpixel((x,y))
            if r>210 and g>100 and r-b>50:
                core.putpixel((x,y),255)
    assert core.getbbox(), "Brazier is missing from the test view"
    # Measure the air around the luminous silhouette. The old 4 px blur misses this band.
    ring = ImageChops.subtract(core.filter(ImageFilter.MaxFilter(45)),core.filter(ImageFilter.MaxFilter(19)))
    previous=0.
    for name in ("subtle","standard","strong"):
        gain=ImageChops.subtract(levels[name],base).getchannel("R")
        mean=ImageStat.Stat(gain, mask=ring).mean[0]
        print(f"{name}: red channel gain in the 10–22 px band = {mean:.2f}")
        assert mean>previous+2, "Bloom levels must produce distinct halos beyond the flame"
        previous=mean


if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
