from pathlib import Path
import wave
import numpy as np

rate = 32000
out = Path(__file__).resolve().parents[2] / "assets/audio/weather"
out.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(120151)

def band(n, low, high):
    bins = np.fft.rfftfreq(n, 1 / rate)
    shape = np.minimum(1, bins / low) ** 2 / (1 + (bins / high) ** 4)
    spectrum = np.fft.rfft(rng.normal(size=n)) * shape
    signal = np.fft.irfft(spectrum, n)
    return signal / max(.001, signal.std())

def write(name, channels, peak):
    data = np.stack(channels, axis=1)
    pcm = np.int16(data * (32760 * peak / np.max(np.abs(data))))
    with wave.open(str(out / (name + ".wav")), "wb") as f:
        f.setparams((2, 2, rate, 0, "NONE", "not compressed"))
        f.writeframes(pcm.astype("<i2").tobytes())

for name, duration in [("rain", 10), ("gale", 14), ("vortex", 12)]:
    n = rate * duration
    t = np.arange(n) / rate
    channels = []
    for side in range(2):
        swell = .62 + .22*np.cos(2*np.pi*t/duration+.13*side) + .12*np.sin(6*np.pi*t/duration)
        if name == "rain":
            s = .24*band(n, 180, 1750) + (.26 + .09*swell)*band(n, 1800, 8400)
            for _ in range(650):
                size = rng.integers(130, 670)
                u = np.arange(size) / rate
                tap = rng.uniform(.25, 1.2)*np.exp(-u*rng.uniform(190, 460))*np.sin(2*np.pi*u*rng.uniform(1200, 4900))*(1-np.exp(-1800*u))
                indices = (rng.integers(n) + np.arange(size)) % n
                s[indices] += tap
        else:
            s = swell*(.55*band(n, 38, 290) + .22*band(n, 370, 1150))
            if name == "vortex":
                phase = 2*np.pi*96*t + 20*np.sin(4*np.pi*t/duration)
                s = s*(.68+.26*np.sin(phase/24)) + swell*(.24*np.cos(phase)+.09*np.sin(2*phase))
        channels.append(s)
    write(name, channels, .86)

for variant in (1, 2):
    n = (6 + variant)*rate
    t = np.arange(n)/rate
    rumble = np.zeros(n)
    for at, level in [(0, 1), (.09, .72), (.24, .43), (.61, .39), (1.13, .24), (1.87, .14)]:
        u = np.maximum(0, t-at)
        rumble += level*(1-np.exp(-u*50))*np.exp(-u*(.83+.12*variant))*band(n, 24, 175)
    crack = band(n, 180, 5200)*(1-np.exp(-t*420))*np.exp(-t*(9+variant))
    mono = np.tanh(.8*rumble + .65*crack)
    end = np.minimum(1,(n-1-np.arange(n))/(.5*rate))
    write("thunder_"+str(variant), [mono*end,(.76*mono+.24*np.roll(mono,round(.017*rate)))*end], .93)
