"""Mock-up: Chained Up Audio Hub centerpiece logo (master star held by a chain ring).
Run from repo root: python3 docs/mockups/hub-logo/render.py   (needs Pillow)
"""
import math, os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
OUT = os.path.join(ROOT, 'docs', 'mockups', 'hub-logo')
S = 2048  # supersampled canvas, downsampled at the end
c = S / 2

def lerp(a, b, t): return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))

def tile():
    """Same graphite rounded tile as the plug-in icons (full-bleed)."""
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    grad = Image.new('RGBA', (S, S))
    gd = ImageDraw.Draw(grad)
    for y in range(S):
        gd.line([(0, y), (S, y)], fill=lerp((27, 26, 34, 255), (12, 12, 16, 255), y / S))
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([8, 8, S - 8, S - 8], radius=int(S * 0.2), fill=255)
    im.paste(grad, (0, 0), mask)
    ImageDraw.Draw(im).rounded_rectangle([8, 8, S - 8, S - 8], radius=int(S * 0.2), outline=(60, 58, 74, 255), width=6)
    return im, mask

def glow(im, mask):
    """Sunset core: the Hub's signature, the one warm thing in the suite."""
    g = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(g)
    for r, col in ((S * 0.36, (122, 92, 255, 70)), (S * 0.24, (255, 111, 181, 90)), (S * 0.12, (255, 162, 77, 110))):
        d.ellipse([c - r, c - r, c + r, c + r], fill=col)
    g = g.filter(ImageFilter.GaussianBlur(S * 0.06))
    clipped = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    clipped.paste(g, (0, 0), mask)
    im.alpha_composite(clipped)

def stadium(cx, cy, length, width, angle, stroke, fill):
    """Chain link: rounded slot outline, rotated."""
    pts = []
    r = width / 2
    half = length / 2 - r
    for ox, base in ((half, -math.pi / 2), (-half, math.pi / 2)):
        for k in range(25):
            a = base + math.pi * k / 24
            pts.append((ox + r * math.cos(a), r * math.sin(a)))
    ca, sa = math.cos(angle), math.sin(angle)
    return [(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in pts]

def chain_ring(im, radius, links):
    d = ImageDraw.Draw(im)
    for i in range(links):
        a = 2 * math.pi * i / links + math.pi / links  # offset so links sit between the star arms
        x, y = c + radius * math.cos(a), c + radius * math.sin(a)
        tang = a + math.pi / 2
        L = 2 * math.pi * radius / links * 1.3
        if i % 2 == 0:  # face-on link
            poly = stadium(x, y, L, L * 0.5, tang, 0, 0)
            d.line(poly + [poly[0]], fill=(30, 26, 40, 255), width=int(S * 0.034), joint='curve')
            d.line(poly + [poly[0]], fill=(196, 180, 236, 255), width=int(S * 0.022), joint='curve')
        else:  # edge-on link
            poly = stadium(x, y, L, S * 0.03, tang, 0, 0)
            d.polygon(poly, fill=(30, 26, 40, 255))
            poly = stadium(x, y, L * 0.96, S * 0.016, tang, 0, 0)
            d.polygon(poly, fill=(162, 136, 227, 255))

def star(im, R, waist):
    """Faceted 4-point star, same construction and lighting as the plug-in stars."""
    d = ImageDraw.Draw(im)
    light, mid, dark, bone = (244, 240, 250, 255), (162, 136, 227, 255), (92, 80, 118, 255), (214, 204, 236, 255)
    arms = [((0, -1), light, mid), ((1, 0), light, mid), ((0, 1), bone, dark), ((-1, 0), mid, light)]
    for (dx, dy), ca, cb in arms:
        tip = (c + dx * R, c + dy * R)
        px, py = -dy, dx
        w1 = (c + (dx + px) * waist, c + (dy + py) * waist)
        w2 = (c + (dx - px) * waist, c + (dy - py) * waist)
        d.polygon([(c, c), tip, w1], fill=ca)
        d.polygon([(c, c), tip, w2], fill=cb)
    # shadow of the star on the tile, like the plug-in icons
    return im

def hub_icon():
    im, mask = tile()
    glow(im, mask)
    sh = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    star(sh, S * 0.44, S * 0.042)
    sh = sh.filter(ImageFilter.GaussianBlur(S * 0.012))
    sh.putalpha(sh.split()[3].point(lambda v: v * 0.5))
    chain_ring(im, S * 0.25, 8)
    im.alpha_composite(Image.composite(Image.new('RGBA', (S, S), (0, 0, 0, 160)), Image.new('RGBA', (S, S), (0, 0, 0, 0)), sh.split()[3]), (int(S * 0.02), int(S * 0.025)))
    star(im, S * 0.44, S * 0.042)
    # sunset spark in the core where every plug-in's star meets
    sp = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(sp).ellipse([c - S * 0.03, c - S * 0.03, c + S * 0.03, c + S * 0.03], fill=(255, 200, 150, 255))
    im.alpha_composite(sp.filter(ImageFilter.GaussianBlur(S * 0.012)))
    return im

icon = hub_icon()
for size in (1024, 512):
    icon.resize((size, size), Image.LANCZOS).save(os.path.join(OUT, f'hub-logo-{size}.png'))

# context sheet: new Hub icon as the centerpiece above the plug-in family
names = ['umbra', 'tranzit', 'eclipze', 'quazar', 'fuzion', 'implozion', 'pryzm', 'starburzt', 'seizmic', 'chronoz', 'vaultz']
W, H = 1400, 760
sheet = Image.new('RGBA', (W, H), (25, 17, 34, 255))
big = icon.resize((300, 300), Image.LANCZOS)
sheet.alpha_composite(big, ((W - 300) // 2, 50))
font = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', 22)
small = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', 13)
dr = ImageDraw.Draw(sheet)
t = 'CHAINED UP AUDIO HUB'
dr.text(((W - dr.textlength(t, font=font)) / 2, 370), t, font=font, fill=(236, 232, 244, 255))
x0 = (W - (len(names) * 112 - 16)) // 2
for i, n in enumerate(names):
    ic = Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA').resize((96, 96), Image.LANCZOS)
    x = x0 + i * 112
    sheet.alpha_composite(ic, (x, 470))
    dr.text((x + (96 - dr.textlength(n.upper(), font=small)) / 2, 576), n.upper(), font=small, fill=(190, 182, 204, 255))
# README strip at real size (64px), new Hub first
strip_y = 640
for i, n in enumerate(['HUB'] + names):
    src = icon if n == 'HUB' else Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA')
    sheet.alpha_composite(src.resize((64, 64), Image.LANCZOS), ((W - 12 * 72 + 8) // 2 + i * 72, strip_y))
sheet.convert('RGB').save(os.path.join(OUT, 'hub-logo-sheet.png'))
print('wrote', OUT)
