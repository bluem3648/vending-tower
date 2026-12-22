"""Make the sounds of L_Arena_Subway (Blender 5.3's Python: numpy + aud).

  blender --background --factory-startup --python Art/Source/Audio/build_subway_audio.py -- <5300_vvvf.ogg>

The one recording is listed in SFX_SOURCES.md (CC0); everything else is synthesised here. Writes Raw/<name>.wav.
"""
import os
import sys
import wave
import aud
import numpy as np

RAW = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Raw")
SR = 44100
rng = np.random.default_rng(5)


def shaped(seconds, curve):
    """Noise with the loudness curve(Hz) you ask for. It repeats without a click."""
    n = int(seconds * SR)
    f = np.fft.rfftfreq(n, 1 / SR)
    a = np.fft.irfft(curve(np.maximum(f, 1)) * np.exp(2j * np.pi * rng.random(len(f))), n)
    return a / np.abs(a).max()


def band(lo, hi, slope=2.0):
    return lambda f: 1 / (1 + (lo / f) ** (2 * slope)) / (1 + (f / hi) ** (2 * slope))


def ring(a, seconds, wet=0.35):
    """A big tiled hall."""
    n = int(seconds * SR)
    ir = rng.normal(size=n) * np.exp(-5.5 * np.arange(n) / n)
    ir = np.convolve(ir, np.ones(6) / 6, "same")
    m = len(a) + n
    out = np.fft.irfft(np.fft.rfft(a, m) * np.fft.rfft(ir, m), m)
    out *= np.abs(a).max() / np.abs(out).max()
    return np.concatenate([a, np.zeros(n)]) * (1 - wet) + out * wet


def save(name, a, peak):
    a = a / np.abs(a).max() * peak
    with wave.open(os.path.join(RAW, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((a * 32767).astype("<i2").tobytes())
    print("[VT]", name, round(len(a) / SR, 2), "s")


t = lambda s: np.arange(int(s * SR)) / SR

# station air: ventilation, mains hum, a train somewhere far away twice per loop
T = 24.0
x = t(T)
far = np.maximum(0, np.sin(2 * np.pi * x / 12 - 1.2)) ** 3
amb = shaped(T, band(90, 700, 1.2)) * 0.5 + shaped(T, band(25, 110)) * (0.35 + 0.9 * far)
amb += 0.05 * np.sin(2 * np.pi * 60 * x) + 0.035 * np.sin(2 * np.pi * 120 * x) + 0.012 * np.sin(2 * np.pi * 360 * x)
save("AMB_VT_Subway", amb, 0.4)

# train running past, looped: rumble, wheels over the joints, and the motor of a real train
T = 6.0
src = aud.Sound(os.path.abspath(sys.argv[sys.argv.index("--") + 1])).resample(SR, 2).rechannel(1).data()[:, 0]
loud = [np.sqrt(np.mean(src[i:i + SR] ** 2)) for i in range(0, len(src) - 7 * SR, SR)]
start = int(np.argmax(np.convolve(loud, np.ones(6), "valid"))) * SR      # the loudest six seconds
n, k = int(T * SR), int(0.5 * SR)
motor = src[start:start + n + k].copy()
f = np.linspace(0, 1, k)
motor[:k] = motor[:k] * np.sqrt(f) + motor[n:n + k] * np.sqrt(1 - f)
motor = motor[:n] / np.abs(motor[:n]).max()
run = shaped(T, band(35, 260, 1.5)) * 0.9 + shaped(T, band(900, 4200)) * 0.10 + motor * 0.5
for beat in np.arange(0, T, 0.6):
    for d, g in ((0.0, 1.0), (0.13, 0.75)):
        hit = np.exp(-t(0.12) * 45) * (rng.normal(size=len(t(0.12))) * 0.5 + np.sin(2 * np.pi * 95 * t(0.12)) + 0.4 * np.sin(2 * np.pi * 640 * t(0.12)))
        i = int((beat + d) * SR)
        idx = (i + np.arange(len(hit))) % n
        run[idx] += hit * g * 0.55
save("SFX_VT_Train_Run", np.tanh(run * 1.3), 0.9)

# platform chime, a little tune of our own, twice
notes = [(0.00, 784), (0.22, 988), (0.44, 1175), (0.66, 1568), (1.10, 1319), (1.32, 1175)]
bell = np.zeros(int(2.9 * SR))
for at, hz in notes:
    s = t(1.1)
    tone = sum(g * np.sin(2 * np.pi * hz * m * s) * np.exp(-s * d) for m, g, d in ((1, 1, 4), (2, 0.35, 7), (3, 0.12, 11), (4.2, 0.07, 16)))
    tone[:200] *= np.linspace(0, 1, 200)
    i = int(at * SR)
    bell[i:i + len(tone)] += tone[:len(bell) - i]
save("SFX_VT_Train_Warning", ring(bell, 1.2, 0.3), 0.7)

# horn: two notes with a rough edge
s = t(1.15)
horn = sum(np.tanh(3 * sum(np.sin(2 * np.pi * hz * m * s + 0.02 * np.sin(2 * np.pi * 7 * s)) / m for m in range(1, 7))) for hz in (311, 392, 466))
horn = (horn + 0.15 * rng.normal(size=len(s))) * np.minimum(1, s / 0.04) * np.minimum(1, (1.15 - s) / 0.12)
save("SFX_VT_Train_Horn", ring(horn, 1.0, 0.3), 0.8)
