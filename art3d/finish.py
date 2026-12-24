"""The film strips of the mouth, from the renders in art3d/work/ (sh art3d/render.sh):   python art3d/finish.py

  art3d/mouth/live.png   twelve frames, shut to wide open (THROAT; follows how loud the voice is)
  art3d/mouth/bent.png   two frames, stock and bent (BENT)
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
import numpy as np
HERE = Path(__file__).resolve().parent


def shade(im):
    """Soft dark edges, as if the picture sat a little behind the glass."""
    w, h = im.size
    m = Image.new("L", (w, h), 0); ImageDraw.Draw(m).rounded_rectangle((10, 10, w - 11, h - 11), 26, fill=255)
    a = np.asarray(m.filter(ImageFilter.GaussianBlur(16)), np.float32)[..., None] / 255
    return Image.fromarray(np.clip(np.asarray(im, np.float32) * (0.45 + 0.55 * a) + 0.5, 0, 255).astype(np.uint8))


def deep(im):
    """The bent throat: bright at the lips, black far down, like a light that comes from the teeth."""
    a = np.asarray(im, np.float32); h, w = a.shape[:2]
    y, x = np.mgrid[0:h, 0:w]
    r = np.hypot((x - 0.5 * w) / (0.27 * w), (y - 0.495 * h) / (0.125 * h))
    green = np.clip((a[..., 1] - np.maximum(a[..., 0], a[..., 2]) - 18) / 40, 0, 1) * (r < 1.25)
    k = np.clip(0.10 + 1.15 * np.clip(r, 0, 1.2) ** 1.7, 0, 1.35)
    return Image.fromarray(np.clip(a * (1 - green[..., None] * (1 - k[..., None])), 0, 255).astype(np.uint8))


for name, files, size in (("live", ["live_%02d.png" % k for k in range(12)], (382, 400)), ("bent", ["bent_0.png", "bent_1.png"], (556, 504))):
    out = Image.new("RGB", (size[0], size[1] * len(files)))
    for k, f in enumerate(files):
        im = Image.open(HERE / "work" / f).convert("RGB").resize(size, Image.LANCZOS)
        out.paste(shade(deep(im) if f == "bent_1.png" else im), (0, k * size[1]))
    (HERE / "mouth").mkdir(exist_ok=True)
    out.save(HERE / "mouth" / (name + ".png"), optimize=True)
    print(name, out.size)
