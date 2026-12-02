"""A small repeatable slate-and-linen surface for the character panels."""
import struct
import zlib
from pathlib import Path

def chunk(tag,data):
    return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))
size=128
rows=bytearray()
for y in range(size):
    rows.append(0)
    for x in range(size):
        thread=((x+y*3)%8==0)*3-((y-x)%8==1)*2
        engraving=(abs((x+y)%64-32)+abs((x-y)%64-32) in (30,31))*3
        fleck=((x*719+y*409+x*y*13)%7)-3
        grain=thread+engraving+fleck
        rows.extend((27+grain,37+grain,40+grain))
out=Path(__file__).resolve().parents[2]/"assets/ui/charcoal-weave.png"
out.parent.mkdir(parents=True,exist_ok=True)
out.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",size,size,8,2,0,0,0))
                +chunk(b"IDAT",zlib.compress(rows))+chunk(b"IEND",b""))
