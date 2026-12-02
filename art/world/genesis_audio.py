"""Render the Keeper's three English readings and the four original genesis sound cues."""
from pathlib import Path
import argparse
import wave
import numpy as np


ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets/audio/genesis"
RATE = 32000

def write_wave(name, data):
    peak = max(0.01, np.max(np.abs(data)))
    with wave.open(str(OUT / (name + ".wav")), "wb") as out:
        out.setparams((2, 2, RATE, 0, "NONE", ""))
        out.writeframes((np.clip(data / peak, -1, 1) * 26000).astype("<i2").tobytes())

def score():
    rng = np.random.default_rng(227)
    for name, duration in [("collision", 4.1), ("accretion", 5.4), ("rebirth", 4.7), ("starfall", 3.8)]:
        t = np.arange(int(RATE * duration)) / RATE
        progress = t / duration
        def grain(rate):
            return np.interp(t, np.arange(int(duration * rate)+2)/rate, rng.normal(0, 1, int(duration * rate)+2))
        if name == "accretion":
            env = np.sin(np.pi*progress)**.8
            frequency = 47 + 143*progress**2
            phase = 2*np.pi*np.cumsum(frequency)/RATE
            signal = (.45*np.sin(phase)+.16*np.sin(phase*1.51)+.20*grain(410)*(1+np.cos(phase*.033))) * env
        elif name == "starfall":
            phase = 2*np.pi*(285*t+43*t*t)
            signal = (np.sin(phase)*.48+np.sin(phase*1.5)*.23+grain(1400)*.10)*np.sin(np.pi*progress)**1.8
        else:
            bright = name == "rebirth"
            phase = 2*np.pi*(36*t+3.9*(1-np.exp(-t*6)))
            signal = np.sin(phase)*np.exp(-t*1.8)+.72*grain(150)*np.exp(-t*2.4)+.30*grain(2800)*np.exp(-t*3)
            for hz,level in ((146.83,.28),(220,.21),(293.66,.16),(369.99,.13)):
                signal += level*np.sin(2*np.pi*hz*t)*np.exp(-t*(.74 if bright else 2.2))*(.9 if bright else .25)
            signal *= (1-np.exp(-90*t)) * np.minimum(1, (duration-t)*3)
        delay = int(RATE*.037)
        right = .81*signal + .19*np.pad(signal[:-delay], (delay,0))
        write_wave(name, np.column_stack([signal, right]))

# A recollection, a warning and an appeal. Commas keep their inflection within the take.
VERSES = [
    [("I remember two seas, each beneath a different sky.", .64, 91, .81),
     ("When their worlds touched,", .30, 101, .86),
     ("every bell in the dark rang once.", .44, 85, .76)],
    [("From their ashes rose a shore without a name.", .51, 95, .82),
     ("Beneath its roots the last fire is fading,", .40, 90, .77),
     ("and the hollow stars are listening.", .51, 83, .75)],
    [("You are the spark that crossed the silence.", .60, 95, .80),
     ("Find the ember shrine in the valley.", .44, 101, .83),
     ("Give its flame a reason to burn again.", .50, 86, .75)]]

def narration(models):
    from kokoro_onnx import Kokoro
    import parselmouth
    from parselmouth.praat import call
    import soundfile as sf
    from scipy.signal import butter, sosfilt, fftconvolve

    voice = Kokoro(str(models/"kokoro-v1.0.onnx"), str(models/"voices-v1.0.bin"))
    lengths=[]
    for i, verse in enumerate(VERSES):
        line=" ".join(words for words, *_ in verse)
        assert any(row.startswith(line+"\t") for row in (ROOT/"assets/ui/vi.tsv").read_text("utf8").splitlines())
        parts=[]
        for words, pause, pitch, speed in verse:
            raw,sr=voice.create(words,voice="bm_george",lang="en-gb",speed=speed)
            active=np.flatnonzero(np.abs(raw)>.006)
            if not len(active):raise ValueError("Empty spoken phrase")
            clip=raw[max(0,active[0]-int(.04*sr)):active[-1]+int(.10*sr)]
            dry=call(parselmouth.Sound(clip,sr),"Change gender",55,440,.972,pitch,1.05,1.).values[0].copy()
            edge=min(len(dry)//2,int(sr*.012))
            dry[:edge]*=np.linspace(0,1,edge);dry[-edge:]*=np.linspace(1,0,edge)
            parts.extend([dry,np.zeros(round(pause*sr))])
        dry=sosfilt(butter(2,54,btype="highpass",fs=sr,output="sos"),np.concatenate(parts))
        # Direct voice stays in the centre. The reflections arrive after the consonants,
        # with a darker, diffuse stereo tail like a voice carrying inside a stone hall.
        channels=[]
        for ear in range(2):
            rng=np.random.default_rng(941+ear)
            t=np.arange(round(.98*sr))/sr
            room=sosfilt(butter(2,2600,fs=sr,output="sos"),rng.normal(size=len(t)))
            room*=np.exp(-t*6.7)*np.clip((t-.065)*13,0,1)
            room*=.13/np.sqrt(np.sum(room**2))
            for delay,gain in ((.052,.091),(.087,.067),(.141,.046)):
                room[round((delay+ear*.007)*sr)]+=gain
            wet=fftconvolve(dry,room);wet[:len(dry)]+=dry
            channels.append(wet)
        stereo=np.column_stack(channels)
        gain=min(.89/max(.001,np.max(np.abs(stereo))),.106/max(.001,np.sqrt(np.mean(stereo**2))))
        sf.write(OUT/f"en_{i+1}.wav",stereo*gain,sr,subtype="PCM_16")
        lengths.append(len(stereo)/sr+.15)
        print(f"Keeper {i+1}: {len(stereo)/sr:.2f}s",flush=True)
    table=", ".join(f"{v:.4f}f" for v in lengths)
    (ROOT/"src/render/ReadingTimes.h").write_text("#pragma once\n#include <array>\nnamespace genesis {\ninline constexpr std::array<float,3> Readings={"+table+"};\n}\n","utf8")

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--effects",action="store_true")
    parser.add_argument("--models",type=Path)
    args=parser.parse_args()
    OUT.mkdir(exist_ok=True,parents=True)
    if args.effects:score()
    elif args.models:narration(args.models)
    else:parser.error("provide --models with Kokoro v1.0 weights and voices, or --effects")
