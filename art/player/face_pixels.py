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
EYES = (
    ("..bbbbbbbbbb..",".bssssssssssb.","bwwwwwwwwwwwwb","bwwwwwwwwwwwwb",".bwwwwwwwwwwb.","..ssssssssss.."),
    ("...........bb.",".....bbbbbbssb","..bbbsssswwwwb",".bwwwwwwwwwwb.","..bwwwwwwwbb..","...sssssss...."),
    ("..bbbbbbbbbb..",".bssssssssssb.","bwwwwwwwwwwwwb","bwwwwwwwwwwwwb","bwwwwwwwwwwwwb",".bwwwwwwwwwwb.","..bssssssssb.."),
)
BROWS = (
    ("...bbbbbb....",".bbhhhhhhbbb.","bbhhhhhhhhhhb",".......bbbb.."),
    (".............","...bbbbbbb...",".bbhhhhhhhbb.","............."),
    ("..bbbbbbbbb..","bbhhhhhhhhhbb","bbhhhhhhhhhhb",".bbbbbbbbbbb."),
    (".....bbbb....","...bbhhhhbb..",".bbhh....hhbb","bb.........bb"),
)
INK = {".":"efb588","r":"934f4a","l":"c67d6d","d":"582f37","t":"cd797e","w":"fff4df",
       "s":"c8c5bb","b":"513c36","h":"755347","i":"3b989f","u":"265467","a":"69bdb6",
       "p":"253846","g":"fff9e9","c":"586875","k":"414e5c","v":"72848d"}


def write_atlas(path):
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
    for i,eye in enumerate(EYES):
        tile(i,3,eye)
        tile(i,5,(("wwuuuwww","wuuiiuuw","uigppiiu","uiipppiu","uiipppiu","waiiiaaw","wwaaaaww"),
                  ("wwuuuwww","wugppuuw","uiipppiu","uiipppiu","waiiiaaw","wwaaaaww"),
                  ("wuuuuuw","uugiiau","uiipppu","uiipppu","uiippau","waaaaaw"))[i])
        tile(i,6,("............","............","............","............",".hhhhhhhhhh.","..bbbbbbbb.."))
    for i,brow in enumerate(BROWS):
        tile(i,4,brow)
    tile(0,7,("cccccccccccc","vvvvvvvvvvvv","cccccccccccc","cccccccccccc","kkkkkkkkkkkk","cccccccccccc","cccccccccccc","vvvvvvvvvvvv"))
    def chunk(kind,data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
    raw=b"".join(b"\0"+pixels[y*size*3:(y+1)*size*3] for y in range(size))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",size,size,8,2,0,0,0))+
                     chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b""))


if __name__ == "__main__":
    write_atlas(Path(__file__).with_name("Wayfarer_Face.png"))
