"""Where each lit screen sits in T_VT_Screens.png (left, top, width, height in pixels) and on its model.

Used by build_subway_pictures.py (draws them), build_room_props.py and build_subway_kit.py (put them on the models).
"""
SIZE = (2048, 1024)
CELL = {"map": (0, 0, 400, 640), "arrow": (410, 0, 280, 420), "stop": (700, 0, 280, 420), "ticket": (0, 650, 560, 374),
        "arcade": (1030, 0, 560, 620), "pc": (1030, 630, 580, 390)}
# room prop: cell, then left, right, bottom, top as fractions of the front view
ON = {"infokiosk": ("map", 0.155, 0.845, 0.39, 0.77), "ticketmachine": ("ticket", 0.17, 0.83, 0.565, 0.765),
      "arcade": ("arcade", 0.11, 0.90, 0.525, 0.815), "desk": ("pc", 0.41, 0.59, 0.70, 0.93)}


def uv(cell):
    x, y, w, h = CELL[cell]
    return x / SIZE[0], 1 - (y + h) / SIZE[1], (x + w) / SIZE[0], 1 - y / SIZE[1]
