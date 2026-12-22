"""Draw the tile patterns, signs and posters of L_Arena_Subway (Python 3 with Pillow and numpy).

  python Art/Source/Arena/build_subway_pictures.py

Writes Export/Subway/T_VT_Arena_<Name>_D/_N/_R.png (seamless) and T_VT_Sign_<Key>.png. Every shop and brand is made up.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import screens
OUT = os.path.join(HERE, "Export", "Subway")
FONTS = os.path.join(HERE, "..", "..", "..", "Content", "VendingTower", "UI", "Fonts")
os.makedirs(OUT, exist_ok=True)
N = 1024
rng = np.random.default_rng(7)


def noise(cells):
    """Smooth seamless noise, 0..1."""
    g = rng.random((cells, cells)).astype(np.float32)
    big = Image.fromarray(np.tile(g, (3, 3))).resize((3 * N, 3 * N), Image.BICUBIC)
    a = np.asarray(big)[N:2 * N, N:2 * N]
    return np.clip(a, 0, 1)


def pattern(name, color, height, rough, strength):
    gx, gy = (np.roll(height, -1, i) - np.roll(height, 1, i) for i in (1, 0))
    n = np.dstack((-gx * strength, -gy * strength, np.ones_like(height)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    for k, a in (("D", color), ("N", n * 0.5 + 0.5), ("R", np.dstack([rough] * 3))):
        Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, "T_VT_Arena_%s_%s.png" % (name, k)))


y, x = np.mgrid[0:N, 0:N]


def tiles(w, h, gap, bond, soft=5):
    """0 in the joints, 1 on the tile, and a random number per tile."""
    row = y // h
    xs = x + (row % 2) * (w // 2 if bond else 0)
    dx, dy = xs % w, y % h
    d = np.minimum(np.minimum(dx, w - 1 - dx), np.minimum(dy, h - 1 - dy))
    ids = rng.random((N // h, N // w))
    return np.clip((d - gap) / soft, 0, 1), ids[row, (xs // w) % (N // w)]


# glazed wall tiles, 8 x 16 in one repeat
m, i = tiles(128, 64, 2, True)
c = (0.86 + 0.08 * i + 0.03 * noise(16))[..., None] * np.array([1.0, 0.985, 0.95])
c = c * m[..., None] + np.array([0.42, 0.41, 0.39]) * (1 - m[..., None])
pattern("SubwayTile", c * (0.93 + 0.07 * noise(5)[..., None]), m, 0.16 + 0.5 * (1 - m) + 0.08 * noise(12), 2.2)

# speckled floor slabs, 4 x 4
m, i = tiles(256, 256, 1, False, 3)
speck = np.zeros((N, N), np.float32)
layer = Image.new("L", (N, N), 128)
d = ImageDraw.Draw(layer)
for _ in range(9000):
    px, py, r = rng.integers(0, N), rng.integers(0, N), rng.integers(1, 5)
    v = int(rng.choice([70, 95, 165, 200, 225]))
    for ox in (-N, 0, N):
        for oy in (-N, 0, N):
            if -9 < px + ox < N + 9 and -9 < py + oy < N + 9:
                d.ellipse((px + ox - r, py + oy - r * 0.8, px + ox + r, py + oy + r * 0.8), fill=v)
speck = np.asarray(layer.filter(ImageFilter.GaussianBlur(0.6)), np.float32) / 255
c = (0.52 + 0.05 * i + 0.28 * (speck - 0.5) + 0.05 * noise(6))[..., None] * np.array([1.0, 0.98, 0.94])
pattern("StationFloor", c * (0.55 + 0.45 * m[..., None]), m, 0.28 + 0.35 * (1 - m) + 0.15 * noise(7), 1.2)

# yellow guide blocks, 4 x 4 slabs with 6 x 6 studs
m, i = tiles(256, 256, 2, False, 3)
cell = 256 / 6
r = np.hypot((x % 256) % cell - cell / 2, (y % 256) % cell - cell / 2)
stud = np.clip((13 - r) / 4, 0, 1)
c = (0.86 + 0.08 * i - 0.12 * noise(9) + 0.06 * stud)[..., None] * np.array([1.0, 0.72, 0.05])
pattern("GuideBlock", c * (0.5 + 0.5 * m[..., None]), 0.5 * m + stud, 0.6 + 0.1 * noise(12), 2.0)

# ceiling panels, 2 x 2 with small holes
m, i = tiles(512, 512, 3, False, 4)
hole = np.clip((np.hypot(x % 32 - 16, y % 32 - 16) - 3) / 2, 0, 1)
c = (0.80 + 0.03 * i)[..., None] * np.array([0.98, 1.0, 1.0]) * (0.45 + 0.55 * m[..., None]) * (0.6 + 0.4 * hole[..., None])
pattern("CeilingPanel", c, m * 0.7 + hole * 0.3, 0.7 * np.ones((N, N)), 1.5)

# ---------------------------------------------------------------- signs
F = {}


def font(size, face="NanumSquareEB.ttf"):
    if (face, size) not in F:
        F[face, size] = ImageFont.truetype(os.path.join(FONTS, face), size)
    return F[face, size]


def fit(d, text, box, size, fill, anchor="mm", face="NanumSquareEB.ttf"):
    x0, y0, x1, y1 = box
    while size > 8:
        l, t, r, b = d.textbbox((0, 0), text, font=font(size, face))
        if r - l <= x1 - x0 and b - t <= y1 - y0:
            break
        size -= 2
    px = {"l": x0, "m": (x0 + x1) / 2, "r": x1}[anchor[0]]
    d.text((px, (y0 + y1) / 2), text, font=font(size, face), fill=fill, anchor=anchor)


def shop(key, text, sub, bg, fg, stripe):
    im = Image.new("RGB", (1024, 256), bg)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 214, 1024, 256), fill=stripe)
    fit(d, text, (50, 22, 974, 150), 128, fg)
    fit(d, sub, (50, 160, 974, 204), 34, fg)
    im.save(os.path.join(OUT, "T_VT_Sign_%s.png" % key))


def way(key, items):
    """Dark guide board. items: ('exit', n) yellow number, ('line', color, text) round badge, ('text', words), ('<',), ('>',), ('v',), ('^',)"""
    im = Image.new("RGB", (1024, 192), (24, 27, 33))
    d = ImageDraw.Draw(im)
    X = 40
    for it in items:
        if it[0] == "exit":
            d.rounded_rectangle((X, 36, X + 120, 156), 18, fill=(255, 204, 0))
            fit(d, str(it[1]), (X + 8, 42, X + 112, 150), 96, (20, 20, 20))
            X += 150
        elif it[0] == "line":
            d.ellipse((X, 30, X + 132, 162), fill=it[1])
            fit(d, it[2], (X + 18, 40, X + 114, 152), 88, "white")
            X += 162
        elif it[0] == "text":
            fit(d, it[1], (X, 26, X + 1000, 118), 70, "white", "lm")
            fit(d, it[2], (X, 122, X + 1000, 166), 32, (200, 205, 212), "lm")
            X += int(max(d.textlength(it[1], font(70)), d.textlength(it[2], font(32)))) + 45
        else:
            c, r = (X + 55, 96), 50
            pts = np.array([(-1, 0), (0, -1), (0, -0.38), (1, -0.38), (1, 0.38), (0, 0.38), (0, 1)])
            a = {"<": 0, "^": 90, ">": 180, "v": 270}[it[0]] * np.pi / 180
            pts = pts @ np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
            d.polygon([(c[0] + r * px, c[1] - r * -py) for px, py in pts], fill="white")
            X += 145
    im.save(os.path.join(OUT, "T_VT_Sign_%s.png" % key))


ORANGE, GREEN = (242, 101, 34), (0, 150, 90)
for args in (
        ("Mart", "딸깍마트 24", "편의점 · CONVENIENCE STORE", (20, 120, 70), "white", (255, 190, 0)),
        ("Bunsik", "역전분식", "떡볶이 · 순대 · 어묵", (214, 40, 40), "white", (255, 220, 90)),
        ("Clothes", "옷자락", "의류 전품목 만원부터", (245, 238, 226), (60, 40, 40), (200, 120, 90)),
        ("Arcade", "뿅뿅오락실", "GAME CENTER", (62, 28, 120), (255, 230, 60), (255, 70, 160)),
        ("Cafe", "콩볶는 자판기", "COFFEE & TEA", (58, 36, 26), (250, 232, 205), (190, 130, 70)),
        ("Beauty", "반짝상회", "화장품 · COSMETICS", (255, 205, 220), (150, 30, 80), (255, 120, 160)),
        ("Bakery", "뜨끈빵집", "BAKERY · 매일 굽는 빵", (250, 200, 110), (90, 45, 15), (150, 80, 30)),
        ("Books", "자투리서점", "책 · 문구 · 잡화", (24, 74, 112), "white", (240, 200, 110)),
        ("Office", "역무실", "STATION OFFICE", (30, 62, 120), "white", ORANGE),
        ("Flowers", "꽃다발", "FLOWER SHOP", (228, 246, 220), (190, 40, 90), (110, 170, 90)),
        ("Lockers", "물품보관함", "LOCKERS", (250, 196, 30), (30, 30, 30), (60, 60, 60)),
        ("Pcroom", "렉없는 PC방", "PC ROOM", (16, 20, 36), (70, 230, 255), (120, 60, 255)),
        ("Photo", "찰칵사진관", "증명사진 5분 완성", (255, 255, 255), (40, 40, 40), (250, 110, 110)),
        ("Diner", "한그릇식당", "국밥 · 돈까스 · 우동", (120, 60, 30), (255, 235, 190), (230, 160, 60)),
        ("Pharmacy", "튼튼약국", "PHARMACY", (255, 255, 255), (0, 140, 80), (0, 160, 90)),
        ("Toilet", "화장실", "TOILET", (24, 110, 180), "white", (255, 255, 255)),
        ("Storage", "창고", "STORAGE", (80, 84, 92), "white", (250, 190, 30)),
        ("Lounge", "직원 휴게실", "STAFF ONLY", (80, 84, 92), "white", (120, 190, 90)),
        ("Machine", "기계실", "MACHINE ROOM", (80, 84, 92), "white", (220, 60, 40)),
        ("Electric", "전기실", "고압 주의 · DANGER", (250, 200, 20), (30, 30, 30), (30, 30, 30)),
        ("Studio", "방송실", "ON AIR", (80, 84, 92), "white", (220, 40, 60)),
        ("Ticket", "교통카드 충전", "TICKETS", (30, 110, 190), "white", (30, 110, 190)),
        ("Closed", "출입문 닫힘", "이 출구는 공사 중입니다", (255, 204, 0), (30, 30, 30), (30, 30, 30))):
    shop(*args)
way("Exit1", [("exit", 1), ("text", "나가는 곳", "Exit"), (">",)])
way("Exit2", [("<",), ("exit", 2), ("text", "나가는 곳", "Exit")])
way("Down", [("line", ORANGE, "7"), ("text", "타는 곳", "To Platforms"), ("v",)])
way("Up", [("text", "나가는 곳", "Way Out"), ("^",), ("text", "상점가", "Shops")])
way("LineA", [("line", ORANGE, "7"), ("text", "자판기역", "Vending Machine Station"), (">",)])
way("LineB", [("line", ORANGE, "7"), ("<",), ("text", "자판기역", "Vending Machine Station")])

# station name plate for the platform walls
im = Image.new("RGB", (1536, 384), "white")
d = ImageDraw.Draw(im)
d.rectangle((0, 262, 1536, 384), fill=ORANGE)
fit(d, "자판기", (300, 24, 1236, 180), 150, (25, 25, 25))
fit(d, "Vending Machine", (300, 188, 1236, 248), 46, (90, 90, 90))
fit(d, "◀ 동전역", (40, 278, 700, 368), 66, "white", "lm")
fit(d, "거스름돈역 ▶", (836, 278, 1496, 368), 66, "white", "rm")
im.save(os.path.join(OUT, "T_VT_Sign_Station.png"))

# hazard board
im = Image.new("RGB", (1024, 256), (250, 200, 20))
d = ImageDraw.Draw(im)
for X in range(-256, 1100, 90):
    d.polygon([(X, 256), (X + 45, 256), (X + 85, 216), (X + 40, 216)], fill=(25, 25, 25))
    d.polygon([(X, 40), (X + 45, 40), (X + 85, 0), (X + 40, 0)], fill=(25, 25, 25))
fit(d, "열차 진입 주의! 선로에 내려가지 마세요", (40, 60, 984, 196), 76, (190, 20, 20))
im.save(os.path.join(OUT, "T_VT_Sign_Hazard.png"))


def poster(key, bg, art, title, sub, fg):
    im = Image.new("RGB", (512, 768), bg)
    d = ImageDraw.Draw(im)
    art(d)
    d.rectangle((0, 560, 512, 768), fill=fg)
    fit(d, title, (30, 580, 482, 672), 72, bg)
    fit(d, sub, (30, 690, 482, 742), 34, bg)
    im.save(os.path.join(OUT, "T_VT_Sign_%s.png" % key))


def can(d, cx, cy, w, h, col, band):
    d.rounded_rectangle((cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2), w * 0.16, fill=col)
    d.rectangle((cx - w / 2, cy - h * 0.12, cx + w / 2, cy + h * 0.16), fill=band)
    for s in (-1, 1):
        d.ellipse((cx - w / 2 + 6, cy + s * h / 2 - 16, cx + w / 2 - 6, cy + s * h / 2 + 16), fill=(205, 210, 216))


def tower(d):
    for i, (c, b) in enumerate((((220, 40, 40), "white"), ((40, 90, 220), "yellow"), ((30, 160, 80), "white"), ((250, 170, 20), (120, 40, 20)))):
        can(d, 256 + (-14, 10, -6, 16)[i], 470 - 118 * i, 104, 112, c, b)


def bigcan(d):
    for r in range(260, 40, -44):
        d.ellipse((256 - r, 280 - r, 256 + r, 280 + r), fill=(255, 226, 120) if (r // 44) % 2 else (255, 196, 40))
    can(d, 256, 290, 190, 350, (215, 30, 45), "white")


def fist(d):
    pts = [(256 + (250 if i % 2 else 150) * np.cos(i * np.pi / 12), 280 + (250 if i % 2 else 150) * np.sin(i * np.pi / 12)) for i in range(24)]
    d.polygon(pts, fill=(255, 220, 40))
    d.rounded_rectangle((160, 200, 352, 350), 40, fill=(250, 190, 150), outline=(60, 30, 20), width=8)
    for X in (208, 256, 304):
        d.line((X, 204, X, 290), fill=(60, 30, 20), width=8)


def machine(d):
    d.rounded_rectangle((140, 70, 372, 530), 22, fill=(210, 35, 40))
    d.rectangle((160, 100, 300, 400), fill=(215, 235, 245))
    for r in range(4):
        for c in range(3):
            d.rounded_rectangle((170 + 43 * c, 112 + 72 * r, 202 + 43 * c, 168 + 72 * r), 8, fill=[(40, 120, 220), (30, 160, 80), (250, 170, 30), (200, 60, 160)][(r + c) % 4])
    d.rectangle((160, 440, 352, 500), fill=(40, 20, 20))
    d.rectangle((316, 140, 356, 260), fill=(60, 60, 66))


def train(d):
    d.rounded_rectangle((90, 110, 422, 520), 60, fill=(225, 228, 232))
    d.rectangle((120, 170, 392, 330), fill=(40, 60, 80))
    d.rectangle((90, 370, 422, 410), fill=ORANGE)
    for X in (150, 362):
        d.ellipse((X - 28, 432, X + 28, 488), fill=(255, 235, 140))


poster("PosterCan", (30, 40, 90), bigcan, "캬! 톡톡캔", "흔들지 마세요", (255, 236, 200))
poster("PosterTower", (255, 210, 70), tower, "쌓기의 달인", "전국 캔 쌓기 대회", (40, 30, 60))
poster("PosterFist", (210, 40, 50), fist, "한 방 체육관", "첫 달 반값", (255, 250, 240))
poster("PosterMachine", (120, 205, 200), machine, "자판기 구함", "팔다리 있는 분 환영", (30, 60, 80))
poster("PosterTrain", (70, 150, 110), train, "안전선 안쪽으로", "열차는 멈추지 않습니다", (255, 255, 255))


# ------------------------------------------------------------------ lit screens of the machines, all in one picture
sheet = Image.new("RGB", screens.SIZE, (4, 6, 10))


def screen(key, draw):
    x0, y0, w, h = screens.CELL[key]
    im = Image.new("RGB", (w, h), (4, 6, 10))
    draw(ImageDraw.Draw(im), w, h)
    sheet.paste(im, (x0, y0))


def arrow(d, w, h):
    c, s = w / 2, w * 0.40
    d.polygon([(c, h * 0.16), (c + s, h * 0.50), (c + s * 0.42, h * 0.50), (c + s * 0.42, h * 0.84), (c - s * 0.42, h * 0.84),
               (c - s * 0.42, h * 0.50), (c - s, h * 0.50)], fill=(40, 255, 110))


def stop(d, w, h):
    r = w * 0.42
    d.ellipse((w / 2 - r, h / 2 - r, w / 2 + r, h / 2 + r), fill=(255, 30, 30))
    d.rounded_rectangle((w / 2 - r * 0.68, h / 2 - r * 0.2, w / 2 + r * 0.68, h / 2 + r * 0.2), 6, fill="white")


def route_map(d, w, h):
    d.rectangle((0, 0, w, h), fill=(236, 246, 252))
    d.rectangle((0, 0, w, 84), fill=(20, 70, 150))
    fit(d, "노선 안내", (20, 10, w - 20, 74), 46, "white")
    lines = (((225, 60, 50), ((40, 190), (130, 190), (200, 290), (200, 420), (300, 520), (370, 520))),
             ((40, 150, 80), ((40, 440), (130, 440), (200, 340), (290, 250), (370, 250))),
             ((245, 160, 20), ((90, 130), (90, 330), (200, 420), (330, 420), (330, 140))),
             ((60, 110, 220), ((40, 530), (200, 530), (290, 420), (290, 130))))
    for c, pts in lines:
        d.line(pts, fill=c, width=14, joint="curve")
    for c, pts in lines:
        for px, py in pts:
            d.ellipse((px - 11, py - 11, px + 11, py + 11), fill="white", outline=c, width=5)
    d.ellipse((200 - 22, 420 - 22, 200 + 22, 420 + 22), fill=(230, 20, 60), outline="white", width=5)
    d.rounded_rectangle((96, 452, 304, 498), 12, fill=(230, 20, 60))
    fit(d, "현재 위치", (104, 454, 296, 496), 32, "white")
    fit(d, "화면을 눌러 주세요", (20, 575, w - 20, 625), 30, (20, 70, 150))


def ticket(d, w, h):
    d.rectangle((0, 0, w, h), fill=(18, 60, 140))
    fit(d, "원하는 메뉴를 누르세요", (20, 10, w - 20, 70), 40, "white")
    for i, (t, c) in enumerate((("교통카드 충전", (30, 160, 90)), ("1회용 표", (240, 150, 20)), ("정기권", (60, 130, 230)), ("보증금 환급", (200, 60, 90)))):
        x0, y0 = 24 + 262 * (i % 2), 86 + 122 * (i // 2)
        d.rounded_rectangle((x0, y0, x0 + 250, y0 + 108), 16, fill=c, outline="white", width=3)
        fit(d, t, (x0 + 12, y0 + 10, x0 + 238, y0 + 98), 40, "white")
    fit(d, "카드 또는 현금을 넣어 주세요", (20, 330, w - 20, 366), 24, (190, 215, 255))


def arcade(d, w, h):
    d.rectangle((0, 0, w, h), fill=(16, 8, 40))
    for i in range(14):
        d.line((w / 2, 430, -400 + i * 105, h), fill=(150, 40, 200), width=3)
    for i in range(7):
        d.line((0, 430 + i * i * 5, w, 430 + i * i * 5), fill=(150, 40, 200), width=3)
    fit(d, "VENDING", (30, 30, w - 30, 130), 104, (255, 70, 90))
    fit(d, "TOWER", (30, 130, w - 30, 220), 104, (255, 220, 60))
    for i, (c, b) in enumerate((((230, 40, 50), "white"), ((50, 110, 240), "yellow"), ((40, 180, 90), "white"))):
        can(d, w / 2 + (-6, 8, -4)[i], 470 - 84 * i, 78, 82, c, b)
    fit(d, "INSERT COIN", (60, 545, w - 60, 600), 48, (90, 255, 230))


def pc(d, w, h):
    d.rectangle((0, 0, w, h), fill=(110, 190, 235))
    d.rectangle((0, 280, w, h), fill=(110, 120, 130))
    for x0, c in ((40, (90, 60, 60)), (420, (60, 80, 110))):
        d.rectangle((x0, 130, x0 + 130, 285), fill=c)
    for i, (c, b) in enumerate((((230, 40, 50), "white"), ((250, 170, 30), "white"), ((50, 110, 240), "yellow"))):
        can(d, 300, 252 - 56 * i, 52, 56, c, b)
    d.rounded_rectangle((190, 210, 246, 320), 6, fill=(215, 40, 45), outline=(40, 10, 10), width=4)
    d.rounded_rectangle((352, 210, 408, 320), 6, fill=(45, 100, 220), outline=(10, 20, 60), width=4)
    d.rectangle((20, 20, 250, 44), fill=(40, 40, 50))
    d.rectangle((23, 23, 190, 41), fill=(60, 220, 100))
    d.rectangle((330, 20, 560, 44), fill=(40, 40, 50))
    d.rectangle((400, 23, 557, 41), fill=(255, 90, 70))
    fit(d, "0:42", (250, 10, 330, 56), 34, "white")
    d.rectangle((0, 356, w, h), fill=(25, 28, 36))


for key, draw in (("arrow", arrow), ("stop", stop), ("map", route_map), ("ticket", ticket), ("arcade", arcade), ("pc", pc)):
    screen(key, draw)
sheet.save(os.path.join(OUT, "T_VT_Screens.png"))
print("[VT]", len(os.listdir(OUT)), "files in", OUT)
