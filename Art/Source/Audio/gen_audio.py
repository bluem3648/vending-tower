"""Generate the procedural combat and item SFX for Vending Tower.

Uses Python standard library only (no external packages or copyrighted samples).
Run from anywhere:
  python3 Art/Source/Audio/gen_audio.py
Outputs WAV files to Art/Source/Audio/Raw/.
The production Foley, ambience, and BGM WAVs are maintained separately.
"""
import math
import os
import random
import struct
import wave

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Raw")
SR = 44100
BGM_SR = 32000
TWO_PI = 2.0 * math.pi

AUTHORED_SFX = frozenset({
    "AnchorConfirm", "AnchorInvalid", "CountdownTick", "CraneDrop", "Draw",
    "Footstep", "GhostHover", "Grade_Good", "Grade_Miss", "Grade_Perfect",
    "Grade_Risky", "Jump", "Land", "Land_Can", "Land_GlassBottle",
    "Land_PetBottle", "Land_Snack", "Lose", "MatchFound", "PauseClose",
    "PauseOpen", "PhaseChange", "Swing_Kick", "Swing_Punch", "Swing_SpinKick",
    "UI_Click", "UI_Hover", "VendingDispense", "Win",
})


def clamp(x, lo=-1.0, hi=1.0):
    return lo if x < lo else (hi if x > hi else x)


def soft_clip(x, drive=1.25):
    return math.tanh(x * drive) / math.tanh(drive)


def normalize(samples, peak=0.88):
    m = max((abs(s) for s in samples), default=0.0)
    if m < 1e-6:
        return samples
    g = peak / m
    return [s * g for s in samples]


def normalize_stereo(left, right, peak=0.82):
    m = max(max((abs(s) for s in left), default=0.0), max((abs(s) for s in right), default=0.0))
    if m < 1e-6:
        return left, right
    g = peak / m
    return [s * g for s in left], [s * g for s in right]


def fade_ends(samples, fade_in_s=0.004, fade_out_s=0.015, sr=SR):
    n = len(samples)
    fi = min(n, int(fade_in_s * sr))
    fo = min(n, int(fade_out_s * sr))
    for i in range(fi):
        samples[i] *= i / max(1, fi)
    for i in range(fo):
        samples[n - 1 - i] *= i / max(1, fo)
    return samples


def loop_crossfade(samples, xfade_s=0.25, sr=SR):
    """Make a buffer loop seamlessly by overlapping tail into head."""
    k = min(len(samples) // 4, int(xfade_s * sr))
    if k <= 1:
        return samples
    body = samples[:-k]
    tail = samples[-k:]
    for i in range(k):
        a = i / k
        # Equal-power crossfade
        w_body = math.sin(a * math.pi * 0.5)
        w_tail = math.cos(a * math.pi * 0.5)
        body[i] = body[i] * w_body + tail[i] * w_tail
    return body


def write_wav_mono(name, samples, sr=SR, peak=0.88):
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name + ".wav")
    samples = normalize(samples, peak)
    data = struct.pack("<" + "h" * len(samples), *(int(clamp(s) * 32767.0) for s in samples))
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(data)
    return path


def write_wav_stereo(name, left, right, sr=BGM_SR, peak=0.80):
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name + ".wav")
    left, right = normalize_stereo(left, right, peak)
    inter = [0] * (len(left) * 2)
    for i in range(len(left)):
        inter[2 * i] = int(clamp(left[i]) * 32767.0)
        inter[2 * i + 1] = int(clamp(right[i]) * 32767.0)
    data = struct.pack("<" + "h" * len(inter), *inter)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(data)
    return path


def midi_hz(m):
    return 440.0 * (2.0 ** ((m - 69.0) / 12.0))


class Biquad:
    """Simple audio biquad filter (LPF / HPF / BPF)."""

    def __init__(self, mode, freq, q=1.0, sr=SR):
        self.set(mode, freq, q, sr)
        self.x1 = self.x2 = self.y1 = self.y2 = 0.0

    def set(self, mode, freq, q=1.0, sr=SR):
        freq = max(20.0, min(sr * 0.46, freq))
        w0 = TWO_PI * freq / sr
        cosw = math.cos(w0)
        alpha = math.sin(w0) / (2.0 * max(0.05, q))
        if mode == "lp":
            b0 = (1.0 - cosw) * 0.5
            b1 = 1.0 - cosw
            b2 = (1.0 - cosw) * 0.5
        elif mode == "hp":
            b0 = (1.0 + cosw) * 0.5
            b1 = -(1.0 + cosw)
            b2 = (1.0 + cosw) * 0.5
        else:  # bp
            b0 = alpha
            b1 = 0.0
            b2 = -alpha
        a0 = 1.0 + alpha
        self.b0 = b0 / a0
        self.b1 = b1 / a0
        self.b2 = b2 / a0
        self.a1 = (-2.0 * cosw) / a0
        self.a2 = (1.0 - alpha) / a0

    def proc(self, x):
        y = self.b0 * x + self.b1 * self.x1 + self.b2 * self.x2 - self.a1 * self.y1 - self.a2 * self.y2
        self.x2 = self.x1
        self.x1 = x
        self.y2 = self.y1
        self.y1 = y
        return y


def mix_into(buf, start_s, src, gain=1.0, sr=SR):
    idx = int(start_s * sr)
    n = len(buf)
    for i, v in enumerate(src):
        j = idx + i
        if 0 <= j < n:
            buf[j] += v * gain


def mix_into_loop(buf, start_s, src, gain=1.0, sr=BGM_SR):
    idx = int(round(start_s * sr))
    n = len(buf)
    for i, v in enumerate(src):
        buf[(idx + i) % n] += v * gain


def env_ad(t, attack, decay):
    if t < 0.0:
        return 0.0
    if t < attack:
        return t / max(1e-5, attack)
    return math.exp(-(t - attack) / max(1e-5, decay))


def tone_burst(dur, f0, f1=None, decay=0.1, attack=0.002, wave_fn="sin", gain=1.0, sr=SR):
    if f1 is None:
        f1 = f0
    n = int(dur * sr)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        u = i / max(1, n - 1)
        freq = f0 * ((f1 / f0) ** u) if (f0 > 0 and f1 > 0) else (f0 + (f1 - f0) * u)
        phase += TWO_PI * freq / sr
        if wave_fn == "sin":
            s = math.sin(phase)
        elif wave_fn == "tri":
            p = (phase / TWO_PI) % 1.0
            s = 4.0 * abs(p - 0.5) - 1.0
        elif wave_fn == "sq":
            s = 1.0 if math.sin(phase) >= 0.0 else -1.0
        elif wave_fn == "saw":
            p = (phase / TWO_PI) % 1.0
            s = 2.0 * p - 1.0
        else:
            s = math.sin(phase)
        out[i] = s * env_ad(t, attack, decay) * gain
    return out


def modal_ring(dur, modes, rng, noise_amt=0.0, noise_decay=0.008, noise_freq=2200.0, sr=SR):
    """Sum of inharmonic decaying sinusoids + optional impact transient."""
    n = int(dur * sr)
    out = [0.0] * n
    flt = Biquad("bp", noise_freq, 1.5, sr)
    for i in range(n):
        t = i / sr
        s = 0.0
        for freq, amp, dec in modes:
            s += amp * math.sin(TWO_PI * freq * t) * math.exp(-t / dec)
        if noise_amt > 0.0:
            s += flt.proc(rng.uniform(-1.0, 1.0)) * noise_amt * math.exp(-t / noise_decay)
        out[i] = s
    return out


def noise_whoosh(dur, f_start, f_end, q=1.4, peak_pos=0.35, rng=None, sr=SR):
    rng = rng or random.Random(1)
    n = int(dur * sr)
    out = [0.0] * n
    flt = Biquad("bp", f_start, q, sr)
    for i in range(n):
        u = i / max(1, n - 1)
        if i % 32 == 0:
            freq = f_start * ((f_end / f_start) ** u)
            flt.set("bp", freq, q, sr)
        if u < peak_pos:
            env = math.sin((u / max(1e-4, peak_pos)) * math.pi * 0.5)
        else:
            env = math.cos(((u - peak_pos) / max(1e-4, 1.0 - peak_pos)) * math.pi * 0.5)
        out[i] = flt.proc(rng.uniform(-1.0, 1.0)) * (env ** 1.2)
    return out


# ------------------------------------------------------------------ SFX builders

def make_impacts():
    """Render player impacts separately so other sound effects keep their RNG sequence."""
    rng = random.Random(73)
    made = []

    def render(name, buf, peak):
        fade_ends(buf, 0.0008, 0.018)
        samples = [soft_clip(x) for x in buf]
        if name != "Guard":
            # Tame the brittle edge introduced by saturation.
            rolloff = Biquad("lp", 1040, .7)
            samples = [rolloff.proc(x) for x in samples]
        made.append(write_wav_mono("SFX_VT_Impact_" + name, samples, SR, peak))

    def thud(duration, pitch, decay, seed):
        # Fast pressure drop, a noisy midrange slap and a short, muffled body.
        # The second partial keeps the punch audible on laptop speakers.
        noise = random.Random(seed)
        body = Biquad("bp", 235 * pitch, .72)
        slap = Biquad("bp", 620 * pitch, .8)
        edge = Biquad("lp", 2100 * pitch, .68)
        rumble_cut = Biquad("hp", 44, .7)
        out = []
        phase = 0.0
        for i in range(int(duration * SR)):
            t = i / SR
            phase += TWO_PI * pitch * (83 + 146 * math.exp(-t / .013)) / SR
            sample = noise.uniform(-1, 1)
            bass = math.sin(phase) + .38 * math.sin(2.03 * phase + .35)
            pressure = (1.32 * bass + 5.0 * body.proc(sample)) * env_ad(t, .003, decay)
            strike = 3.8 * slap.proc(sample) * env_ad(t, .0015, .021)
            out.append(rumble_cut.proc(edge.proc(pressure + strike)))
        return out

    render("Light", thud(.215, 1.12, .049, 13), .95)
    render("Kick", thud(.35, .97, .069, 17), .96)
    heavy = thud(.46, .88, .083, 29)
    # Only the finisher has a quiet, delayed vending-machine rattle.
    for delay, freq in [(.135, 1410), (.21, 1780), (.29, 1530)]:
        mix_into(heavy, delay, modal_ring(.105, [(freq, .055, .021)], rng))
    render("Heavy", heavy, .97)

    guard = modal_ring(.145, [(1050, .5, .036), (1820, .43, .04), (2940, .25, .027),
                               (4420, .16, .018)], rng, .85, .005, 4200)
    mix_into(guard, 0, tone_burst(.08, 490, 260, .017, .001), .46)
    render("Guard", guard, .76)
    return made


def tower_strike(kind, resonance, heavy):
    """Layer a short contact, the container resonance and material-specific aftersounds."""
    rng = random.Random(900 + int(heavy))
    out = [0.0] * int(SR * (.46 if heavy else .32))
    pitch = .84 if heavy else 1.
    mix_into(out, 0, resonance, .48 if heavy else .58)
    mix_into(out, 0, tone_burst(.24, 192 * pitch, 61, .064 if heavy else .038, .001),
             .94 if heavy else .64)

    def crack(at, freq, level, decay):
        filt = Biquad("bp", freq * pitch, .95)
        burst = [filt.proc(rng.uniform(-1, 1)) * env_ad(i / SR, .0006, decay)
                 for i in range(int(5 * decay * SR))]
        mix_into(out, at, burst, level)

    crack(0, 810, 2.2, .013)
    if kind == "Can":
        # A dent, then the rim rattles against the shell.
        for t, f, amp in [(0, 415, .71), (.039, 695, .42), (.096, 1030, .2)]:
            mix_into(out, t, modal_ring(.23, [(f*pitch, amp, .049), (f*2.61, amp*.45, .032)],
                                        rng, amp, .006, 2950))
        if heavy:
            crack(.061, 1780, 1.6, .026)
    elif kind == "Snack":
        # Foil rustle interspersed with short, irregular dry crunches.
        for i in range(17 if heavy else 11):
            t = i * .014 + rng.uniform(0, .009)
            crack(t, rng.uniform(1800, 5800), rng.uniform(.5, 1.7) * (1 - t*2), .005)
            crack(t, rng.uniform(480, 1200), .9, .008)
    elif kind == "PetBottle":
        # A hollow snap followed by the wall springing back up in pitch.
        for t, f, g in [(0, 490, .78), (.063, 342, .67), (.118, 620, .36)]:
            mix_into(out, t, tone_burst(.085, f*pitch, f*.48, .015, .0008, "tri", g))
            crack(t, 1360, g*2, .009)
        mix_into(out, .115, tone_burst(.12, 210, 535, .035, .002, "sin", .28))
    else:
        # Intact glass sustains two inharmonic partials. Shattering is reserved for breakage.
        mix_into(out, 0, modal_ring(len(out)/SR, [(1120*pitch, .52, .115),
                 (2545*pitch, .31, .085), (3760*pitch, .11, .052)], rng))
        mix_into(out, .046, tone_burst(.24, 1630*pitch, decay=.064, gain=.21))
    return out


def make_sfx():
    rng = random.Random(20261221)
    made = []

    def save(name, buf, peak=0.88, fade=True):
        if name.removeprefix("SFX_VT_") in AUTHORED_SFX:
            return
        if fade:
            fade_ends(buf, 0.002, 0.012)
        made.append(write_wav_mono(name, [soft_clip(x, 1.15) for x in buf], SR, peak))

    # 1. Phase Change (bright whistle + game-show chime)
    buf = [0.0] * int(0.62 * SR)
    w = tone_burst(0.28, 2200, 2900, 0.16, 0.01, "sin", 0.38)
    for i in range(len(w)):
        t = i / SR
        w[i] *= 0.8 + 0.2 * math.sin(TWO_PI * 38.0 * t)  # pea whistle trill
    mix_into(buf, 0.0, w, 1.0)
    mix_into(buf, 0.14, tone_burst(0.45, midi_hz(72), decay=0.22, wave_fn="tri", gain=0.45))
    mix_into(buf, 0.19, tone_burst(0.42, midi_hz(76), decay=0.22, wave_fn="sin", gain=0.40))
    mix_into(buf, 0.24, tone_burst(0.38, midi_hz(79), decay=0.25, wave_fn="sin", gain=0.48))
    mix_into(buf, 0.24, tone_burst(0.35, midi_hz(91), decay=0.14, wave_fn="sin", gain=0.18))
    save("SFX_VT_PhaseChange", buf, 0.86)

    # 2. Countdown Tick (crisp woodblock / arcade clock)
    buf = modal_ring(0.11, [(980, 0.9, 0.022), (1860, 0.45, 0.014), (2740, 0.2, 0.008)], rng, 0.28, 0.005, 1600)
    save("SFX_VT_CountdownTick", buf, 0.82)

    # 3. Match Found (cheerful arcade double chime)
    buf = [0.0] * int(0.55 * SR)
    for t0, note, g in [(0.0, 76, 0.55), (0.09, 79, 0.55), (0.18, 84, 0.7), (0.18, 91, 0.28)]:
        mix_into(buf, t0, tone_burst(0.35, midi_hz(note), decay=0.19, wave_fn="sin", gain=g))
        mix_into(buf, t0, tone_burst(0.20, midi_hz(note + 12), decay=0.09, wave_fn="tri", gain=g * 0.25))
    save("SFX_VT_MatchFound", buf, 0.84)

    # 4. Anchor Confirm (solid placement thud + bright latch lock)
    buf = [0.0] * int(0.32 * SR)
    mix_into(buf, 0.0, tone_burst(0.18, 175, 58, 0.055, 0.002, "sin", 0.95))
    mix_into(buf, 0.04, modal_ring(0.24, [(640, 0.4, 0.06), (1280, 0.35, 0.07), (1920, 0.22, 0.05)], rng, 0.25, 0.006, 2000), 0.75)
    mix_into(buf, 0.07, tone_burst(0.22, midi_hz(79), decay=0.10, wave_fn="sin", gain=0.45))
    save("SFX_VT_AnchorConfirm", buf, 0.86)

    # 5. Anchor Invalid (muted low double-boop)
    buf = [0.0] * int(0.26 * SR)
    mix_into(buf, 0.0, tone_burst(0.10, 210, 170, 0.06, 0.003, "tri", 0.7))
    mix_into(buf, 0.11, tone_burst(0.13, 165, 130, 0.07, 0.003, "tri", 0.75))
    save("SFX_VT_AnchorInvalid", buf, 0.78)

    # 6. Ghost Hover Loop (seamless airy shimmering hum, 2.0s)
    dur = 2.0
    n = int(dur * SR)
    buf = [0.0] * n
    flt = Biquad("bp", 420, 2.2, SR)
    for i in range(n):
        t = i / SR
        mod = 0.7 + 0.3 * math.sin(TWO_PI * 1.0 * t)
        hum = (
            0.35 * math.sin(TWO_PI * 130.0 * t + 0.4 * math.sin(TWO_PI * 2.0 * t))
            + 0.20 * math.sin(TWO_PI * 195.0 * t)
            + 0.08 * math.sin(TWO_PI * 390.0 * t + 0.5 * math.sin(TWO_PI * 1.5 * t))
        ) * mod
        air = flt.proc(rng.uniform(-1.0, 1.0)) * 0.22 * (0.65 + 0.35 * math.sin(TWO_PI * 0.5 * t))
        buf[i] = hum + air
    buf = loop_crossfade(buf, 0.25, SR)
    save("SFX_VT_GhostHover", buf, 0.52, fade=False)

    # 7. Vending Dispense (motor whir -> solenoid clunk -> can tumble & rattle!)
    buf = [0.0] * int(0.75 * SR)
    # motor whir
    whir_n = int(0.20 * SR)
    for i in range(whir_n):
        t = i / SR
        u = i / max(1, whir_n - 1)
        f = 120.0 + 95.0 * math.sin(u * math.pi)
        env = math.sin(u * math.pi) ** 0.7
        s = (math.sin(TWO_PI * f * t) * 0.6 + math.sin(TWO_PI * f * 2.0 * t) * 0.3) * env
        buf[i] += s * 0.35
    # solenoid release clunk
    mix_into(buf, 0.16, tone_burst(0.11, 220, 62, 0.03, 0.002, "sin", 0.9))
    mix_into(buf, 0.16, modal_ring(0.14, [(480, 0.45, 0.025), (930, 0.3, 0.02)], rng, 0.65, 0.008, 1200), 0.7)
    # can hits chute twice + settles
    mix_into(buf, 0.30, modal_ring(0.25, [(620, 0.65, 0.055), (1410, 0.45, 0.045), (2350, 0.30, 0.035)], rng, 0.45, 0.006, 2600), 0.85)
    mix_into(buf, 0.44, modal_ring(0.22, [(670, 0.55, 0.045), (1530, 0.38, 0.035), (2610, 0.22, 0.028)], rng, 0.35, 0.005, 3000), 0.62)
    mix_into(buf, 0.56, modal_ring(0.16, [(700, 0.35, 0.03), (1680, 0.2, 0.022)], rng, 0.20, 0.004, 3100), 0.38)
    save("SFX_VT_VendingDispense", buf, 0.88)

    # 8. Crane Drop (hook click + descending swoosh)
    buf = [0.0] * int(0.36 * SR)
    mix_into(buf, 0.0, modal_ring(0.10, [(1450, 0.6, 0.015), (2890, 0.4, 0.012)], rng, 0.4, 0.004, 3200), 0.75)
    mix_into(buf, 0.03, noise_whoosh(0.28, 2200, 420, 1.3, 0.28, rng), 0.85)
    mix_into(buf, 0.02, tone_burst(0.24, 520, 180, 0.14, 0.004, "sin", 0.25))
    save("SFX_VT_CraneDrop", buf, 0.84)

    # 9-12. Item Land SFX (Can, Snack, PetBottle, GlassBottle)
    buf = modal_ring(0.30, [(580, 0.65, 0.06), (1320, 0.55, 0.055), (2420, 0.38, 0.04), (3680, 0.18, 0.025)], rng, 0.45, 0.006, 2200)
    mix_into(buf, 0.0, tone_burst(0.10, 210, 95, 0.03, 0.002, "sin", 0.55))
    save("SFX_VT_Land_Can", buf, 0.86)

    buf = [0.0] * int(0.28 * SR)
    mix_into(buf, 0.0, tone_burst(0.14, 150, 62, 0.045, 0.004, "sin", 0.7))
    flt = Biquad("hp", 2800, 1.1, SR)
    crinkle = [flt.proc(rng.uniform(-1.0, 1.0)) * env_ad(i / SR, 0.003, 0.055) * (0.4 + 0.6 * abs(math.sin(TWO_PI * 26.0 * i / SR))) for i in range(int(0.20 * SR))]
    mix_into(buf, 0.0, crinkle, 0.75)
    save("SFX_VT_Land_Snack", buf, 0.84)

    buf = [0.0] * int(0.30 * SR)
    mix_into(buf, 0.0, tone_burst(0.20, 290, 130, 0.06, 0.002, "sin", 0.82))
    mix_into(buf, 0.0, modal_ring(0.22, [(440, 0.45, 0.055), (760, 0.32, 0.04), (1190, 0.18, 0.025)], rng, 0.30, 0.006, 1300), 0.75)
    mix_into(buf, 0.09, tone_burst(0.10, 340, 210, 0.03, 0.002, "sin", 0.30))
    save("SFX_VT_Land_PetBottle", buf, 0.84)

    buf = modal_ring(0.34, [(1680, 0.55, 0.085), (2790, 0.48, 0.075), (4120, 0.35, 0.06), (5680, 0.22, 0.045)], rng, 0.28, 0.004, 4200)
    mix_into(buf, 0.045, modal_ring(0.20, [(1920, 0.3, 0.06), (3240, 0.25, 0.05)], rng, 0.15, 0.003, 4600), 0.5)
    save("SFX_VT_Land_GlassBottle", buf, 0.85)

    # 13. Grade Perfect ("딱!" sparkling chime)
    buf = [0.0] * int(0.65 * SR)
    for t0, m, g, dec in [(0.0, 72, 0.45, 0.24), (0.045, 76, 0.48, 0.26), (0.09, 79, 0.55, 0.30), (0.135, 84, 0.65, 0.38), (0.135, 96, 0.28, 0.25)]:
        mix_into(buf, t0, tone_burst(0.50, midi_hz(m), decay=dec, wave_fn="sin", gain=g))
        mix_into(buf, t0, tone_burst(0.25, midi_hz(m + 12), decay=dec * 0.45, wave_fn="tri", gain=g * 0.22))
    save("SFX_VT_Grade_Perfect", buf, 0.88)

    # 14. Grade Good
    buf = [0.0] * int(0.34 * SR)
    mix_into(buf, 0.0, tone_burst(0.22, midi_hz(69), decay=0.11, wave_fn="sin", gain=0.6))
    mix_into(buf, 0.07, tone_burst(0.26, midi_hz(74), decay=0.15, wave_fn="sin", gain=0.65))
    save("SFX_VT_Grade_Good", buf, 0.82)

    # 15. Grade Risky (wobbly downward warning)
    buf = [0.0] * int(0.40 * SR)
    n = len(buf)
    for i in range(n):
        t = i / SR
        u = i / n
        f = 420.0 - 110.0 * u + 22.0 * math.sin(TWO_PI * 16.0 * t)
        buf[i] = math.sin(TWO_PI * f * t) * env_ad(t, 0.008, 0.20) * 0.65
        buf[i] += 0.25 * math.sin(TWO_PI * f * 1.5 * t) * env_ad(t, 0.01, 0.14)
    save("SFX_VT_Grade_Risky", buf, 0.80)

    # 16. Grade Miss (comedic slide whistle / buzzer + clatter)
    buf = [0.0] * int(0.66 * SR)
    mix_into(buf, 0.0, tone_burst(0.38, 620, 145, 0.28, 0.005, "saw", 0.35))
    mix_into(buf, 0.0, tone_burst(0.38, 310, 72, 0.30, 0.005, "tri", 0.50))
    mix_into(buf, 0.24, modal_ring(0.28, [(540, 0.5, 0.055), (1240, 0.38, 0.045), (2180, 0.22, 0.03)], rng, 0.35, 0.006, 2000), 0.70)
    mix_into(buf, 0.40, modal_ring(0.22, [(610, 0.35, 0.04), (1390, 0.25, 0.03)], rng, 0.25, 0.005, 2200), 0.48)
    save("SFX_VT_Grade_Miss", buf, 0.86)

    # 17. Jump (springy hop)
    buf = [0.0] * int(0.26 * SR)
    mix_into(buf, 0.0, tone_burst(0.22, 165, 420, 0.12, 0.006, "sin", 0.65))
    mix_into(buf, 0.0, noise_whoosh(0.20, 450, 1800, 1.4, 0.35, rng), 0.45)
    save("SFX_VT_Jump", buf, 0.80)

    # 18. Land (heavy vending machine thump + internal can rattle)
    buf = [0.0] * int(0.36 * SR)
    mix_into(buf, 0.0, tone_burst(0.22, 135, 42, 0.075, 0.002, "sin", 1.0))
    mix_into(buf, 0.0, modal_ring(0.26, [(240, 0.45, 0.045), (520, 0.25, 0.035), (1120, 0.18, 0.03)], rng, 0.55, 0.012, 950), 0.8)
    mix_into(buf, 0.06, modal_ring(0.18, [(1580, 0.25, 0.035), (2740, 0.16, 0.025)], rng, 0.15, 0.004, 3000), 0.45)
    save("SFX_VT_Land", buf, 0.88)

    # 19. Footstep (clunky vending footstep + tiny metallic tap)
    buf = [0.0] * int(0.14 * SR)
    mix_into(buf, 0.0, tone_burst(0.09, 150, 58, 0.025, 0.002, "sin", 0.8))
    mix_into(buf, 0.0, modal_ring(0.11, [(420, 0.28, 0.018), (1180, 0.16, 0.012)], rng, 0.45, 0.007, 1300), 0.7)
    save("SFX_VT_Footstep", buf, 0.75)

    # 20. Swing Punch (crisp fast jab whoosh)
    buf = noise_whoosh(0.19, 680, 2600, 1.3, 0.30, rng)
    mix_into(buf, 0.02, tone_burst(0.10, 260, 140, 0.04, 0.004, "sin", 0.18))
    save("SFX_VT_Swing_Punch", buf, 0.82)

    # 21. Swing Kick (heavier whoosh)
    buf = noise_whoosh(0.28, 360, 1550, 1.2, 0.36, rng)
    mix_into(buf, 0.02, tone_burst(0.18, 220, 95, 0.07, 0.006, "sin", 0.26))
    save("SFX_VT_Swing_Kick", buf, 0.84)

    # 22. Swing SpinKick (double sweeping big whoosh)
    buf = [0.0] * int(0.40 * SR)
    mix_into(buf, 0.0, noise_whoosh(0.24, 420, 1900, 1.3, 0.45, rng), 0.75)
    mix_into(buf, 0.13, noise_whoosh(0.26, 2000, 480, 1.2, 0.35, rng), 0.90)
    mix_into(buf, 0.08, tone_burst(0.24, 240, 90, 0.10, 0.01, "sin", 0.28))
    save("SFX_VT_Swing_SpinKick", buf, 0.86)

    # 23. Hit Character (punchy slap + resonant vending sheet-metal clang + coin/can rattle!)
    buf = [0.0] * int(0.46 * SR)
    mix_into(buf, 0.0, tone_burst(0.18, 210, 52, 0.055, 0.001, "sin", 1.0))
    mix_into(buf, 0.0, modal_ring(0.40, [(340, 0.65, 0.095), (695, 0.55, 0.085), (1140, 0.45, 0.075), (1890, 0.35, 0.06), (2940, 0.22, 0.045)], rng, 0.85, 0.010, 1900), 0.95)
    # coin/can rattle inside vending body
    for t0, fbase in [(0.08, 2400), (0.14, 2850), (0.21, 3200), (0.28, 2650)]:
        mix_into(buf, t0, modal_ring(0.12, [(fbase, 0.28, 0.028), (fbase * 1.41, 0.20, 0.022)], rng), 0.45)
    save("SFX_VT_Hit_Character", buf, 0.90)

    def save_tower(kind, resonance):
        for heavy in (False, True):
            name = ("SFX_VT_Heavy_Tower_" if heavy else "SFX_VT_Hit_Tower_") + kind
            save(name, tower_strike(kind, resonance, heavy), .96 if heavy else .9)

    # 24-27. Hit Tower Item (Can, Snack, PetBottle, GlassBottle)
    buf = modal_ring(0.24, [(520, 0.7, 0.05), (1260, 0.58, 0.045), (2290, 0.36, 0.032)], rng, 0.75, 0.008, 2400)
    mix_into(buf, 0.0, tone_burst(0.11, 200, 75, 0.03, 0.001, "sin", 0.7))
    save_tower("Can", buf)

    buf = [0.0] * int(0.22 * SR)
    mix_into(buf, 0.0, tone_burst(0.13, 175, 65, 0.04, 0.002, "sin", 0.85))
    flt = Biquad("bp", 3100, 1.0, SR)
    mix_into(buf, 0.0, [flt.proc(rng.uniform(-1.0, 1.0)) * env_ad(i / SR, 0.002, 0.05) for i in range(int(0.18 * SR))], 0.85)
    save_tower("Snack", buf)

    buf = [0.0] * int(0.24 * SR)
    mix_into(buf, 0.0, tone_burst(0.16, 320, 120, 0.05, 0.001, "sin", 0.85))
    mix_into(buf, 0.0, modal_ring(0.18, [(480, 0.5, 0.045), (890, 0.32, 0.03)], rng, 0.55, 0.007, 1500), 0.8)
    save_tower("PetBottle", buf)

    buf = modal_ring(0.26, [(1750, 0.62, 0.065), (2980, 0.52, 0.058), (4410, 0.38, 0.045)], rng, 0.55, 0.006, 3900)
    mix_into(buf, 0.0, tone_burst(0.08, 320, 150, 0.025, 0.001, "sin", 0.45))
    save_tower("GlassBottle", buf)

    # 28-31. Break Item (Can, Snack, PetBottle, GlassBottle)
    buf = [0.0] * int(0.50 * SR)
    mix_into(buf, 0.0, tone_burst(0.14, 180, 50, 0.04, 0.001, "sin", 0.9))
    flt = Biquad("bp", 2600, 0.9, SR)
    crunch = [flt.proc(rng.uniform(-1.0, 1.0)) * env_ad(i / SR, 0.002, 0.14) * (0.5 + 0.5 * math.sin(TWO_PI * 38.0 * i / SR)) for i in range(int(0.32 * SR))]
    mix_into(buf, 0.0, crunch, 0.9)
    for t0, f in [(0.02, 740), (0.09, 1380), (0.18, 860), (0.29, 1560)]:
        mix_into(buf, t0, modal_ring(0.18, [(f, 0.45, 0.04), (f * 1.9, 0.32, 0.032)], rng), 0.72)
    save("SFX_VT_Break_Can", buf, 0.90)

    buf = [0.0] * int(0.45 * SR)
    # bag pop burst + fluttering crinkles
    flt = Biquad("hp", 900, 0.9, SR)
    mix_into(buf, 0.0, [flt.proc(rng.uniform(-1.0, 1.0)) * env_ad(i / SR, 0.001, 0.032) for i in range(int(0.14 * SR))], 1.1)
    mix_into(buf, 0.0, tone_burst(0.12, 220, 65, 0.03, 0.001, "sin", 0.85))
    flt2 = Biquad("hp", 3200, 1.2, SR)
    for k in range(8):
        t0 = 0.03 + k * 0.042 + rng.uniform(-0.008, 0.008)
        cr = [flt2.proc(rng.uniform(-1.0, 1.0)) * env_ad(i / SR, 0.002, 0.025) for i in range(int(0.08 * SR))]
        mix_into(buf, t0, cr, 0.65 * (1.0 - k * 0.08))
    save("SFX_VT_Break_Snack", buf, 0.88)

    buf = [0.0] * int(0.42 * SR)
    mix_into(buf, 0.0, tone_burst(0.16, 480, 115, 0.055, 0.001, "sin", 0.95))
    mix_into(buf, 0.0, noise_whoosh(0.16, 2800, 600, 1.0, 0.15, rng), 0.9)
    for t0, f in [(0.05, 580), (0.13, 410), (0.22, 690)]:
        mix_into(buf, t0, tone_burst(0.09, f, f * 0.65, 0.03, 0.002, "tri", 0.45))
    save("SFX_VT_Break_PetBottle", buf, 0.88)

    buf = [0.0] * int(0.70 * SR)
    # dramatic glass shatter cascade!
    flt = Biquad("hp", 2600, 0.8, SR)
    mix_into(buf, 0.0, [flt.proc(rng.uniform(-1.0, 1.0)) * env_ad(i / SR, 0.001, 0.06) for i in range(int(0.22 * SR))], 0.95)
    for k in range(18):
        t0 = 0.005 + (k ** 1.35) * 0.012 + rng.uniform(0.0, 0.015)
        f1 = rng.uniform(2200.0, 6800.0)
        f2 = f1 * rng.uniform(1.32, 1.88)
        dec = rng.uniform(0.03, 0.11)
        g = rng.uniform(0.18, 0.42) * (1.0 - min(0.65, k * 0.032))
        mix_into(buf, t0, modal_ring(0.26, [(f1, g, dec), (f2, g * 0.7, dec * 0.8)], rng), 1.0)
    save("SFX_VT_Break_GlassBottle", buf, 0.90)

    # 32. Win Fanfare (bright comedic brass/synth victory fanfare)
    buf = [0.0] * int(2.25 * SR)
    win_notes = [
        (0.00, 60, 0.14, 0.42), (0.00, 64, 0.14, 0.30),
        (0.15, 64, 0.14, 0.42), (0.15, 67, 0.14, 0.30),
        (0.30, 67, 0.14, 0.45), (0.30, 72, 0.14, 0.34),
        (0.45, 72, 0.40, 0.55), (0.45, 67, 0.40, 0.36), (0.45, 64, 0.40, 0.32), (0.45, 48, 0.40, 0.40),
        (0.76, 76, 0.14, 0.48),
        (0.91, 79, 0.95, 0.56), (0.91, 76, 0.95, 0.38), (0.91, 72, 0.95, 0.42), (0.91, 60, 0.95, 0.40), (0.91, 48, 0.95, 0.44),
        # sparkle tail
        (1.05, 84, 0.45, 0.24), (1.18, 88, 0.45, 0.20), (1.32, 91, 0.55, 0.18),
    ]
    for t0, m, dur_n, g in win_notes:
        hz = midi_hz(m)
        flt = Biquad("lp", min(4800, hz * 5.0), 0.9, SR)
        raw = tone_burst(dur_n + 0.18, hz, decay=max(0.12, dur_n * 0.72), attack=0.012, wave_fn="saw", gain=g)
        filt = [flt.proc(x) for x in raw]
        mix_into(buf, t0, filt, 0.72)
        mix_into(buf, t0, tone_burst(dur_n + 0.18, hz, decay=max(0.14, dur_n * 0.8), attack=0.01, wave_fn="tri", gain=g * 0.5), 0.55)
    save("SFX_VT_Win", buf, 0.88)

    # 33. Lose Jingle (comedic descending wah-wah trombone)
    buf = [0.0] * int(1.85 * SR)
    wah = [(0.00, 62, 62, 0.34), (0.36, 61, 61, 0.34), (0.72, 60, 60, 0.34), (1.08, 59, 55, 0.72)]
    for idx_w, (t0, m0, m1, dur_n) in enumerate(wah):
        n_w = int(dur_n * SR)
        s_w = [0.0] * n_w
        f0, f1 = midi_hz(m0), midi_hz(m1)
        flt = Biquad("lp", 900, 1.8, SR)
        ph = 0.0
        for i in range(n_w):
            t = i / SR
            u = i / max(1, n_w - 1)
            f = f0 * ((f1 / f0) ** u)
            if idx_w == 3:
                f += 5.5 * math.sin(TWO_PI * 6.0 * t)
            ph += TWO_PI * f / SR
            p = (ph / TWO_PI) % 1.0
            raw = 2.0 * p - 1.0
            if i % 32 == 0:
                flt.set("lp", 520 + 880 * math.sin(u * math.pi), 1.6, SR)
            env = math.sin(min(1.0, u / 0.12) * math.pi * 0.5) * math.exp(-max(0.0, t - dur_n * 0.35) / (dur_n * 0.55))
            s_w[i] = flt.proc(raw) * env * 0.85
        mix_into(buf, t0, s_w, 1.0)
    save("SFX_VT_Lose", buf, 0.84)

    # 34. Draw Jingle (playful neutral tie chord)
    buf = [0.0] * int(1.25 * SR)
    for t0, m, g in [(0.0, 64, 0.45), (0.14, 67, 0.45), (0.28, 65, 0.5), (0.45, 64, 0.5), (0.45, 67, 0.38), (0.45, 71, 0.36)]:
        mix_into(buf, t0, tone_burst(0.65, midi_hz(m), decay=0.35, attack=0.01, wave_fn="tri", gain=g))
        mix_into(buf, t0, tone_burst(0.55, midi_hz(m), decay=0.25, attack=0.01, wave_fn="sin", gain=g * 0.5))
    save("SFX_VT_Draw", buf, 0.80)

    # 35. UI Click (snappy vending button press)
    buf = [0.0] * int(0.11 * SR)
    mix_into(buf, 0.0, modal_ring(0.08, [(1250, 0.5, 0.012), (2550, 0.35, 0.010)], rng, 0.45, 0.004, 2900), 0.7)
    mix_into(buf, 0.01, tone_burst(0.08, midi_hz(79), decay=0.032, wave_fn="sin", gain=0.55))
    save("SFX_VT_UI_Click", buf, 0.78)

    # 36. UI Hover (tiny soft blip)
    buf = tone_burst(0.055, midi_hz(84), midi_hz(88), 0.018, 0.003, "sin", 0.55)
    save("SFX_VT_UI_Hover", buf, 0.55)

    # 37. Pause Open
    buf = [0.0] * int(0.18 * SR)
    mix_into(buf, 0.0, tone_burst(0.14, midi_hz(67), midi_hz(79), 0.07, 0.004, "sin", 0.6))
    mix_into(buf, 0.04, tone_burst(0.12, midi_hz(84), decay=0.06, wave_fn="tri", gain=0.3))
    save("SFX_VT_PauseOpen", buf, 0.76)

    # 38. Pause Close
    buf = [0.0] * int(0.16 * SR)
    mix_into(buf, 0.0, tone_burst(0.13, midi_hz(79), midi_hz(64), 0.06, 0.004, "sin", 0.58))
    save("SFX_VT_PauseClose", buf, 0.74)

    made.extend(make_impacts())
    return made


# ------------------------------------------------------------------ AMB & BGM

def make_ambience():
    rng = random.Random(9001)
    dur = 10.0
    n = int(dur * SR)
    buf = [0.0] * n
    lp = Biquad("lp", 340, 0.7, SR)
    bp = Biquad("bp", 720, 1.2, SR)
    # Soft breeze + faint urban rooftop hum
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        breeze = 0.55 + 0.45 * math.sin(TWO_PI * 0.2 * t)
        buf[i] = lp.proc(w) * 0.65 * breeze + bp.proc(w) * 0.14 * (0.6 + 0.4 * math.sin(TWO_PI * 0.3 * t + 1.2))
        buf[i] += 0.03 * math.sin(TWO_PI * 100.0 * t)
    buf = loop_crossfade(buf, 0.8, SR)
    return [write_wav_mono("AMB_VT_Arena", buf, SR, 0.35)]


def synth_pluck(dur, hz, gain=0.3, sr=BGM_SR):
    n = int(dur * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        env = math.exp(-t / max(0.04, dur * 0.42)) * min(1.0, t / 0.004)
        out[i] = (
            0.65 * math.sin(TWO_PI * hz * t)
            + 0.25 * math.sin(TWO_PI * hz * 2.0 * t) * math.exp(-t / 0.08)
            + 0.10 * math.sin(TWO_PI * hz * 3.0 * t) * math.exp(-t / 0.05)
        ) * env * gain
    return out


def synth_bass(dur, hz, gain=0.35, sr=BGM_SR):
    n = int(dur * sr)
    out = [0.0] * n
    flt = Biquad("lp", min(1100, hz * 5.0), 0.9, sr)
    ph = 0.0
    for i in range(n):
        t = i / sr
        ph += TWO_PI * hz / sr
        p = (ph / TWO_PI) % 1.0
        raw = 0.65 * (2.0 * p - 1.0) + 0.35 * math.sin(ph)
        env = math.exp(-t / max(0.06, dur * 0.65)) * min(1.0, t / 0.004)
        out[i] = flt.proc(raw) * env * gain
    return out


def synth_chip(dur, hz, duty=0.5, gain=0.22, sr=BGM_SR):
    n = int(dur * sr)
    out = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / sr
        ph += TWO_PI * hz / sr
        p = (ph / TWO_PI) % 1.0
        s = 1.0 if p < duty else -1.0
        env = math.exp(-t / max(0.05, dur * 0.68)) * min(1.0, t / 0.004)
        out[i] = s * env * gain
    return out


def synth_kick(gain=0.45, sr=BGM_SR):
    return tone_burst(0.16, 145, 42, 0.055, 0.002, "sin", gain, sr)


def synth_snare(rng, gain=0.28, sr=BGM_SR):
    n = int(0.13 * sr)
    flt = Biquad("hp", 1100, 0.8, sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        out[i] = (flt.proc(rng.uniform(-1.0, 1.0)) * 0.72 * math.exp(-t / 0.04) + 0.35 * math.sin(TWO_PI * 195 * t) * math.exp(-t / 0.025)) * gain
    return out


def synth_hat(rng, gain=0.12, sr=BGM_SR):
    n = int(0.055 * sr)
    flt = Biquad("hp", 5200, 0.9, sr)
    return [flt.proc(rng.uniform(-1.0, 1.0)) * math.exp(-(i / sr) / 0.014) * gain for i in range(n)]


def make_bgm():
    rng = random.Random(4242)
    made = []

    # 1. BGM_VT_Menu — 8 bars @ 120 BPM (16.0s), cheerful quirky arcade pop in C major
    bpm = 120.0
    beat = 60.0 / bpm
    total = beat * 32
    n = int(round(total * BGM_SR))
    L, R = [0.0] * n, [0.0] * n
    chords = [
        (48, [60, 64, 67]), (48, [60, 64, 67]),
        (55, [59, 62, 67]), (55, [59, 62, 67]),
        (57, [60, 64, 69]), (57, [60, 64, 69]),
        (53, [60, 65, 69]), (55, [59, 62, 67]),
    ]
    melody = [
        (0.0, 76, 0.5), (0.5, 79, 0.5), (1.0, 84, 1.0), (2.0, 83, 0.5), (2.5, 79, 0.5), (3.0, 76, 1.0),
        (4.0, 74, 0.5), (4.5, 79, 0.5), (5.0, 83, 1.0), (6.0, 81, 0.5), (6.5, 79, 0.5), (7.0, 74, 1.0),
        (8.0, 76, 0.5), (8.5, 81, 0.5), (9.0, 84, 0.5), (9.5, 83, 0.5), (10.0, 81, 1.0), (11.0, 76, 1.0),
        (12.0, 77, 0.5), (12.5, 81, 0.5), (13.0, 79, 1.0), (14.0, 74, 0.5), (14.5, 76, 0.5), (15.0, 79, 1.0),
    ]
    kick = synth_kick(0.42)
    hat = synth_hat(rng, 0.11)
    snare = synth_snare(rng, 0.22)
    for bar, (bass_m, triad) in enumerate(chords):
        t_bar = bar * 4.0 * beat
        mix_into_loop(L, t_bar, synth_bass(beat * 0.9, midi_hz(bass_m), 0.34), 1.0)
        mix_into_loop(R, t_bar, synth_bass(beat * 0.9, midi_hz(bass_m), 0.34), 1.0)
        mix_into_loop(L, t_bar + 2.0 * beat, synth_bass(beat * 0.9, midi_hz(bass_m + 7), 0.26), 1.0)
        mix_into_loop(R, t_bar + 2.0 * beat, synth_bass(beat * 0.9, midi_hz(bass_m + 7), 0.26), 1.0)
        for step in range(4):
            ts = t_bar + step * beat
            if step in (0, 2):
                mix_into_loop(L, ts, kick, 0.95)
                mix_into_loop(R, ts, kick, 0.95)
            else:
                mix_into_loop(L, ts, snare, 0.72)
                mix_into_loop(R, ts, snare, 0.72)
            mix_into_loop(L, ts + 0.5 * beat, hat, 0.85)
            mix_into_loop(R, ts + 0.5 * beat, hat, 0.65)
            # bouncy offbeat chord stabs
            for k, cm in enumerate(triad):
                p = synth_pluck(beat * 0.42, midi_hz(cm), 0.12)
                pan_l = 0.75 if k == 0 else (0.35 if k == 2 else 0.55)
                mix_into_loop(L, ts + 0.5 * beat, p, pan_l)
                mix_into_loop(R, ts + 0.5 * beat, p, 1.0 - pan_l)
    for half in (0.0, 16.0):
        for b, m, d in melody:
            t0 = (half + b) * beat
            lead = synth_pluck(d * beat * 0.95, midi_hz(m), 0.22)
            mix_into_loop(L, t0, lead, 0.65)
            mix_into_loop(R, t0, lead, 0.85)
    made.append(write_wav_stereo("BGM_VT_Menu", L, R, BGM_SR, 0.72))

    # 2. BGM_VT_Explore — 4 bars @ 120 BPM (8.0s), sneaky tiptoe marimba/bass loop
    total = beat * 16
    n = int(round(total * BGM_SR))
    L, R = [0.0] * n, [0.0] * n
    exp_bass = [45, 48, 50, 49, 45, 48, 52, 51, 45, 48, 50, 52, 53, 52, 48, 47]
    for i, m in enumerate(exp_bass):
        ts = i * beat
        b = synth_bass(beat * 0.55, midi_hz(m), 0.30)
        mix_into_loop(L, ts, b, 0.9)
        mix_into_loop(R, ts, b, 0.9)
        mix_into_loop(L, ts + 0.5 * beat, hat, 0.45)
        mix_into_loop(R, ts + 0.5 * beat, hat, 0.55)
    exp_mel = [
        (0.5, 69), (1.5, 72), (2.5, 74), (3.5, 73),
        (4.5, 69), (5.5, 76), (6.5, 75), (7.5, 72),
        (8.5, 69), (9.5, 72), (10.5, 74), (11.5, 76),
        (12.5, 77), (13.5, 76), (14.5, 72), (15.5, 71),
    ]
    for b_pos, m in exp_mel:
        p = synth_pluck(beat * 0.48, midi_hz(m), 0.24)
        mix_into_loop(L, b_pos * beat, p, 0.72)
        mix_into_loop(R, b_pos * beat, p, 0.52)
    made.append(write_wav_stereo("BGM_VT_Explore", L, R, BGM_SR, 0.65))

    # 3. BGM_VT_Stack — 4 bars @ 150 BPM (6.4s), bouncy urgent crane-timing loop
    beat_s = 60.0 / 150.0
    total = beat_s * 16
    n = int(round(total * BGM_SR))
    L, R = [0.0] * n, [0.0] * n
    tick = modal_ring(0.06, [(1150, 0.25, 0.012)], rng, 0.12, 0.004, 2400, BGM_SR)
    stack_bass = [48, 55, 50, 57, 52, 59, 53, 55]
    for i, m in enumerate(stack_bass):
        ts = i * 2.0 * beat_s
        mix_into_loop(L, ts, synth_bass(beat_s * 0.85, midi_hz(m), 0.34), 1.0)
        mix_into_loop(R, ts, synth_bass(beat_s * 0.85, midi_hz(m), 0.34), 1.0)
    for step in range(16):
        ts = step * beat_s
        mix_into_loop(L, ts, tick, 0.65)
        mix_into_loop(R, ts, tick, 0.50)
        if step % 2 == 0:
            mix_into_loop(L, ts, kick, 0.82)
            mix_into_loop(R, ts, kick, 0.82)
        else:
            mix_into_loop(L, ts, snare, 0.55)
            mix_into_loop(R, ts, snare, 0.55)
        mix_into_loop(L, ts + 0.5 * beat_s, hat, 0.7)
        mix_into_loop(R, ts + 0.5 * beat_s, hat, 0.7)
    arp = [72, 76, 79, 84, 74, 77, 81, 86, 76, 79, 83, 88, 77, 79, 83, 86]
    for i, m in enumerate(arp):
        ts = i * beat_s
        c = synth_chip(beat_s * 0.55, midi_hz(m), 0.25, 0.16)
        pan_l = 0.35 if (i % 2 == 0) else 0.85
        mix_into_loop(L, ts, c, pan_l)
        mix_into_loop(R, ts, c, 1.0 - pan_l)
        p = synth_pluck(beat_s * 0.45, midi_hz(m - 12), 0.18)
        mix_into_loop(L, ts + 0.5 * beat_s, p, 0.7)
        mix_into_loop(R, ts + 0.5 * beat_s, p, 0.7)
    made.append(write_wav_stereo("BGM_VT_Stack", L, R, BGM_SR, 0.68))

    # 4. BGM_VT_Fight — 8 bars @ 140 BPM (13.714s), energetic comedic brawl loop
    beat_f = 60.0 / 140.0
    total = beat_f * 32
    n = int(round(total * BGM_SR))
    L, R = [0.0] * n, [0.0] * n
    f_kick = synth_kick(0.50)
    f_snare = synth_snare(rng, 0.32)
    f_hat = synth_hat(rng, 0.14)
    riff_bass = [40, 40, 43, 40, 45, 45, 43, 42] * 2  # 16 half-bar steps
    for i, m in enumerate(riff_bass):
        ts = i * 2.0 * beat_f
        b1 = synth_bass(beat_f * 0.75, midi_hz(m), 0.40)
        b2 = synth_bass(beat_f * 0.48, midi_hz(m + 12), 0.24)
        mix_into_loop(L, ts, b1, 1.0)
        mix_into_loop(R, ts, b1, 1.0)
        mix_into_loop(L, ts + 1.0 * beat_f, b2, 0.9)
        mix_into_loop(R, ts + 1.0 * beat_f, b2, 0.9)
    for step in range(32):
        ts = step * beat_f
        if step % 2 == 0:
            mix_into_loop(L, ts, f_kick, 1.0)
            mix_into_loop(R, ts, f_kick, 1.0)
        else:
            mix_into_loop(L, ts, f_snare, 0.85)
            mix_into_loop(R, ts, f_snare, 0.85)
        mix_into_loop(L, ts + 0.5 * beat_f, f_hat, 0.85)
        mix_into_loop(R, ts + 0.5 * beat_f, f_hat, 0.7)
        if step % 8 == 7:
            mix_into_loop(L, ts + 0.5 * beat_f, f_snare, 0.48)
            mix_into_loop(R, ts + 0.5 * beat_f, f_snare, 0.48)
    lead_seq = [
        (0.0, 76, 0.5), (0.5, 76, 0.5), (1.0, 79, 0.5), (1.5, 81, 0.5), (2.0, 79, 0.5), (2.5, 76, 0.5), (3.0, 74, 1.0),
        (4.0, 76, 0.5), (4.5, 79, 0.5), (5.0, 83, 1.0), (6.0, 81, 0.5), (6.5, 79, 0.5), (7.0, 76, 1.0),
        (8.0, 81, 0.5), (8.5, 81, 0.5), (9.0, 79, 0.5), (9.5, 76, 0.5), (10.0, 74, 0.5), (10.5, 76, 0.5), (11.0, 79, 1.0),
        (12.0, 83, 0.5), (12.5, 81, 0.5), (13.0, 79, 0.5), (13.5, 78, 0.5), (14.0, 76, 1.5),
    ]
    for half in (0.0, 16.0):
        for b, m, d in lead_seq:
            t0 = (half + b) * beat_f
            c1 = synth_chip(d * beat_f * 0.9, midi_hz(m), 0.25, 0.16)
            c2 = synth_chip(d * beat_f * 0.9, midi_hz(m - 12), 0.50, 0.10)
            mix_into_loop(L, t0, c1, 0.85)
            mix_into_loop(R, t0, c1, 0.55)
            mix_into_loop(L, t0, c2, 0.55)
            mix_into_loop(R, t0, c2, 0.85)
    made.append(write_wav_stereo("BGM_VT_Fight", L, R, BGM_SR, 0.72))

    return made


def main():
    sfx = make_sfx()
    print(f"Generated {len(sfx)} WAV files in {OUT_DIR}")


if __name__ == "__main__":
    main()
