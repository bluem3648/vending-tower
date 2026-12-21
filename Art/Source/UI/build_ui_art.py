"""Draw the fight HUD art: skill tiles, fighter portraits and the hit vignette.

Comic sticker look, same as the hit popups (Art/Source/FX/HitPopups): navy ink outline,
white sticker rim, halftone dots and burst rays, colours from the cartoon UI palette
(VTCartoon in VTWidgetUtils.cpp).

  pip install cairocffi
  python Art/Source/UI/build_ui_art.py

Writes the PNGs next to this file. vt_build_content.py (step "ui") imports them into
/Game/VendingTower/UI; until then VTHUDWidget loads these PNGs straight from disk.
"""
import math
import os

import cairocffi as cairo

OUT = os.path.dirname(os.path.abspath(__file__))

NAVY = (0x28, 0x34, 0x5C)
INK = (0x1B, 0x22, 0x3D)
WHITE = (0xFF, 0xFF, 0xFF)
PAPER = (0xFF, 0xFD, 0xF7)
CREAM = (0xFF, 0xEC, 0xB3)
CORAL = (0xFF, 0x6B, 0x5B)
CORAL_DARK = (0xE0, 0x4D, 0x3E)
HONEY = (0xFF, 0xB8, 0x2E)
SKY = (0x55, 0x9C, 0xFF)
MINT = (0x5C, 0xC9, 0x8A)
SKIN = (0xE8, 0xB0, 0x86)
SKIN_DARK = (0xB9, 0x7A, 0x56)
GLASS = (0xBF, 0xE6, 0xFF)
STEEL = (0xC9, 0xD1, 0xDE)
STEEL_DARK = (0x8A, 0x95, 0xA8)

TEAMS = {
    "Red": ((0xE0, 0x3B, 0x2E), (0xA8, 0x22, 0x1A), HONEY),
    "Blue": ((0x2F, 0x7B, 0xEA), (0x1D, 0x4F, 0xA8), (0x9F, 0xE3, 0xFF)),
    "Green": ((0x2E, 0xAF, 0x5C), (0x1B, 0x7A, 0x3E), (0xD8, 0xFF, 0x7A)),
}


def rgb(c, a=1.0):
    return (c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, a)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def rounded_rect(cr, x, y, w, h, r):
    cr.new_sub_path()
    cr.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    cr.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    cr.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    cr.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    cr.close_path()


def ink(cr, fill, width=7.0, color=INK):
    """Fill the current path, then stroke it with the ink outline."""
    cr.set_source_rgba(*rgb(fill) if len(fill) == 3 else fill)
    cr.fill_preserve()
    cr.set_source_rgba(*rgb(color))
    cr.set_line_width(width)
    cr.set_line_join(cairo.LINE_JOIN_ROUND)
    cr.set_line_cap(cairo.LINE_CAP_ROUND)
    cr.stroke()


def halftone(cr, x0, y0, x1, y1, color, alpha, step, max_r, falloff):
    """Comic dots that grow towards one corner. falloff(x, y) -> 0..1."""
    cr.set_source_rgba(*rgb(color, alpha))
    y = y0
    row = 0
    while y <= y1:
        x = x0 + (step / 2 if row % 2 else 0)
        while x <= x1:
            r = max_r * falloff(x, y)
            if r > 0.4:
                cr.arc(x, y, r, 0, 2 * math.pi)
                cr.fill()
            x += step
        y += step * 0.866
        row += 1


def burst(cr, cx, cy, radius, rays, color, alpha):
    cr.set_source_rgba(*rgb(color, alpha))
    for i in range(rays):
        a0 = (i * 2) * math.pi / (rays * 2)
        a1 = (i * 2 + 1) * math.pi / (rays * 2)
        cr.move_to(cx, cy)
        cr.line_to(cx + math.cos(a0) * radius, cy + math.sin(a0) * radius)
        cr.line_to(cx + math.cos(a1) * radius, cy + math.sin(a1) * radius)
        cr.close_path()
        cr.fill()


def tile(name, base, draw_glyph, size=256):
    """Rounded sticker tile: white rim, coloured badge with rays and dots, glyph on top."""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    cr = cairo.Context(surf)
    s = size / 256.0
    cr.scale(s, s)

    # hard sticker shadow
    rounded_rect(cr, 10, 16, 236, 236, 54)
    cr.set_source_rgba(*rgb(INK, 0.55))
    cr.fill()
    # white rim
    rounded_rect(cr, 6, 6, 236, 236, 54)
    cr.set_source_rgba(*rgb(WHITE))
    cr.fill_preserve()
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(4)
    cr.stroke()

    # badge
    bx, by, bw, bh, br = 20, 20, 208, 208, 42
    cr.save()
    rounded_rect(cr, bx, by, bw, bh, br)
    cr.clip()
    light = mix(base, WHITE, 0.30)
    dark = mix(base, INK, 0.28)
    g = cairo.LinearGradient(0, by, 0, by + bh)
    g.add_color_stop_rgba(0, *rgb(light))
    g.add_color_stop_rgba(1, *rgb(base))
    cr.set_source(g)
    cr.paint()
    burst(cr, 128, 122, 220, 14, mix(base, WHITE, 0.55), 0.35)
    halftone(cr, bx, by, bx + bw, by + bh, dark, 0.55, 13, 4.6,
             lambda x, y: max(0.0, ((x - bx) + (y - by)) / (bw + bh) - 0.35) * 1.9)
    # top gloss
    rounded_rect(cr, bx + 14, by + 10, bw - 28, 30, 15)
    cr.set_source_rgba(1, 1, 1, 0.22)
    cr.fill()
    draw_glyph(cr)
    cr.restore()

    rounded_rect(cr, bx, by, bw, bh, br)
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(7)
    cr.stroke()

    path = os.path.join(OUT, name + ".png")
    surf.write_to_png(path)
    print("wrote", path)


# ---------------------------------------------------------------- glyphs

def speed_line(cr, x0, y, x1, w=11):
    cr.move_to(x0, y)
    cr.line_to(x1, y)
    cr.set_line_cap(cairo.LINE_CAP_ROUND)
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(w + 7)
    cr.stroke_preserve()
    cr.set_source_rgba(*rgb(WHITE))
    cr.set_line_width(w)
    cr.stroke()


def vending_front(cr, x, y, w, h, body, body_dark, accent, outline=7.0):
    """A vending machine seen from the front, top-left at (x, y)."""
    rounded_rect(cr, x, y, w, h, 7)
    ink(cr, body, outline)
    # sign strip
    rounded_rect(cr, x + w * 0.12, y + h * 0.06, w * 0.76, h * 0.12, 3)
    ink(cr, accent, 4)
    # window with cans
    wx, wy, ww, wh = x + w * 0.12, y + h * 0.24, w * 0.58, h * 0.42
    rounded_rect(cr, wx, wy, ww, wh, 4)
    ink(cr, GLASS, 4.5)
    can_cols = [CORAL, HONEY, MINT, SKY, CORAL_DARK, HONEY]
    cw = ww / 3.0
    for i in range(6):
        cx = wx + cw * (i % 3) + cw * 0.22
        cy = wy + wh * (0.1 if i < 3 else 0.55)
        rounded_rect(cr, cx, cy, cw * 0.56, wh * 0.34, 2)
        cr.set_source_rgba(*rgb(can_cols[i]))
        cr.fill()
    # glass shine
    cr.move_to(wx + ww * 0.62, wy + 3)
    cr.line_to(wx + ww * 0.82, wy + 3)
    cr.line_to(wx + ww * 0.40, wy + wh - 3)
    cr.line_to(wx + ww * 0.20, wy + wh - 3)
    cr.close_path()
    cr.set_source_rgba(1, 1, 1, 0.45)
    cr.fill()
    # buttons
    for i in range(3):
        cr.arc(x + w * 0.82, y + h * (0.30 + i * 0.11), w * 0.045, 0, 2 * math.pi)
        ink(cr, accent if i == 0 else WHITE, 3)
    # dispense slot
    rounded_rect(cr, x + w * 0.18, y + h * 0.76, w * 0.5, h * 0.1, 3)
    ink(cr, body_dark, 4)


def limb(cr, pts, color, w=13):
    cr.move_to(*pts[0])
    for pt in pts[1:]:
        cr.line_to(*pt)
    cr.set_line_cap(cairo.LINE_CAP_ROUND)
    cr.set_line_join(cairo.LINE_JOIN_ROUND)
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(w + 8)
    cr.stroke_preserve()
    cr.set_source_rgba(*rgb(color))
    cr.set_line_width(w)
    cr.stroke()


def glyph_dash(cr):
    # speed lines streaming behind
    speed_line(cr, 30, 84, 82)
    speed_line(cr, 20, 120, 70)
    speed_line(cr, 34, 156, 80)
    # dust puffs behind the back foot
    for (px, py, r) in ((44, 204, 12), (28, 196, 8), (62, 212, 7)):
        cr.arc(px, py, r, 0, 2 * math.pi)
        ink(cr, PAPER, 4.5)

    cr.save()
    cr.translate(140, 112)
    cr.rotate(math.radians(14))   # leaning into the run
    # back arm and back leg (behind the body)
    limb(cr, ((-30, -6), (-56, 14), (-70, 2)), SKIN_DARK, 11)
    limb(cr, ((-14, 52), (-34, 80), (-66, 86)), SKIN_DARK, 13)
    vending_front(cr, -38, -64, 76, 120, (0xE0, 0x3B, 0x2E), (0xA8, 0x22, 0x1A), HONEY)
    # front leg striding forward, front arm punching ahead
    limb(cr, ((16, 52), (34, 74), (30, 100)), SKIN, 13)
    limb(cr, ((22, 100), (44, 100)), SKIN, 10)
    limb(cr, ((32, -8), (58, 6), (76, -10)), SKIN, 11)
    cr.arc(78, -12, 9, 0, 2 * math.pi)
    ink(cr, SKIN, 5)
    cr.restore()


def glyph_throw(cr):
    # dashed arc from bottom-left up to the can
    cr.set_line_cap(cairo.LINE_CAP_ROUND)
    cr.move_to(40, 206)
    cr.curve_to(52, 120, 96, 82, 140, 86)
    cr.set_dash([14, 13])
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(14)
    cr.stroke_preserve()
    cr.set_source_rgba(*rgb(WHITE))
    cr.set_line_width(7)
    cr.stroke()
    cr.set_dash([])
    # motion ticks
    for (a, b) in (((120, 150), (100, 170)), ((150, 160), (134, 182))):
        cr.move_to(*a)
        cr.line_to(*b)
        cr.set_source_rgba(*rgb(INK))
        cr.set_line_width(7)
        cr.stroke()

    cr.save()
    cr.translate(170, 94)
    cr.rotate(math.radians(-32))
    w, h = 62, 104
    # body
    rounded_rect(cr, -w / 2, -h / 2, w, h, 12)
    g = cairo.LinearGradient(-w / 2, 0, w / 2, 0)
    g.add_color_stop_rgba(0, *rgb((0xC8, 0x2A, 0x20)))
    g.add_color_stop_rgba(0.35, *rgb((0xF0, 0x4E, 0x3E)))
    g.add_color_stop_rgba(1, *rgb((0xB0, 0x22, 0x18)))
    cr.set_source(g)
    cr.fill_preserve()
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(7)
    cr.stroke()
    # white wave band
    cr.move_to(-w / 2 + 3, -4)
    cr.curve_to(-10, -18, 10, 12, w / 2 - 3, -6)
    cr.line_to(w / 2 - 3, 12)
    cr.curve_to(10, 30, -10, 0, -w / 2 + 3, 14)
    cr.close_path()
    cr.set_source_rgba(*rgb(WHITE))
    cr.fill()
    # lid and bottom rim
    for yy in (-h / 2, h / 2 - 12):
        rounded_rect(cr, -w / 2 + 4, yy, w - 8, 12, 5)
        ink(cr, STEEL, 5)
    # shine
    rounded_rect(cr, -w / 2 + 9, -h / 2 + 18, 7, h - 40, 3)
    cr.set_source_rgba(1, 1, 1, 0.55)
    cr.fill()
    cr.restore()
    # sparkle
    star(cr, 212, 46, 14, 5)


def star(cr, cx, cy, r, inner):
    cr.move_to(cx, cy - r)
    for i in range(1, 8):
        a = -math.pi / 2 + i * math.pi / 4
        rr = r if i % 2 == 0 else inner
        cr.line_to(cx + math.cos(a) * rr, cy + math.sin(a) * rr)
    cr.close_path()
    ink(cr, WHITE, 4)


def chain_link(cr, cx, cy, angle, lw=30, lh=17):
    cr.save()
    cr.translate(cx, cy)
    cr.rotate(angle)
    rounded_rect(cr, -lw / 2, -lh / 2, lw, lh, lh / 2)
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(14)
    cr.stroke_preserve()
    cr.set_source_rgba(*rgb(STEEL))
    cr.set_line_width(7)
    cr.stroke()
    cr.restore()


def glyph_hook(cr):
    ang = math.atan2(-1, 1)   # pointing up-right
    # chain from bottom-left: flat link, edge-on link, flat link...
    for i in range(5):
        t = i / 4.0
        x = 30 + (112 - 30) * t
        y = 226 - (226 - 144) * t
        if i % 2:
            chain_link(cr, x, y, ang, 28, 8)
        else:
            chain_link(cr, x, y, ang, 30, 18)
    # whoosh behind the hook
    for off in (-22, 22):
        cr.move_to(96 + off * 0.7, 128 + off * 0.7)
        cr.line_to(122 + off * 0.7, 102 + off * 0.7)
        cr.set_source_rgba(*rgb(WHITE, 0.9))
        cr.set_line_width(6)
        cr.set_line_cap(cairo.LINE_CAP_ROUND)
        cr.stroke()

    cr.save()
    cr.translate(146, 110)
    cr.rotate(ang + math.pi / 2)   # local -y points along the throw
    # eye ring at the tail
    cr.arc(0, 52, 12, 0, 2 * math.pi)
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(15)
    cr.stroke_preserve()
    cr.set_source_rgba(*rgb(STEEL))
    cr.set_line_width(7)
    cr.stroke()
    # anchor flukes: from the head, curving back and out, sharp barbs
    for side in (-1, 1):
        cr.move_to(side * 4, -40)
        cr.curve_to(side * 18, -32, side * 46, -20, side * 50, 8)
        cr.line_to(side * 58, -6)       # barb
        cr.line_to(side * 52, 20)
        cr.curve_to(side * 38, 12, side * 22, -12, side * 4, -20)
        cr.close_path()
        ink(cr, STEEL, 6)
    # shank
    rounded_rect(cr, -9, -44, 18, 90, 7)
    ink(cr, STEEL, 6)
    # pointed head
    cr.move_to(-14, -40)
    cr.line_to(0, -76)
    cr.line_to(14, -40)
    cr.close_path()
    ink(cr, (0xE6, 0xEB, 0xF3), 6)
    rounded_rect(cr, -4, -38, 4, 70, 2)
    cr.set_source_rgba(1, 1, 1, 0.7)
    cr.fill()
    cr.restore()
    star(cr, 206, 196, 15, 6)


# ---------------------------------------------------------------- portraits and vignette

def portrait(team, body, dark, accent, size=256):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    cr = cairo.Context(surf)
    cr.scale(size / 256.0, size / 256.0)
    cr.arc(130, 134, 118, 0, 2 * math.pi)
    cr.set_source_rgba(*rgb(INK, 0.55))
    cr.fill()
    cr.arc(128, 128, 118, 0, 2 * math.pi)
    cr.set_source_rgba(*rgb(WHITE))
    cr.fill_preserve()
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(4)
    cr.stroke()
    cr.save()
    cr.arc(128, 128, 104, 0, 2 * math.pi)
    cr.clip()
    g = cairo.LinearGradient(0, 24, 0, 232)
    g.add_color_stop_rgba(0, *rgb(CREAM))
    g.add_color_stop_rgba(1, *rgb(mix(CREAM, HONEY, 0.5)))
    cr.set_source(g)
    cr.paint()
    burst(cr, 128, 128, 200, 12, WHITE, 0.45)
    halftone(cr, 24, 24, 232, 232, mix(body, WHITE, 0.2), 0.35, 12, 4.2,
             lambda x, y: max(0.0, (y - 120) / 120.0))
    # shoulders: arms sticking out
    for side in (-1, 1):
        cr.move_to(128 + side * 50, 150)
        cr.line_to(128 + side * 92, 170)
        cr.set_source_rgba(*rgb(INK))
        cr.set_line_width(26)
        cr.set_line_cap(cairo.LINE_CAP_ROUND)
        cr.stroke_preserve()
        cr.set_source_rgba(*rgb(SKIN))
        cr.set_line_width(17)
        cr.stroke()
    vending_front(cr, 72, 52, 112, 176, body, dark, accent, 8)
    cr.restore()
    cr.arc(128, 128, 104, 0, 2 * math.pi)
    cr.set_source_rgba(*rgb(INK))
    cr.set_line_width(7)
    cr.stroke()
    path = os.path.join(OUT, "T_VT_Portrait_%s.png" % team)
    surf.write_to_png(path)
    print("wrote", path)


def vignette(w=1024, h=576):
    """Red screen edge for taking a hit: clear centre, red rim with comic dots."""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    cr = cairo.Context(surf)
    red = (0xFF, 0x1E, 0x1E)
    cr.save()
    cr.scale(w / 2.0, h / 2.0)
    g = cairo.RadialGradient(1, 1, 0.0, 1, 1, 1.42)
    g.add_color_stop_rgba(0.0, *rgb(red, 0.0))
    g.add_color_stop_rgba(0.55, *rgb(red, 0.0))
    g.add_color_stop_rgba(0.75, *rgb(red, 0.28))
    g.add_color_stop_rgba(0.9, *rgb(red, 0.68))
    g.add_color_stop_rgba(1.0, *rgb((0xB0, 0x00, 0x10), 0.92))
    cr.set_source(g)
    cr.paint()
    cr.restore()

    def edge(x, y):
        nx = (x - w / 2) / (w / 2)
        ny = (y - h / 2) / (h / 2)
        d = max(abs(nx), abs(ny) * 1.05)
        return max(0.0, (d - 0.84) / 0.16)
    halftone(cr, 0, 0, w, h, (0x8A, 0x00, 0x0C), 0.55, 18, 7.5, edge)
    path = os.path.join(OUT, "T_VT_HitVignette.png")
    surf.write_to_png(path)
    print("wrote", path)


if __name__ == "__main__":
    tile("T_VT_Skill_Dash", CORAL, glyph_dash)
    tile("T_VT_Skill_Throw", HONEY, glyph_throw)
    tile("T_VT_Skill_Hook", SKY, glyph_hook)
    for team, (body, dark, accent) in TEAMS.items():
        portrait(team, body, dark, accent)
    vignette()
