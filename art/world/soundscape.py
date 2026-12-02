"""Rebuild the released Foley from CC0 recordings. Requires numpy and soundfile.
Pass a directory containing the source files listed below. Missing files download from OGA.
"""
from pathlib import Path
from zipfile import ZipFile
from urllib.request import urlopen, Request
from urllib.parse import quote
import io,sys
import numpy as np
import soundfile as sf

cache=Path(sys.argv[1]);cache.mkdir(parents=True,exist_ok=True)
output=Path(__file__).resolve().parents[2]/'assets/audio'
sources={'steps.zip':'[kdd]DifferentSteps_0.zip','rpg_sound_pack.zip':'rpg_sound_pack.zip',
         'kenney_interfaceSounds.zip':'kenney_interfaceSounds.zip','wind1.wav':'wind1.wav',
         'splash1_0.wav':'splash1_0.wav','splash2_0.wav':'splash2_0.wav','drowning_0.wav':'drowning_0.wav',
         'forest_2.ogg':'forest_2_0.ogg'}
for name,remote in sources.items():
    file=cache/name
    if not file.exists():
        req=Request('https://opengameart.org/sites/default/files/'+quote(remote),headers={'User-Agent':'AshenWilds asset build'})
        file.write_bytes(urlopen(req,timeout=60).read())
(output/'cathedral_in_the_forest.ogg').write_bytes((cache/'forest_2.ogg').read_bytes())
rate=32000
archives={prefix:ZipFile(cache/file) for prefix,file in [('k','steps.zip'),('r','rpg_sound_pack.zip'),('i','kenney_interfaceSounds.zip')]}
def read(key):
    prefix,name=key.split(':',1)
    source=cache/name if prefix=='w' else io.BytesIO(archives[prefix].read(('RPG Sound Pack/' if prefix=='r' else 'Audio/' if prefix=='i' else '')+name))
    a,hz=sf.read(source,always_2d=True);a=a.mean(axis=1)
    return np.interp(np.arange(int(len(a)*rate/hz))*hz/rate,np.arange(len(a)),a)
def trim(a):
    nz=np.flatnonzero(abs(a)>max(.004,abs(a).max()*.018))
    return a[max(nz[0]-90,0):] if nz.size else a
def filter_highs(a,hz):
    bins=np.fft.rfftfreq(len(a),1/rate)
    return np.fft.irfft(np.fft.rfft(a)/(1+(bins/hz)**4),n=len(a))
def wave(name,a,target=.76,loop=False):
    if loop:
        n=min(rate,len(a)//4);fade=np.linspace(0,1,n);a=np.r_[a[n:-n],a[-n:]*(1-fade)+a[:n]*fade]
    else:
        p=min(len(a)//3,int(rate*.025));a[:32]*=np.linspace(0,1,32);a[-p:]*=np.linspace(1,0,p)
    a-=np.mean(a);a*=min(target/(.001+np.max(abs(a))),.14/(.001+np.sqrt(np.mean(a*a))))
    sf.write(output/(name+'.wav'),a,rate,subtype='PCM_16')
src={'stone':'k:stone01.ogg','gravel':'k:gravel.ogg','mud':'k:mud02.ogg','grass':'k:leaves02.ogg','leaf':'k:leaves01.ogg',
     'wood':'k:wood01.ogg','board':'k:wood02.ogg','log':'k:wood03.ogg','cloth':'r:inventory/cloth-heavy.wav','silk':'r:inventory/cloth.wav',
     'metal':'r:inventory/metal-small1.wav','ore':'r:inventory/metal-ringing.wav','swing':'r:battle/swing2.wav',
     'hurt':'r:NPC/giant/giant2.wav','ui':'i:click_003.ogg','splash':'w:splash1_0.wav','stroke':'w:splash2_0.wav',
     'wind':'w:wind1.wav','wet':'w:drowning_0.wav'}
audio={key:trim(read(path)) for key,path in src.items()}
# Primary recording, underlayer, underlayer gain, playback speed, low-pass cutoff, duration.
palette={
 'step_stone':('stone','gravel',.11,1.03,7900,.36),'step_deep':('stone','log',.23,.82,3900,.42),
 'step_gravel':('gravel','stone',.12,1.05,9100,.41),'step_sand':('mud','gravel',.22,1.16,2800,.32),
 'step_mud':('mud','stroke',.13,.86,4200,.46),'step_loam':('mud','cloth',.28,1.10,4900,.37),
 'step_grass':('grass','mud',.30,.98,6300,.39),'step_snow':('gravel','grass',.52,.78,2800,.49),
 'step_wood':('wood','board',.18,1.01,7300,.40),'step_leaves':('leaf','grass',.32,1.08,8000,.45),
 'step_metal':('stone','metal',.35,.91,8400,.43),'step_bedrock':('log','stone',.65,.78,3100,.41),
 'step_pine':('grass','leaf',.45,.88,6000,.45),'step_shrine':('board','ore',.21,.92,7400,.47),
 'step_flagstone':('stone','board',.38,1.13,6800,.38),'step_carved':('stone','metal',.12,.91,5700,.40),
 'ui':('ui','ore',.05,.91,5900,.20),'jump':('silk','swing',.23,1.15,6700,.30),
 'strike':('log','stone',.38,1.17,7200,.33),'damage':('hurt','cloth',.4,1.16,3800,.44),
 'petals':('silk','grass',.32,1.26,6200,.33),'brush':('leaf','cloth',.23,.95,6900,.42),
 'splash':('splash','stroke',.15,.89,10800,.82),'stroke':('stroke','splash',.11,1.08,5500,.58)}
def foley(key,n,speed,offset):
    data=audio[key];p=np.arange(n)*speed+offset;return np.interp(p,np.arange(len(data)),data,left=0,right=0)/(.001+abs(data).max())
for name,(first,second,mix,speed,cut,seconds) in palette.items():
    for v in range(3):
        length=int(seconds*rate);tone=(.95,1.,1.075)[v]
        a=foley(first,length,speed*tone,v*21)
        b=foley(second,length,speed/tone,v*57);delay=int(rate*(.014+v*.007))
        a[delay:]+=mix*b[:-delay];wave(name+('' if not v else '_'+str(v+1)),filter_highs(a,cut))
wave('wind',filter_highs(audio['wind'][:rate*23],5400),.55,True)
bed=filter_highs(audio['wind'][:rate*8],190)
gurgle=np.resize(filter_highs(audio['wet'],430),len(bed))
wave('submerged',bed/(.001+abs(bed).max())*.42+gurgle/(.001+abs(gurgle).max())*.3,.52,True)
