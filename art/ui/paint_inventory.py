from pathlib import Path
from PIL import Image, ImageDraw

sheet = Image.new("RGBA", (24 * 8, 24 * 3))
ink, brass, gold, glint = "#242527", "#967246", "#d9ab60", "#ffe7a3"
iron, steel, silver = "#475967", "#84969c", "#d1d7c8"
leather, hide, seam = "#633e34", "#a36c49", "#d39b67"
pine, moss, aqua = "#294e49", "#538176", "#91ba9e"

for i in range(24):
    icon = Image.new("RGBA", (24, 24))
    draw = ImageDraw.Draw(icon)
    def poly(points, fill, outline=ink):
        draw.polygon(points, fill, outline)
    def line(points, color, width=1):
        draw.line(points, color, width)
    def rect(box, color):
        draw.rectangle(box, color)
    def gem(x, y):
        poly([(x,y-3),(x+3,y),(x,y+4),(x-3,y)], "#418c91")
        rect((x-1,y-1,x,y), "#c6efe0")
    def band(box):
        draw.ellipse(box, brass, ink, 1)
        x,y,r,b=box
        draw.ellipse((x+2,y+2,r-2,b-2), (0,0,0,0),gold,1)
    if i==0:
        poly([(3,18),(5,8),(10,3),(15,3),(20,9),(21,19),(15,21),(7,20)],pine)
        poly([(7,15),(9,9),(14,7),(17,12),(17,18),(9,18)],iron)
        line([(5,14),(8,7),(13,4),(17,6)],aqua);line([(7,19),(12,21),(19,19)],brass)
    elif i==1:
        poly([(3,6),(8,4),(11,7),(14,7),(16,4),(21,6),(22,12),(18,14),(17,21),(7,21),(6,14),(2,12)],moss)
        line([(6,12),(7,8),(9,6)],aqua);line([(16,7),(11,13),(8,18)],leather,2);rect((7,17,17,19),hide);rect((11,17,13,18),gold)
    elif i==2:
        poly([(5,3),(18,3),(19,10),(17,21),(12,21),(12,12),(10,13),(9,21),(4,21),(4,12)],iron)
        rect((5,4,17,6),leather);rect((10,4,12,5),gold);line([(7,9),(6,17)],steel);line([(15,10),(14,16)],steel)
    elif i==3:
        for x,y in [(4,2),(10,7)]:
            poly([(x+2,y),(x+8,y),(x+8,y+8),(x+11,y+10),(x+11,y+13),(x,y+13),(x,y+10),(x+2,y+8)],leather)
            rect((x+2,y+1,x+7,y+3),hide);line([(x+3,y+5),(x+6,y+5)],gold);line([(x+1,y+11),(x+9,y+11)],seam)
    elif i==4:
        poly([(2,7),(7,11),(9,6),(12,10),(16,5),(17,10),(21,6),(20,16),(12,19),(4,16)],brass)
        line([(3,9),(7,13),(10,9),(12,12),(16,8),(17,12),(20,9)],glint);gem(12,14)
    elif i==5:
        band((7,2,16,14));poly([(12,11),(16,15),(15,19),(12,22),(9,19),(8,15)],gold);rect((11,14,12,17),glint)
    elif i==6:
        line([(3,3),(6,10),(12,16),(18,10),(21,3)],brass,2);line([(5,5),(7,9),(11,13)],gold)
        poly([(12,12),(17,17),(12,22),(7,17)],gold);gem(12,17)
    elif i==7:
        poly([(4,8),(14,3),(19,6),(20,16),(9,21),(4,18)],brass)
        poly([(6,8),(14,5),(17,6),(9,10)],iron);line([(6,12),(9,14),(18,10)],glint);line([(7,17),(10,18),(18,14)],gold)
    elif i==8:
        band((4,5,19,21));poly([(7,6),(11,2),(15,3),(17,7),(13,11),(9,10)],"#9f5545");rect((10,4,12,5),glint)
    elif i==9:
        poly([(2,8),(20,6),(21,13),(4,17),(2,15)],leather);line([(4,10),(18,8)],seam)
        rect((9,8,15,14),gold);rect((11,10,13,12),leather);rect((14,10,16,11),glint)
    elif i==10:
        band((3,6,20,17));gem(8,16);line([(14,15),(14,20)],gold);rect((13,19,15,20),glint)
    elif i==11:
        draw.rectangle((8,2,15,8),outline=seam,width=2)
        poly([(5,6),(18,5),(21,9),(21,19),(17,22),(5,21),(3,17),(3,10)],leather)
        poly([(4,7),(17,6),(20,8),(18,13),(7,14),(4,12)],moss)
        rect((7,14,9,20),hide);rect((15,13,17,20),hide);rect((7,15,9,16),gold);rect((15,14,17,15),gold)
        line([(5,8),(16,7)],aqua)
    elif i==12:
        draw.arc((6,2,17,17),180,360,silver,2);rect((4,10,19,20),brass);rect((6,11,17,12),gold);rect((11,14,12,17),ink)
    elif i==13:
        draw.ellipse((3,3,15,15),outline=silver,width=2);line([(14,14),(20,20)],seam,3)
    elif i==14:
        for x in (4,13):
            for y in (4,13):
                rect((x,y,x+6,y+6),steel);rect((x+1,y+1,x+5,y+1),glint)
    elif i==15:
        poly([(2,18),(6,12),(10,9),(13,4),(21,18)],steel);poly([(8,12),(13,4),(17,12),(14,10),(12,12),(11,10)],silver)
    elif i==16:
        for y in (5,11,17):
            rect((3,y,20,y+3),steel);rect((10 if y==11 else 15,y,11 if y==11 else 16,y+3),ink)
    elif i==17:
        rect((10,12,13,21),hide);poly([(12,2),(19,11),(16,11),(21,16),(3,16),(8,10),(5,10)],pine);line([(11,6),(7,12)],aqua)
    elif i==18:
        poly([(3,15),(6,7),(20,3),(18,13),(12,18),(6,18)],moss);line([(3,21),(16,8)],aqua)
    elif i==19:
        poly([(12,2),(19,7),(18,16),(12,22),(5,15),(5,8)],pine);gem(12,11);line([(6,8),(12,4),(17,7)],gold)
    elif i==20:
        line([(5,3),(18,3),(15,8),(10,12),(17,19),(18,21),(5,21),(7,17),(13,11),(7,6),(5,3)],brass,2);rect((8,18,15,19),glint)
    elif i==21:
        rect((8,3,15,11),seam);poly([(8,12),(15,12),(19,16),(20,21),(3,21),(4,16)],moss);line([(7,15),(10,18),(14,14)],gold)
    elif i==22:
        line([(5,20),(15,8)],hide,3);poly([(8,5),(12,2),(21,10),(18,14),(15,13),(11,9),(8,8)],steel);line([(11,4),(18,10)],silver)
    else:
        rect((0,0,23,23),"#24302f");rect((1,1,22,22),"#202b2c");rect((2,2,21,21),"#1b2528")
        for x,y in [(4,5),(14,9),(8,16),(18,19),(7,7),(12,4),(5,14)]:
            rect((x,y,x+1,y),"#20292a")
    sheet.paste(icon, ((i%8)*24, (i//8)*24))

sheet.save(Path(__file__).resolve().parents[2]/"assets/ui/inventory.png")
