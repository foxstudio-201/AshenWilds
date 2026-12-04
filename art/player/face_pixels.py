from pathlib import Path
import struct
import zlib


MOUTHS = (
    (".............",".............",".r.........r.","..rrrrrrrrr..","....lllll....","............."),
    (".............",".............","..rrrrrrrrr..","...lllllll...",".............","............."),
    (".............",".r.........r.","..rwwwwwwwr..","...rwwwwwr...","....rrrrr....","............."),
    (".............",".............","....rrrrr....","..rrlllllrr..",".r.........r.","............."),
    (".............",".....rrr.....","....rdddr....","....rtttr....",".....lll.....","............."),
)
# The aperture and the moving iris share the same 16-pixel pitch.
def square_eye(style):
    return tuple("".join("b" if y<3 or (style==2 and y==3) else
                         "s" if y<5 or (style==1 and x<2) else "w"
                         for x in range(16)) for y in range(16))

def square_iris(style):
    def pixel(x,y):
        if not (5<=x<12 and 3<=y<14): return "."
        if 8<=x<10 and 6<=y<8: return "p"
        if y<6: return "u"
        return "a" if y>=11-style%2 else "i"
    return tuple("".join(pixel(x,y) for x in range(16)) for y in range(16))

INK = {".":"efb588","r":"934f4a","l":"c67d6d","d":"582f37","t":"cd797e","w":"fff4df",
       "s":"c8c5bb","b":"513c36","h":"755347","i":"3b989f","u":"265467","a":"69bdb6",
       "p":"253846","g":"fff9e9","c":"586875","k":"414e5c","v":"72848d"}


def write_atlas(path, overlay=False):
    INK.update({"b":"240b10","s":"cfb7b9","w":"f0dedd","h":"be908c",
                "p":"23090f","u":"450f18","i":"7c202a","a":"962f37"})
    size = 256
    pixels = bytearray(bytes.fromhex(INK["."]) * (size*size))
    def tile(col,row,pattern):
        for y in range(32):
            line = pattern[y*len(pattern)//32]
            for x in range(32):
                pos = ((row*32+y)*size + col*32+x)*3
                pixels[pos:pos+3] = bytes.fromhex(INK[line[x*len(line)//32]])
    for i,closed in enumerate(MOUTHS):
        tile(i,0,closed)
        for stage in (1,2):
            rows = [list(line) for line in closed]
            half = (2,2,4,2,2)[i] + stage-1
            for y in range(2,4+stage):
                width = half-int(y==2 or y==3+stage)
                for x in range(6-width,7+width):
                    rows[y][x] = "r" if abs(x-6)==width else ("w" if i==2 and y==2 else "t" if y==3+stage else "d")
            tile(i,stage,rows)
    for i in range(3):
        tile(i,3,square_eye(i))
        tile(i,5,square_iris(i))
        tile(i,6,("bbbb",)*4)
    for i in range(4):
        tile(i,4,tuple("h"*16 if 2<=y<(5,4,6,5)[i] else "."*16 for y in range(8)))
    tile(0,7,("cccccccccccc","vvvvvvvvvvvv","cccccccccccc","cccccccccccc","kkkkkkkkkkkk","cccccccccccc","cccccccccccc","vvvvvvvvvvvv"))
    def chunk(kind,data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
    if overlay:
        skin=bytes.fromhex(INK["."])
        pixels=bytearray(channel for i in range(0,len(pixels),3) for channel in
                         (*pixels[i:i+3],0 if pixels[i:i+3]==skin else 255))
    stride=size*(4 if overlay else 3)
    raw=b"".join(b"\0"+pixels[y*stride:(y+1)*stride] for y in range(size))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",size,size,8,6 if overlay else 2,0,0,0))+
                     chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b""))


if __name__ == "__main__":
    write_atlas(Path(__file__).with_name("Wayfarer_Face.png"))
    write_atlas(Path(__file__).with_name("Wayfarer_Face_Overlay.png"),overlay=True)
