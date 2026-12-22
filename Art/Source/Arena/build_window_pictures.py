"""Draw the window pictures (Python + Pillow + numpy):  python Art/Source/Arena/build_window_pictures.py

Export/T_VT_Windows.png  one sheet for the windows of the shop and the store (cells: prop_mesh.PANES)
Export/T_VT_Glass.png    repeats over the plain panes of L_Arena_Wide and L_Arena_Subway (M_VT_Glass)
Alpha says how shiny a spot is: 1 = glass, 0 = frame or dust.
Windows/window.png was made with Meshy. Windows/storeglass.png too, blurred until no product can be recognised.
"""
import os
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Export")
rng = np.random.default_rng(7)


def noise(w, h, cell):
    """Soft blotches, 0..1, repeating at the edges."""
    a = Image.fromarray((rng.random((max(h // cell, 1), max(w // cell, 1))) * 255).astype(np.uint8))
    n = a.size
    t = Image.new("L", (n[0] * 3, n[1] * 3))
    for i in range(9):
        t.paste(a, (i % 3 * n[0], i // 3 * n[1]))
    return np.asarray(t.resize((w * 3, h * 3), Image.BICUBIC).crop((w, h, 2 * w, 2 * h)), np.float32) / 255


def dirt(w, h):
    """Fine uneven dust, 0..1."""
    return noise(w, h, 128) * (0.35 * noise(w, h, 16) + 0.3 * noise(w, h, 4) + 0.35 * rng.random((h, w)))


def streaks(w, h, bands):
    """Diagonal light bands (position, width, strength), repeating at the edges of a square."""
    y, x = np.mgrid[0:h, 0:w]
    d = (x / w + y / h) % 1
    out = np.zeros((h, w), np.float32)
    for p, half, s in bands:
        q = np.abs((d - p + 0.5) % 1 - 0.5)
        out += s * np.clip((half - q) / 0.012, 0, 1)
    return out


def rgba(rgb, shine):
    return Image.fromarray(np.dstack([np.clip(rgb, 0, 255), np.clip(shine, 0, 1) * 255]).astype(np.uint8), "RGBA")


def wooden():
    im = Image.open(os.path.join(HERE, "Windows", "window.png")).convert("RGB").resize((768, 1024), Image.LANCZOS)
    a = np.asarray(im, np.float32)
    glass = np.zeros((1024, 768), np.float32)
    for x0, x1, y0, y1 in [(80, 688, 80, 194)] + [(p, q, r, s) for p, q in ((80, 206), (224, 349), (420, 545), (563, 688)) for r, s in ((276, 486), (504, 716), (733, 945))]:
        glass[y0:y1, x0:x1] = 1
    return rgba(a * (1 - 0.18 * glass[..., None]), glass * 0.9)


def store():
    a = np.asarray(Image.open(os.path.join(HERE, "Windows", "storeglass.png")).convert("RGB").resize((768, 1024), Image.LANCZOS), np.float32)
    s = streaks(768, 1024, ((0.20, 0.05, 0.16), (0.29, 0.015, 0.12), (0.72, 0.09, 0.12)))[..., None]
    dust = dirt(768, 1024) * np.linspace(0, 1, 1024)[:, None] ** 3
    a = a * 0.82 + (np.array([205, 225, 240]) - a * 0.82) * s
    a += (np.array([190, 185, 170]) - a) * dust[..., None] * 0.9
    return rgba(a, 0.95 - dust)


def pane(n=512):
    """Dark glass: reflected light in diagonal bands, a little dust and a few drips."""
    a = np.ones((n, n, 3), np.float32) * (66, 94, 112)
    a += (noise(n, n, 128) - 0.5)[..., None] * (26, 32, 36)
    s = streaks(n, n, ((0.20, 0.055, 0.24), (0.30, 0.014, 0.18), (0.68, 0.09, 0.16), (0.80, 0.010, 0.12)))[..., None]
    a += (np.array([190, 215, 230]) - a) * s
    dust = dirt(n, n) * 0.55
    a += (np.array([165, 165, 155]) - a) * dust[..., None]
    return rgba(a, 0.95 - 1.2 * dust)


sheet = Image.new("RGBA", (1536, 1024))
sheet.paste(wooden(), (0, 0))
sheet.paste(store(), (768, 0))
sheet.save(os.path.join(OUT, "T_VT_Windows.png"))
pane().save(os.path.join(OUT, "T_VT_Glass.png"))
print("[VT] window pictures done")
