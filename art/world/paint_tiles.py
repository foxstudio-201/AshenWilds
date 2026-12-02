"""Paint the original 128px Ashen Wilds block materials. Python 3, no dependencies."""
from math import ceil, cos, sin, radians
from pathlib import Path
import struct
import zlib

SIZE = 128
DEST = Path(__file__).resolve().parents[2] / "assets/textures/world/tiles"
# Each ramp runs from the occlusion cut to the light-catching ridge.
STONE = "424855 545d6b 646d7a 727d88 858d94 969da1 a8abaa"
LIME = "444551 575660 706b6b 867f75 9c9383 b3a591 c5b69d"
METAL = "35363e 494047 5f4c49 795c4c 987453 b59162 d5b57b"


class Tile:
    def __init__(self, ramp, base=3):
        self.palette = [bytes.fromhex(c) for c in ramp.split()]
        self.pixels = [bytearray([base])*SIZE for _ in range(SIZE)]

    def rect(self, x, y, w, h, ink):
        for j in range(y,y+h):
            row = self.pixels[j % SIZE]
            for i in range(x,x+w):
                row[i % SIZE] = ink

    def poly(self, points, ink, step=2):
        """Fill a stepped silhouette on the repeatable canvas without antialiasing."""
        for y in range((min(p[1] for p in points)//step)*step, max(p[1] for p in points), step):
            scan = y + step/2
            cuts = sorted(a+(c-a)*(scan-b)/(d-b) for (a,b),(c,d) in zip(points,points[1:]+points[:1])
                          if (b <= scan < d) or (d <= scan < b))
            for left,right in zip(cuts[::2],cuts[1::2]):
                x = ceil(left/step-.5)*step
                end = ceil(right/step-.5)*step
                self.rect(x,y,end-x,step,ink)

    def shifted(self, points, x, y, ink, step=2):
        self.poly([(x+a,y+b) for a,b in points],ink,step)

    def save(self,name):
        def chunk(kind,data):
            return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
        rgba=name in ("leaves","needles")
        colors=[c+(bytes([0 if i==0 else 255]) if rgba else b"") for i,c in enumerate(self.palette)]
        rows=b"".join(b"\0"+b"".join(colors[i] for i in row) for row in self.pixels)
        header=struct.pack(">2I5B",SIZE,SIZE,8,6 if rgba else 2,0,0,0)
        (DEST/(name+".png")).write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",header)
                                          +chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b""))


def flagstone():
    t=Tile(STONE)
    # One slab per top face. Broad planes leave space between the two fracture lines.
    t.poly([(1,3),(98,3),(88,14),(64,18),(50,30),(20,32),(1,44)],4)
    t.poly([(45,106),(62,94),(79,94),(97,81),(125,76),(125,122),(38,122)],2)
    t.poly([(0,0),(128,0),(120,5),(42,5),(35,8),(7,8),(7,104),(1,119)],5)
    t.poly([(0,124),(82,124),(90,120),(116,120),(121,114),(124,12),(128,7),
            (128,128),(0,128)],1)
    t.poly([(0,58),(12,62),(19,61),(27,69),(37,71),(45,82),(32,74),(23,73),(15,65),(4,65)],2)
    t.poly([(79,0),(78,12),(68,22),(68,30),(58,38),(64,29),(64,20),(74,10)],2)
    t.poly([(88,58),(102,48),(117,46),(103,51),(98,57)],4)
    t.rect(8,5,19,2,6); t.rect(97,121,15,2,4)
    return t


def lozenge(t,x,y,w,h,ink):
    t.shifted([(0,-h),(w,0),(0,h),(-w,0)],x,y,ink)


def star(t,x,y,r,ink):
    # The wayfinder cut used on a few stones along the centre of the arcade.
    a=r//5; b=r//2
    t.shifted([(0,-r),(a,-a),(b,-b),(a,0),(r,0),(a,a),(b,b),(0,a),
               (0,r),(-a,a),(-b,b),(-a,0),(-r,0),(-a,-a),(-b,-b),(0,-a)],x,y,ink)


def weathered():
    t=Tile(STONE)
    t.poly([(0,0),(128,0),(122,4),(62,4),(51,7),(25,7),(18,11),(1,11)],5)
    t.poly([(3,12),(47,8),(41,18),(29,22),(20,35),(3,42)],4)
    t.poly([(119,29),(128,19),(128,128),(0,128),(0,123),(44,123),(62,118),
            (93,117),(106,108),(118,105),(123,72)],2)
    t.poly([(0,126),(68,125),(78,121),(105,122),(117,115),(125,114),(126,37),(128,34),
            (128,128),(0,128)],1)
    # An iron vein has a dark cut and a slim raised lip on one side.
    vein=[(126,45),(118,48),(107,48),(96,57),(85,60),(77,71),(63,77),
          (74,70),(82,57),(95,53),(104,45),(116,45)]
    t.shifted(vein,0,2,4); t.poly(vein,1)
    for x,y in ((29,69),(39,63),(35,77)):
        t.shifted([(0,3),(6,-2),(8,0),(6,4),(2,6)],x,y,4)
        t.rect(x+3,y,3,2,5)
    return t


def votive():
    t=Tile("343b47 474d56 595d62 706f6c 898273 a49478 bdac89 cbbd95")
    # A carved niche frames a bronze flame. The notch and flame are drawn on the
    # tile itself so the relief still reads when the pillar is viewed in shadow.
    panel=[(18,21),(39,21),(39,15),(52,15),(52,7),(76,7),(76,15),(89,15),(89,21),(110,21),
           (110,97),(94,97),(94,105),(80,105),(80,114),(69,114),(64,122),(59,114),
           (48,114),(48,105),(34,105),(34,97),(18,97)]
    t.shifted(panel,0,2,5); t.poly(panel,1)
    t.poly([(24,26),(46,26),(46,20),(58,20),(58,15),(71,15),(71,20),(83,20),(83,26),
            (103,26),(103,92),(90,92),(90,100),(76,100),(76,108),(63,116),(52,105),
            (52,99),(39,99),(39,92),(24,92)],2)
    t.poly([(40,79),(40,67),(48,55),(51,62),(54,53),(53,44),(64,35),(73,23),
            (72,38),(66,48),(69,61),(76,55),(79,47),(84,59),(87,70),(82,80),(75,85),(52,85)],4)
    t.poly([(52,79),(53,69),(59,62),(61,54),(65,63),(64,71),(72,65),(71,75),(65,82),(56,83)],6)
    t.rect(39,87,49,3,5);t.rect(47,92,33,2,4);lozenge(t,64,101,5,5,5)
    return t


def masonry():
    t=Tile(LIME)
    t.poly([(-4,12),(22,4),(57,5),(80,-1),(96,-1),(64,12),(40,14),(24,22),(-4,28)],4)
    t.poly([(50,62),(66,54),(87,54),(100,47),(119,49),(100,52),(82,61),(64,62)],4)
    t.poly([(-8,102),(13,92),(38,92),(59,82),(81,82),(65,90),(45,93),(33,101),(4,107)],2)
    t.poly([(103,25),(101,36),(93,43),(94,53),(84,64),(90,51),(89,42),(97,34)],1)
    t.poly([(104,27),(104,37),(97,44),(96,49),(94,44),(101,35)],4)
    for x,y in ((23,48),(63,110)):
        t.shifted([(0,2),(8,0),(14,2),(11,6),(3,6)],x,y,2)
        t.rect(x+4,y+6,5,2,4)
    return t


def carved():
    t=Tile("403e43 57504e 6c625c 8a7966 a08a6d b19b7d c2ab8b")
    for y,h,c in ((0,6,2),(6,3,5),(10,7,2),(18,3,4),(105,2,5),(108,8,2),(118,3,5),(122,6,1)):
        t.rect(0,y,128,h,c)
    # A shallow, repeating frieze of lance-shaped leaves.
    for x in (0,64):
        t.shifted([(0,90),(0,75),(20,53),(28,37),(33,28),(33,47),(26,67),(13,80)],x,0,2)
        t.shifted([(4,81),(12,66),(26,49),(30,40),(26,60),(17,72)],x,0,4)
        t.shifted([(34,82),(41,67),(58,58),(52,72),(44,81)],x,0,2)
        t.rect(x+26,89,6,3,5)
    return t


def cliff():
    t=Tile("414452 545865 656a75 787c82 898d8c 9da09a b0b2a5")
    for x,y,dx,dy in ((3,4,0,0),(54,43,11,2),(8,90,0,4),(100,-14,-3,0)):
        t.shifted([(-9,16),(10,2),(30,-2),(53,0),(46,9),(28,17),(4,21)],x,y,4,3)
        t.shifted([(-9,16),(4,21),(28,17),(46,9),(39,20),(17,28),(-1,29)],x,y,2,3)
        t.shifted([(19,3),(34,0),(49,0),(41,4)],x+dx,y+dy,5)
    return t


def grass():
    t=Tile("3e5048 4d6150 5c7057 6c815c 829564 97a56e adb279")
    for x,y in ((5,13),(76,55),(25,99),(106,111),(60,4)):
        t.shifted([(-8,15),(3,7),(19,5),(30,1),(24,9),(8,14)],x,y,2)
        t.shifted([(-4,8),(-8,-2),(1,5),(4,-12),(9,1),(21,-8),(15,4),(28,1),(17,11),(5,13)],x,y,4)
        t.shifted([(5,4),(6,-8),(9,0),(8,7)],x,y,5)
    return t


def leaf_tile(pine):
    # Build a broad cluster on the full square tile. The silhouette recedes
    # at the corners; individual blades also cut small notches into the edges.
    ramp=("2d483e 203f38 315a43 42784d 608c59 83a967 a6bd7d" if pine else
          "32472f 294335 3e603b 557444 73924c 92a858 b0bd75")
    t=Tile(ramp,0)
    outline=[(15,13),(33,14),(38,6),(51,8),(60,3),(77,8),(94,4),(100,16),(115,13),
             (112,29),(123,37),(119,53),(127,64),(120,78),(124,95),(111,101),(113,114),
             (95,111),(86,123),(73,118),(58,125),(46,118),(32,123),(26,111),(13,114),
             (15,98),(5,92),(10,77),(2,65),(9,49),(4,34),(17,29)]
    mask=Tile(ramp,0);mask.poly(outline,1)
    # The shadowed bed sits inside the perimeter, leaving the outer blades free.
    t.poly([(round(64+(x-64)*.84),round(64+(y-64)*.85)) for x,y in outline],1)
    # (centre, direction, length, breadth). Offset rows overlap like a real
    # crown. Light is grouped along the central fold; tips and petioles taper.
    clusters=[(22,22,-132,35,19),(50,17,-68,37,19),(82,16,-34,35,20),(103,28,-72,34,19),
              (14,47,-151,36,21),(40,41,-116,43,23),(67,35,-57,40,23),(93,46,-30,42,23),(113,52,-52,33,19),
              (22,73,150,39,21),(49,64,-143,42,25),(77,59,-69,43,23),(102,73,-28,40,21),
              (19,97,147,34,19),(42,90,152,43,24),(69,86,119,37,22),(90,96,33,38,22),
              (40,111,146,34,20),(65,109,106,36,20),(91,112,40,35,19)]
    for index,(cx,cy,angle,length,width) in enumerate(clusters):
        a=radians(angle);du,dv=cos(a),sin(a)
        def blade(points,ink,dy=0):
            t.poly([(round(cx+u*length*du-v*width*dv),round(cy+u*length*dv+v*width*du+dy)) for u,v in points],ink)
        if pine:
            # Several asymmetric needle fans share each twig.
            blade([(-.53,.05),(.23,-.09),(.52,-.03),(-.48,.14)],2)
            for j in range(4):
                root=-.48+j*.21;span=.52-j*.085
                for sign in (-1,1):
                    u=root+(.06 if sign>0 else 0)
                    blade([(u,0),(u+.12,sign*.23),(u+.38,sign*span),
                           (u+.27,sign*.16),(u+.11,0)],2+(index+j)%2)
                    blade([(u+.09,sign*.08),(u+.23,sign*.33),(u+.37,sign*span),
                           (u+.25,sign*.22)],4+(j+index)%2)
            blade([(.17,0),(.40,-.12),(.61,-.04),(.35,.03)],4)
        else:
            leaf=[(-.57,.03),(-.39,-.22),(-.28,-.39),(-.15,-.36),(.01,-.51),
                  (.20,-.40),(.40,-.22),(.59,-.07),(.43,.03),(.28,.24),(.10,.42),
                  (-.06,.39),(-.20,.49),(-.40,.27)]
            blade(leaf,1,2);blade(leaf,3 if index%4 else 2)
            blade([(-.49,.02),(-.29,-.24),(-.14,-.31),(.02,-.45),(.23,-.33),
                   (.43,-.17),(.56,-.07),(.14,-.08),(-.13,.01)],4+(index%4==1))
            blade([(-.36,.06),(-.11,.08),(.17,-.01),(.42,-.10),(.17,.10),(-.14,.20)],2)
            blade([(-.42,.07),(-.13,.02),(.14,-.08),(.49,-.11),(.12,-.01),(-.13,.09)],5)
            blade([(-.10,-.02),(.02,-.26),(.11,-.31),(.03,-.12)],5+(index%5==0))
            blade([(.01,.08),(.15,.25),(.20,.25),(.12,.11)],3)
    for y in range(SIZE):
        for x in range(SIZE):
            if not mask.pixels[y][x]:t.pixels[y][x]=0
    return t


def grass_bank():
    t=cliff()
    offset=len(t.palette); t.palette.extend(grass().palette)
    edge=[(0,18),(11,18),(11,26),(22,26),(22,20),(39,20),(39,14),(57,14),(57,22),(68,22),
          (68,31),(77,31),(77,25),(97,25),(97,16),(112,16),(112,21),(128,21)]
    shape=[(0,0),(128,0)]+list(reversed(edge))
    t.shifted(shape,0,4,1); t.poly(shape,offset+2)
    t.poly([(0,0),(128,0),(128,10),(100,9),(88,17),(66,15),(61,9),(40,9),(32,14),(9,13),(0,9)],offset+3)
    return t


def bark(end):
    t=Tile("3d363b 504044 635048 795f50 8d7059 a28567 b39a75",3)
    if end:
        for r,c in ((64,1),(57,4),(49,2),(43,4),(34,2),(28,4),(19,2),(12,4),(6,2)):
            t.shifted([(-r,-r//2),(-r//2,-r),(r//2,-r),(r,-r//2),(r,r//2),
                       (r//2,r),(-r//2,r),(-r,r//2)],62,66,c,3)
    else:
        for x in (2,37,76,110):
            t.shifted([(1,-4),(10,-4),(13,28),(6,52),(7,76),(-2,96),(1,128),(-5,128),
                       (-8,90),(1,69),(0,47),(8,24)],x,0,2)
            t.shifted([(12,0),(17,0),(19,22),(13,40),(14,57),(9,66),(10,38),(15,24)],x,0,4)
        for w,h,ink in ((13,25,2),(8,18,4),(4,10,1)): lozenge(t,67,82,w,h,ink)
    return t


def slate():
    t=Tile("303744 424b5b 525f6f 657583 7b8c94 929f9e a7aca4")
    for row in range(2):
        for col in range(2):
            x=col*64+row*32; y=row*64
            t.shifted([(0,0),(64,0),(64,46),(52,58),(28,64),(8,55),(0,47)],x,y,1)
            t.shifted([(2,0),(61,0),(61,43),(49,54),(29,59),(11,52),(2,43)],x,y,3)
            t.shifted([(2,0),(20,0),(12,25),(13,44),(30,57),(10,50),(2,42)],x,y,4)
            t.shifted([(60,18),(60,44),(46,54),(34,56),(47,48)],x,y,2)
    return t


def bronze():
    t=Tile(METAL)
    for y,h,c in ((0,4,1),(4,3,5),(8,5,4),(15,2,2),(106,2,4),(110,6,2),(119,3,5),(124,4,1)):
        t.rect(0,y,128,h,c)
    for x in (10,74):
        lozenge(t,x,56,8,9,1); lozenge(t,x,54,6,6,4); t.rect(x-3,51,4,2,6)
        t.shifted([(8,23),(23,21),(35,25),(17,25)],x,0,4)
        t.shifted([(14,91),(26,85),(49,83),(31,89)],x,0,2)
    return t


def coals():
    t=Tile("502e32 793b34 9f4c38 b9643b da8542 efab56 ffce74",2)
    for y in range(0,128,32):
        for x in range(0,128,32):
            ox=x+(y//32 % 2)*15
            t.shifted([(-14,-3),(-7,-13),(7,-14),(15,-6),(10,8),(3,15),(-10,11)],ox,y,4)
            t.shifted([(-11,-1),(-4,-10),(7,-11),(11,-5),(3,4),(-7,6)],ox,y,2)
            t.shifted([(-6,10),(6,4),(12,-4),(10,7),(0,14)],ox,y,5)
    return t


if __name__=="__main__":
    DEST.mkdir(parents=True,exist_ok=True)
    seal=flagstone()
    for w,h,c in ((36,47,2),(33,43,4),(28,37,3)): lozenge(seal,64,65,w,h,c)
    star(seal,64,66,28,1); star(seal,64,64,25,5); lozenge(seal,64,64,4,7,2)
    tiles={"flagstone":flagstone(),"sealstone":seal,"masonry":masonry(),"carved":carved(),"cliff":cliff(),
           "grass":grass(),"leaves":leaf_tile(False),"bark":bark(False),"endgrain":bark(True),"weathered":weathered(),"votive":votive(),"needles":leaf_tile(True),"grass_bank":grass_bank(),
           "slate":slate(),"bronze":bronze(),"coals":coals()}
    for name,tile in tiles.items(): tile.save(name)
