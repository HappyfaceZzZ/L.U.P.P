"""Builds promo images for L.U.P.P from the raw 2x screenshots."""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import sys
RAW = sys.argv[1] if len(sys.argv) > 1 else "raw"
OUT = sys.argv[2] if len(sys.argv) > 2 else "out"
os.makedirs(OUT, exist_ok=True)
FONTS = "/usr/share/fonts/opentype/inter"

# Hi-fi palette (matches Source/ui/Theme.h)
MINT = (159, 227, 200)       # A
ORANGE = (255, 90, 31)       # B / accent
INK = (30, 30, 28)
INK_DIM = (107, 103, 95)
BODY = (218, 216, 210)
BODY_HI = (231, 229, 224)
BODY_LINE = (182, 178, 170)
SCREEN = (20, 21, 19)
CYAN, MAGENTA = MINT, ORANGE   # old names used below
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

def paste_card(canvas, card, xy, radius=12, shadow=30, border=True):
    """Pastes an image with small rounded corners, a soft short shadow and a hairline."""
    radius = min(radius, 12)
    card = rounded(card, radius)
    x, y = xy
    sh = Image.new("RGBA", (card.size[0] + shadow * 4, card.size[1] + shadow * 4), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle((shadow * 2, shadow * 2 + shadow // 3, shadow * 2 + card.size[0], shadow * 2 + shadow // 3 + card.size[1]),
                                         radius, fill=(40, 36, 30, 70))
    sh = sh.filter(ImageFilter.GaussianBlur(shadow * 0.7))
    canvas.alpha_composite(sh, (x - shadow * 2, y - shadow * 2))
    canvas.alpha_composite(card, (x, y))
    if border:
        layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle((x, y, x + card.size[0] - 1, y + card.size[1] - 1), radius, outline=BODY_LINE + (255,), width=2)
        canvas.alpha_composite(layer)

def fit(img, width=None, height=None):
    w, h = img.size
    s = (width / w) if width else (height / h)
    return img.resize((int(w * s), int(h * s)), Image.LANCZOS)

def logo(d, x, y, size):
    """Letter-spaced capitals with an orange dot, like a model name on a hi-fi front."""
    f = font("Inter-SemiBold", size)
    spacing = size * 0.22
    cx = x
    for ch in "L.U.P.P":
        d.text((cx, y), ch, font=f, fill=INK)
        cx += d.textlength(ch, font=f) + spacing
    r = size * 0.075
    top = y + d.textbbox((0, 0), "L", font=f)[1]
    d.ellipse((cx - spacing + r * 0.6, top, cx - spacing + r * 2.6, top + 2 * r), fill=ORANGE)

def pill(d, x, y, text, col, f):
    """A dark hardware key with a coloured LED."""
    tw = d.textlength(text, font=f)
    h = f.size * 2.0
    w = tw + f.size * 2.6
    d.rounded_rectangle((x, y, x + w, y + h), 8, fill=INK)
    r = f.size * 0.2
    d.ellipse((x + f.size * 0.8 - r, y + h / 2 - r, x + f.size * 0.8 + r, y + h / 2 + r), fill=col)
    d.text((x + f.size * 1.55, y + h / 2), text, font=f, fill=(237, 234, 227), anchor="lm")
    return w

# Crop boxes in the 2x screenshots (2880 x 1880)
PAGE = (865, 284, 2848, 1436)        # tabs + page
GRAPH = (865, 393, 2848, 1436)       # page without tabs/toolbar
METERS = (865, 1470, 2848, 1774)
LIST = (30, 140, 836, 420)

# ---------------------------------------------------------------------------
# 1. Hero
# ---------------------------------------------------------------------------
W, H = 2560, 1440
c = background(W, H).convert("RGBA")
d = ImageDraw.Draw(c)
logo(d, 140, 300, 150)
d.text((146, 480), "LEVEL, UNITY & PRECISION PLUGIN", font=font("Inter-Medium", 28), fill=DIM)
d.text((146, 600), "Reference your mix.", font=font("InterDisplay-SemiBold", 60), fill=TEXT)
d.text((146, 678), "See exactly what to change.", font=font("InterDisplay-SemiBold", 60), fill=TEXT)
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
    d.text((110, 92), title, font=font("InterDisplay-SemiBold", 76), fill=TEXT)
    d.multiline_text((112, 196), sub, font=font("Inter-Regular", 32), fill=DIM, spacing=12)
    logo(d, W - 330, 110, 46)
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
d.text((110, 92), "Blind test", font=font("InterDisplay-SemiBold", 76), fill=TEXT)
d.multiline_text((112, 196), "Your mix and the reference hide behind X and Y.\nLevel matched, five rounds. Trust your ears.", font=font("Inter-Regular", 32), fill=DIM, spacing=12)
logo(d, W - 330, 110, 46)
blind = raw("11_blind").crop((240, 220, 1560, 1060))
card = fit(blind, width=1200)
paste_card(c, card, ((W - card.size[0]) // 2, 340), radius=24, shadow=40, border=False)
c.convert("RGB").save(f"{OUT}/LUPP_feature_blindtest.png")

# ---------------------------------------------------------------------------
# 4. Overview grid
# ---------------------------------------------------------------------------
W, H = 2560, 1440
c = background(W, H).convert("RGBA")
d = ImageDraw.Draw(c)
logo(d, 110, 70, 80)
d.text((112, 180), "Seven views of the same question: how does my mix compare?", font=font("Inter-Medium", 34), fill=DIM)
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
