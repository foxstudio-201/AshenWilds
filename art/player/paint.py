"""Paint the UV swatches in sRGB. Coordinates within each swatch start at top left."""
import math
import random
import struct
import zlib

TILE = 32
COLS = 8
ROWS = 4
KINDS = "skin face scalp neck ear nose brow lip cheek hand palm cuff foot sole chest belly back shoulder knee leg shorts waist hem pocket leather gold enamel white iris pupil glint umber".split()
BASE = ("e3a475 efb588 ecb285 d3996b dd976f f3b582 68453b a25747 eb9f7d "
        "e9a979 edaf7a f7c69b e4a578 e7ac7c f1b784 e7a77a e1a074 "
        "edb17c e2a27a ecb27e 66798a 445665 8899a0 657789 795745 "
        "d4ac64 388685 f7eee2 3b989f 24384a fff8e6 8d6452").split()
assert len(KINDS) == len(BASE) == 32

def rgb(hexcolor):
    return tuple(bytes.fromhex(hexcolor))

def paint(path):
    width, height = COLS*TILE, ROWS*TILE
    canvas = bytearray(width*height*3)
    rng = random.Random(843)
    for i, (kind, base) in enumerate(zip(KINDS, BASE)):
        ox, oy = i%COLS*TILE, i//COLS*TILE
        def rect(x, y, w, h, ink):
            color = rgb(ink) if isinstance(ink, str) else ink
            for row in range(max(0,y),min(TILE,y+h)):
                for col in range(max(0,x),min(TILE,x+w)):
                    p = ((oy+row)*width+ox+col)*3
                    canvas[p:p+3] = bytes(color)
        foundation = rgb(base)
        for y in range(TILE):
            for x in range(TILE):
                shade = (3-(y//5)) + (1 if (x//4+y//6)%3==0 else 0)
                rect(x,y,1,1,tuple(max(0,min(255,c+shade)) for c in foundation))
        # Dither in little clusters rather than continuous gradients.
        for _ in range(22):
            x,y = rng.randrange(30),rng.randrange(29)
            d = rng.choice([-5,-3,3,5])
            rect(x,y,rng.randint(1,4),rng.randint(1,2),tuple(max(0,min(255,c+d)) for c in foundation))
        if kind == "face":
            for x in (3,22):
                rect(x,21,7,2,"eaa27c"); rect(x+2,23,4,1,"edaa81")
                rect(x+1,20,1,1,"d48d69"); rect(x+4,20,1,1,"d48d69")
            rect(10,29,12,1,"d89770")
        if kind == "ear":
            rect(7,8,17,15,"ca876a"); rect(11,12,9,11,"af725b")
        if kind in ("chest","belly","back"):
            if kind=="chest":
                for x in (3,18):
                    rect(x,5,10,1,"f9c99a"); rect(x+1,6,6,1,"f9c99a")
                    rect(x,24,11,1,"d89c73"); rect(x+2,25,8,1,"dda278")
            elif kind=="belly":
                rect(15,21,2,2,"c98b66"); rect(16,23,2,1,"f3bd8d")
            else:
                rect(15,5,1,15,"d79a71")
        if kind in ("shorts","pocket","hem","waist"):
            for y in range(3,32,4):
                rect(3,y,1,2,"9da7a6"); rect(28,y,1,2,"495e71")
            if kind=="pocket":
                for j in range(7): rect(4+j*2,3+j,3,2,"455865")
            if kind=="hem": rect(0,3,32,3,"a3acaa"); rect(0,23,32,3,"5e7180")
            if kind=="waist":
                rect(0,5,32,2,"878f8b"); rect(0,25,32,3,"354952")
        if kind in ("hand","foot","sole"):
            # Crisp, stepped pixel highlights for a broad mitten / squared boot.
            rect(7,8,18,2,"f4c398"); rect(10,6,12,2,"f6cba0")
            rect(5,12,4,8,"d99b72"); rect(23,12,4,8,"d99b72")
            rect(9,23,14,2,"d6936c"); rect(11,25,10,1,"ca8665")
            if kind=="sole": rect(3,26,26,3,"9c7355"); rect(6,29,20,1,"765d4d")
        if kind=="brow":
            for x in range(2,31,5): rect(x,7,2,9,"795446")
        if kind=="iris":
            rect(0,0,32,8,"2b6379"); rect(0,24,32,8,"62c1bb")
        if kind=="enamel":
            for j in range(9):
                rect(15-j,6+j,2,2,"e2bc72"); rect(15+j,6+j,2,2,"e2bc72")
                rect(7+j,14+j,2,2,"e2bc72"); rect(23-j,14+j,2,2,"e2bc72")
        if kind=="gold":
            rect(0,2,32,4,"f0d59a"); rect(0,26,32,4,"b18851")
        if i < 20 and i not in (6,7):
            # Broad square clusters sampled from the front/side character sheet.
            tones=("9d7477","bc9090","d6a6a0","e5b4aa","edc1b4","efcbbf","f4d2c6")
            for y in range(32):
                for x in range(32):
                    edge=min(x,31-x)
                    shade=5
                    if edge<5 or y<4 or y>=28: shade=4
                    if edge<2 or y>=30: shade=3
                    if x<4 and 4<=y<24: shade-=1
                    if kind in ("leg","shoulder","neck","back") and y<5: shade-=1
                    if kind in ("back","scalp","neck","sole"): shade-=1
                    if ((x//4)*7+(y//4)*13+i*5)%17==0 and shade<5: shade-=1
                    if kind in ("hand","foot","leg") and 11<y<16 and edge<6: shade=2
                    if kind=="ear" and 8<=x<24 and 9<=y<24: shade=2 if x<14 else 3
                    if kind=="chest" and 23<=y<27 and 5<=edge<14: shade=3
                    rect(x,y,1,1,tones[shade])
    def chunk(name,data):
        return struct.pack(">I",len(data))+name+data+struct.pack(">I",zlib.crc32(name+data)&0xffffffff)
    rows = b"".join(b"\0"+canvas[i:i+width*3] for i in range(0,len(canvas),width*3))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",width,height,8,2,0,0,0))+chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b""))
