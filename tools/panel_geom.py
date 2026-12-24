"""panel_geom.py - where everything sits on Throatz's eight pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart. It needs only panel.py (the parameter contract).

The bake's camera is orthographic and tilted TILT degrees, so a rectangle on the panel stays a rectangle on the screen
and a point of the panel's top lands exactly where it is written here. Only things that stand up shift upwards, by
height * sin(TILT) * PPU pixels (a knob's cap: about 9 px).

The instrument: a dusty rose panel with wine-coloured print between two walnut cheeks. Every Q-Link column is a printed
frame with a dark header tab; in it up to four cells, each a black knob on the left, its name in print and its live value
on a small dark glass. THROAT has the mouth in a window on the left, with the note it hears and the note it sings under
it; BENT has a wide picture on the right.
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
PANEL_Z = 0.42                    # top of the panel over the chassis
CHEEK = 36                        # each wooden cheek, in screen pixels
KNOB = (0.33, 0.37)               # skirt radius and height, in units (1 unit = PPU pixels)
CAP = 0.56                        # the cap's radius, in skirt radii
SWEEP = 270.0                     # a knob's travel in degrees, centred on 12 o'clock

HEADER_Y = 32                     # centre line of the header print
COL_TOP, COL_BOT = 64, 620        # a column's printed frame
TAB_H = 26                        # its header tab
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42                        # a read-out's glass


def columns_x(page):
    """(x of the first column, column width, gap)."""
    return (470, 250, 8) if page == "THROAT" else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    return dict(knob=(x0 + 50, y0 + 66), name=(x0 + 104, y0 + 36), window=(x0 + 100, y0 + 56, x1 - 5, y0 + 56 + WIN_H))


# ---- the pictures ------------------------------------------------------------------------------------------------------
LAMP_FRAME = (44, COL_TOP, 462, COL_BOT)          # THROAT: the mouth
LAMP_GLASS = (62, 104, 444, 504)                  # 382 x 400
NOTE_GLASS = ((62, 546, 246, 600), (260, 546, 444, 600))    # hears, sings
NOTE_NAME = ("HEARS", "SINGS")
WIDE_FRAME = (644, COL_TOP, 1236, COL_BOT)        # BENT
WIDE_GLASS = (662, 104, 1218, 608)                # 556 x 504


def glass(page):
    return LAMP_GLASS if page == "THROAT" else WIDE_GLASS if page == "BENT" else None


PARAMS = panel.params
COLUMNS = dict(panel.pages)

# ---- what is on each page -------------------------------------------------------------------------------------------
SUBTITLE = {
    "THROAT": "voice changer",
    "TUNE": "key, character and time",
    "HARMONY": "three singers who stay in key",
    "DOUBLER": "more of you, a little late",
    "CARRIER": "the synth your voice opens",
    "ROBOTS": "talk box, speech chip, whisper",
    "FX": "in and out",
    "BENT": "say something nice",
}
WINDOW_TITLE = {"THROAT": "THE MOUTH", "BENT": "REV GC-116"}
CAPTION = {"BENT": ["Bend: Stock takes all of it out again.", "Every take stays yours. No promises about the words."]}
PREFIX = ("Dbl ", "Ens ", "Chop ", "Carr ", "Voc ", "Talk ", "Comp ", "Whis ", "In ", "Echo ", "Reverb ", "S1 ", "S2 ", "S3 ", "Sing ")
NAMES = {"dmix": "MIX", "rmix": "MIX", "talk": "TALK BOX", "vrate": "VIB RATE", "link": "LINK", "comp": "COMPUTER", "tspeed": "SPEED", "bshift": "SHIFT", "hiss": "S SOUNDS",
         "dhiss": "S SOUNDS", "hhiss": "S SOUNDS", "cwave": "WAVE", "back": "BACKWARDS"}
ON_PAGE = {("THROAT", "dmix"): "ECHO", ("THROAT", "rmix"): "REVERB"}
ICONS = {}
PAGES = [t[0] for t in panel.TABS]


def short(i, page=""):
    """A cell's printed name drops the column's own word: 'Echo Tone' under ECHO reads 'TONE'."""
    pid = PARAMS[i][0]
    if (page, pid) in ON_PAGE:
        return ON_PAGE[(page, pid)]
    if pid in NAMES:
        return NAMES[pid]
    n = PARAMS[i][1]
    for pre in PREFIX:
        if n.startswith(pre) and len(n) > len(pre):
            n = n[len(pre):]
            break
    return n.upper()


def columns(page):
    """[(caption, frame rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(COLUMNS[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle)."""
    return [q for _, _, col in columns(page) for q in col]

