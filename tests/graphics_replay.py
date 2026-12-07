"""Capture a graphics setting through the native menu at a repeatable frame."""
import subprocess
from PIL import Image


def capture_option(option, level, clicks, exe, output):
    events = []
    def event(frame, kind, code, y=0):
        events.append(f"e {frame} {kind} {code} {y} 0 0")
    def tap(frame, key):
        event(frame, 2, key)
        event(frame+1, 1, key)

    event(2, 7, 920, 205)
    tap(2, 257)                     # Skip splash, create an isolated test profile.
    for letter in "An":
        event(5, 100, ord(letter))
    tap(6, 257)
    tap(8,257)                      # Accept the initial appearance.
    for frame in (9,12,15,18):
        tap(frame,264)
    tap(21,257)                     # Settings opens on Graphics -> Quality.
    if option=="bloom":
        tap(24,263)                 # Previous subtab wraps around to Effects -> Bloom.
    elif option=="textures":
        tap(24,264)                 # Second row of Quality.
    else:
        raise ValueError(option)
    for i in range(clicks):
        tap(27+3*i,257)
    tap(44,256)
    tap(90,298)                     # Identical flame phase and UI state in every run.
    tap(93,264)
    event(96,2,257)
    fixture = output / (level+".rae")
    fixture.write_text(f"c {len(events)}\n"+"\n".join(events)+"\n", encoding="ascii")
    captures = output / level
    with (output / (level+".log")).open("w") as log:
        subprocess.run([str(exe), "--replay", str(fixture), str(captures)], stdout=log,
                       stderr=subprocess.STDOUT, check=True, timeout=120)
    with Image.open(captures/"frame-01.png") as image:
        return image.convert("RGB")
