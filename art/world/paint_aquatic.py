"""Draw the axial ribs, mossy edges and seed heads of the two water plants."""
from PIL import Image,ImageDraw
from pathlib import Path
import random
root=Path(__file__).resolve().parents[2]/'assets/textures/world/tiles'
for name,colors in [('marsh_reed',['#3c4a29','#5e7137','#81904a','#a5aa60']),('pondweed',['#1d493a','#2d6246','#477e53','#72a564'])]:
    im=Image.new('RGB',(64,64),colors[1]);d=ImageDraw.Draw(im);rng=random.Random(name)
    for j in range(65):
        x=rng.randrange(64);y=rng.randrange(64);n=rng.randrange(3,15)
        d.line((x,y,x-1,y+n//2,x-3,y+n),fill=colors[rng.randrange(4)],width=rng.randrange(1,3))
    d.line((25,61,29,34,34,5),fill=colors[3],width=2)
    if name=='marsh_reed':
        d.rectangle((45,4,57,24),fill='#78543b')
        for i in range(30):
            x=rng.randrange(45,58);y=rng.randrange(4,23);d.point((x,y),fill='#a58450')
    im.resize((128,128),Image.Resampling.NEAREST).save(root/(name+'.png'))
