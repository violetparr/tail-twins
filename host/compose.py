"""Turn the harness output (PPM + text commands) into preview PNGs that look
like a 3DS: top screen stacked over the bottom screen."""
import glob, os, sys
from PIL import Image, ImageDraw, ImageFont

SS = 2
GLYPHS = {"": "(A)", "": "(X)", "": "(Y)", "": "L", "": "R", "": "(O)"}
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"

def draw_text(img, path):
    d = ImageDraw.Draw(img)
    for line in open(path, encoding="utf-8"):
        x, y, scale, col, flags, s = line.rstrip("\n").split("\t", 5)
        x, y, scale, col, flags = float(x) * SS, float(y) * SS, float(scale), int(col), int(flags)
        for k, v in GLYPHS.items():
            s = s.replace(k, v)
        font = ImageFont.truetype(FONT, max(6, int(scale * 26 * SS)))
        rgba = (col & 255, (col >> 8) & 255, (col >> 16) & 255, (col >> 24) & 255)
        l, t, r, b = d.textbbox((0, 0), s, font=font)
        w, h = r - l, b - t
        if flags & 3 == 1: x -= w / 2
        elif flags & 3 == 2: x -= w
        if flags & 4: y -= h / 2 + t
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).text((x, y), s, font=font, fill=rgba)
        img.alpha_composite(layer)

def main(folder):
    for top in sorted(glob.glob(os.path.join(folder, "*_top.ppm"))):
        base = top[:-8]
        t = Image.open(top).convert("RGBA"); draw_text(t, base + "_top.txt")
        b = Image.open(base + "_bot.ppm").convert("RGBA"); draw_text(b, base + "_bot.txt")
        out = Image.new("RGBA", (t.width + 40, t.height + b.height + 50), (24, 24, 30, 255))
        out.paste(t, (20, 20))
        out.paste(b, (20 + (t.width - b.width) // 2, t.height + 30))
        out.convert("RGB").save(base + ".png")
        print("wrote", base + ".png")

if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "frames")
