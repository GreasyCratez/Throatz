"""The live pictures of Throatz: 3D renders from art3d/ (Blender; the strips are checked in as art3d/mouth/*.png)."""
from functools import lru_cache
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ART = HERE.parent / "art3d" / "mouth"
CREAM = (255, 214, 196)           # live values
GREEN = (176, 244, 128)           # live values on BENT


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def mouth():
    """The mouth, shut to wide open."""
    return Image.open(ART / "live.png").convert("RGBA")


def bent(caption):
    """Stock and bent, with two lines of print on a dark strip at the bottom of both."""
    im = Image.open(ART / "bent.png").convert("RGBA")
    h = im.height // 2
    veil = Image.new("RGBA", im.size)
    d = ImageDraw.Draw(veil)
    for k in (0, 1):
        for y in range(110):
            d.line((0, h * (k + 1) - 1 - y, im.width, h * (k + 1) - 1 - y), fill=(14, 8, 14, int(225 * min(1.0, (110 - y) / 45.0))))
        for n, line in enumerate(caption):
            d.text((im.width / 2, h * (k + 1) - 54 + 29 * n), line, font=font(22, "medium"), fill=(226, 236, 214, 255), anchor="mm")
    im.alpha_composite(veil)
    return im
