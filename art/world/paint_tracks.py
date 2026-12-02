"""Create pixel-art footprints, dust and damp riverbank tiles."""
from pathlib import Path
from random import Random
from PIL import Image, ImageDraw, ImageFilter
import math
root=Path(__file__).resolve().parents[2]/'assets/textures/world'
rng=Random(9401)
for i,name in enumerate(('sand','gravel','mud')):
    im=Image.new('RGBA',(64,64));d=ImageDraw.Draw(im)
    outline=[(24,7),(34,4),(42,8),(44,19),(42,30),(36,38),(36,52),(32,58),(23,57),(20,52),(22,38),(20,28),(19,19),(20,11)]
    colors=[(137,104,63),(87,81,70),(58,38,30)]
    d.polygon([(x+1,y+1) for x,y in outline],fill=(220,202,156,130));d.polygon(outline,fill=(*colors[i],200))
    for y in (11,17,23,29,43,50):
        d.line((22,y,30,y+3,41 if y<30 else 35,y-1),fill=(172,151,119,160),width=2)
    for j in range(80+i*24):
        x,y=rng.randrange(16,47),rng.randrange(4,60)
        if im.getpixel((x,y))[3]:d.point((x,y),fill=(*colors[i],rng.randrange(35,150)))
    im.resize((128,128),Image.Resampling.NEAREST).save(root/'effects'/('footprint_'+name+'.png'),optimize=True)
im=Image.new('L',(64,64));d=ImageDraw.Draw(im)
for i in range(29):
    a=rng.random()*math.tau;r=rng.random()*15;x=32+math.cos(a)*r;y=34+math.sin(a)*r
    size=rng.randrange(4,13);d.ellipse((x-size,y-size,x+size,y+size),fill=rng.randrange(99,207))
im=im.filter(ImageFilter.GaussianBlur(2.4));dust=Image.new('RGBA',(64,64),(244,236,218,255));dust.putalpha(im);dust.resize((128,128),Image.Resampling.NEAREST).save(root/'effects/step_dust.png',optimize=True)
for name,base in (('gravel',(119,113,103)),('mud',(91,70,51))):
    im=Image.new('RGB',(64,64),base);d=ImageDraw.Draw(im)
    for i in range(460 if name=='gravel' else 150):
        x,y=rng.randrange(64),rng.randrange(64);r=rng.randrange(2,6);v=rng.randrange(-26,27);h=r if name=='gravel' else 2
        shade=lambda n:tuple(max(0,min(255,c+v+n)) for c in base)
        for dx in (-64,0,64):
            for dy in (-64,0,64):
                a,b=x+dx,y+dy;d.polygon([(a-r,b),(a-1,b-h),(a+r,b-h+1),(a+r+1,b),(a+1,b+h)],fill=shade(-6));d.line((a-r,b,a-1,b-h,a+r-1,b-h+1),fill=shade(10))
    im.resize((128,128),Image.Resampling.NEAREST).save(root/'tiles'/(name+'.png'),optimize=True)
