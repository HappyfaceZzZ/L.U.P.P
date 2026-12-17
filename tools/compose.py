"""Builds promo images for L.U.P.P from the raw 2x screenshots."""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import sys
RAW = sys.argv[1] if len(sys.argv) > 1 else "raw"
OUT = sys.argv[2] if len(sys.argv) > 2 else "out"
os.makedirs(OUT, exist_ok=True)
# The fonts embedded in the plugin (Resources/fonts), so this works on any machine
FONTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Resources", "fonts")

# Little Red Cabin palette (matches Source/ui/Theme.h)
SAGE = (161, 198, 161)       # A
CORAL = (238, 132, 104)      # B / accent
OCHRE = (234, 195, 100)
INK = (56, 35, 28)
INK_DIM = (125, 102, 86)
BODY = (247, 239, 223)
BODY_HI = (251, 246, 236)
BODY_LINE = (220, 203, 176)
SCREEN = (46, 31, 25)
IVORY = (247, 239, 223)
CYAN, MAGENTA = SAGE, CORAL   # old names used below
TEXT, DIM = INK, INK_DIM

def font(name, size):
    return ImageFont.truetype(f"{FONTS}/{name}.otf", size)

def raw(name):
    return Image.open(f"{RAW}/{name}.png").convert("RGBA")

def background(w, h, glows=None):
    """Flat aluminium body with a thin front-panel line near the top."""
    img = Image.new("RGB", (w, h), BODY)
    return img

def rounded(img, radius):
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, img.size[0] - 1, img.size[1] - 1), radius, fill=255)
    out = img.copy()
    out.putalpha(mask)
    return out

def paste_card(canvas, card, xy, radius=12, shadow=0, border=True):
    """Pastes an image with small rounded corners and a hairline (flat: no shadow)."""
    radius = min(radius, 8)
    card = rounded(card, radius)
    x, y = xy
    canvas.alpha_composite(card, (x, y))
    if border:
        layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle((x, y, x + card.size[0] - 1, y + card.size[1] - 1), radius, outline=BODY_LINE + (255,), width=2)
        canvas.alpha_composite(layer)

def fit(img, width=None, height=None):
    w, h = img.size
    s = (width / w) if width else (height / h)
    return img.resize((int(w * s), int(h * s)), Image.LANCZOS)

def leaf_mark(img, cx, cy, s):
    """The three-leaf mark (same geometry as theme::drawLeafMark)."""
    import math
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    bx, by = cx, cy + s * 0.36
    wide, gap = s * 0.30, s * 0.08
    for colour, angle, length in ((CORAL, -1.12, 0.56), (SAGE, 0.0, 0.62), (OCHRE, 1.12, 0.56)):
        l = s * length
        pts = []
        for i in range(41):     # two quadratic curves: base -> tip -> base
            t = i / 40
            px = 2 * (1 - t) * t * (-wide)
            py = (1 - t) ** 2 * (-gap) + 2 * (1 - t) * t * (-gap - l * 0.5) + t * t * (-gap - l)
            pts.append((px, py))
        for i in range(41):
            t = i / 40
            px = 2 * (1 - t) * t * wide
            py = (1 - t) ** 2 * (-gap - l) + 2 * (1 - t) * t * (-gap - l * 0.5) + t * t * (-gap)
            pts.append((px, py))
        ca, sa = math.cos(angle), math.sin(angle)
        d.polygon([(bx + px * ca - py * sa, by + px * sa + py * ca) for px, py in pts], fill=colour)
    img.alpha_composite(layer)

def logo(d, x, y, size, canvas=None, maker=True):
    """Leaf mark, L.U.P.P. in spaced capitals and the maker underneath."""
    if canvas is not None:
        leaf_mark(canvas, x + size * 0.55, y + size * 0.62, size * 1.25)
        x += size * 1.45
    f = font("Inter-SemiBold", size)
    spacing = size * 0.2
    cx = x
    for ch in "L.U.P.P.":
        d.text((cx, y), ch, font=f, fill=INK)
        cx += d.textlength(ch, font=f) + spacing
    if maker:
        fs = font("Inter-SemiBold", max(10, int(size * 0.36)))
        cx = x + 2
        for ch in "LITTLE RED CABIN":
            d.text((cx, y + size * 1.22), ch, font=fs, fill=INK_DIM)
            cx += d.textlength(ch, font=fs) + fs.size * 0.14

def pill(d, x, y, text, col, f):
    """A dark hardware key with a coloured LED."""
    tw = d.textlength(text, font=f)
    h = f.size * 2.0
    w = tw + f.size * 2.6
    d.rounded_rectangle((x, y, x + w, y + h), 6, fill=INK)
    r = f.size * 0.2
    d.ellipse((x + f.size * 0.8 - r, y + h / 2 - r, x + f.size * 0.8 + r, y + h / 2 + r), fill=col)
    d.text((x + f.size * 1.55, y + h / 2), text, font=f, fill=IVORY, anchor="lm")
    return w

# Crop boxes in the 2x screenshots (2880 x 1880, editor 1440 x 940)
PAGE = (618, 262, 2864, 1446)        # tabs + page
GRAPH = (638, 468, 2848, 1436)       # page without tabs/toolbar
METERS = (638, 1460, 2848, 1776)
LIST = (0, 128, 604, 780)

# ---------------------------------------------------------------------------
# 1. Hero
# ---------------------------------------------------------------------------
W, H = 2560, 1440
c = background(W, H).convert("RGBA")
d = ImageDraw.Draw(c)
logo(d, 140, 300, 120, canvas=c, maker=False)
d.text((146, 480), "LEVEL, UNITY & PRECISION  \u00b7  LITTLE RED CABIN", font=font("Inter-Medium", 28), fill=DIM)
d.text((146, 600), "Reference your mix.", font=font("Inter-SemiBold", 60), fill=TEXT)
d.text((146, 678), "See exactly what to change.", font=font("Inter-SemiBold", 60), fill=TEXT)
fp = font("Inter-SemiBold", 26)
rows = [(("A/B with loudness match", CYAN), ("Band by band compare", MAGENTA)),
        (("Pro-Q style analyser", CYAN), ("Blind test", MAGENTA)),
        (("True peak + streaming preview", CYAN), ("Loops + cues", MAGENTA))]
for r_i, row in enumerate(rows):
    x = 146
    for txt, col in row:
        x += pill(d, x, 800 + r_i * 72, txt, col, fp) + 18
d.text((146, 1110), "VST3  \u00b7  Windows  \u00b7  up to 16 references", font=font("Inter-Medium", 28), fill=DIM)

shot = fit(raw("02_spectrum"), width=1330)
paste_card(c, shot, (W - shot.size[0] - 110, (H - shot.size[1]) // 2 + 10), radius=26, shadow=50)
c.convert("RGB").save(f"{OUT}/LUPP_hero.png")

# ---------------------------------------------------------------------------
# 2. Feature cards
# ---------------------------------------------------------------------------
features = [
    ("feature_compare", "01_compare", PAGE, "Compare", "Seven bands. Tone, width, dynamics and phase.\nA match score and what to do about it, in plain words.", CYAN),
    ("feature_spectrum", "03_spectrum_corridor", GRAPH, "Spectrum", "Your mix against up to four references, or the average\nof all of them. Level matched, Pro-Q style.", MAGENTA),
    ("feature_band", "04_band_solo", GRAPH, "Isolate any band", "Drag across the graph to solo or mute a range.\nA/B inside the band and read B vs A in dB.", CYAN),
    ("feature_playback", "05_playback", PAGE, "Playback", "Cue points, seamless loops and your mix's peaks\non top of the reference waveform.", MAGENTA),
    ("feature_stereo", "07_stereo", PAGE, "Stereo image", "Left/right balance and width per band,\nplus a vectorscope for both sides.", CYAN),
    ("feature_loudness", "09_loudness", PAGE, "Loudness", "Short-term history, true peak, and how Spotify,\nApple Music and YouTube will turn your track.", MAGENTA),
]
W, H = 1920, 1200
for out, src, box, title, sub, accent in features:
    c = background(W, H).convert("RGBA")
    d = ImageDraw.Draw(c)
    d.text((110, 92), title, font=font("Inter-SemiBold", 76), fill=TEXT)
    d.multiline_text((112, 196), sub, font=font("Inter-Regular", 32), fill=DIM, spacing=12)
    logo(d, W - 380, 100, 40, canvas=c)
    crop = raw(src).crop(box)
    card = fit(crop, width=W - 220)
    if card.size[1] > H - 380:
        card = fit(crop, height=H - 380)
    paste_card(c, card, ((W - card.size[0]) // 2, 330), radius=20, shadow=36)
    c.convert("RGB").save(f"{OUT}/LUPP_{out}.png")

# ---------------------------------------------------------------------------
# 3. Blind test card
# ---------------------------------------------------------------------------
c = background(W, H).convert("RGBA")
d = ImageDraw.Draw(c)
d.text((110, 92), "Blind test", font=font("Inter-SemiBold", 76), fill=TEXT)
d.multiline_text((112, 196), "Your mix and the reference hide behind X and Y.\nLevel matched, five rounds. Trust your ears.", font=font("Inter-Regular", 32), fill=DIM, spacing=12)
logo(d, W - 380, 100, 40, canvas=c)
blind = raw("11_blind").crop((638, 272, 2848, 1776))
card = fit(blind, width=1200)
paste_card(c, card, ((W - card.size[0]) // 2, 340), radius=24, shadow=40, border=False)
c.convert("RGB").save(f"{OUT}/LUPP_feature_blindtest.png")

# ---------------------------------------------------------------------------
# 4. Overview grid
# ---------------------------------------------------------------------------
W, H = 2560, 1440
c = background(W, H).convert("RGBA")
d = ImageDraw.Draw(c)
logo(d, 110, 60, 64, canvas=c)
d.text((112, 200), "Seven views of the same question: how does my mix compare?", font=font("Inter-Medium", 34), fill=DIM)
pages = [("01_compare", "Compare"), ("02_spectrum", "Spectrum"), ("05_playback", "Playback"),
         ("06_correlation", "Correlation"), ("08_dynamics", "Dynamics"), ("09_loudness", "Loudness")]
cols, gap = 3, 50
tw = (W - 2 * 110 - (cols - 1) * gap) // cols
for i, (src, label) in enumerate(pages):
    img = fit(raw(src).crop(PAGE), width=tw)
    x = 110 + (i % cols) * (tw + gap)
    y = 270 + (i // cols) * (img.size[1] + 110)
    paste_card(c, img, (x, y), radius=16, shadow=24)
    d.text((x + 4, y + img.size[1] + 24), label, font=font("Inter-SemiBold", 32), fill=TEXT)
c.convert("RGB").save(f"{OUT}/LUPP_overview.png")
print("done")
