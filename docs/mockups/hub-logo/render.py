"""Mock-up: Chained Up Audio Hub centerpiece logo.

Generates a vector SVG (hub-logo.svg), renders it at 2048x2048 via rsvg-convert,
downsamples to hub-logo-1024.png and hub-logo-512.png, and builds the family
comparison sheet (hub-logo-sheet.png).

Run from repo root: python3 docs/mockups/hub-logo/render.py
Needs: rsvg-convert, Pillow
"""
import math
import os
import subprocess
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
OUT = os.path.join(ROOT, 'docs', 'mockups', 'hub-logo')
os.makedirs(OUT, exist_ok=True)


def build_svg() -> str:
    cx, cy = 512.0, 512.0
    R = 450.0       # star tip radius (pierces boldly past the master bezel)
    W = 66.0        # star waist diagonal offset (anchors the plugin family proportions)
    ring_r = 342.0  # master bezel ring radius

    # 8-facet star coordinates
    top = (cx, cy - R)
    right = (cx + R, cy)
    bottom = (cx, cy + R)
    left = (cx - R, cy)
    nw = (cx - W, cy - W)
    ne = (cx + W, cy - W)
    se = (cx + W, cy + W)
    sw = (cx - W, cy + W)

    def pts(*ps):
        return ' '.join(f'{x:.1f},{y:.1f}' for x, y in ps)

    # 4 faceted diamond studs seated on the inner bezel track at the diagonals (45/135/225/315)
    # No clock ticks (keeps Chronoz distinct as the time/dial variation).
    diag_nodes_svg = []
    track_r = 308.0
    for deg in (45, 135, 225, 315):
        rad = math.radians(deg)
        x = cx + track_r * math.cos(rad)
        y = cy + track_r * math.sin(rad)
        d = 9.5
        diag_nodes_svg.append(
            f'<polygon points="{x:.1f},{y-d:.1f} {x+d:.1f},{y:.1f} {x:.1f},{y+d:.1f} {x-d:.1f},{y:.1f}" '
            f'fill="url(#tickGrad)" stroke="#1B1628" stroke-width="1.8"/>'
        )

    # Subtle outer architectural arcs framing the 4 quadrants of the master bezel
    crown_arcs = []
    for base_deg in (0, 90, 180, 270):
        a1 = math.radians(base_deg + 14)
        a2 = math.radians(base_deg + 76)
        rr = 370.0
        x1, y1 = cx + rr * math.cos(a1), cy + rr * math.sin(a1)
        x2, y2 = cx + rr * math.cos(a2), cy + rr * math.sin(a2)
        crown_arcs.append(
            f'<path d="M {x1:.1f},{y1:.1f} A {rr:.1f},{rr:.1f} 0 0 1 {x2:.1f},{y2:.1f}" '
            f'fill="none" stroke="url(#bezelRim)" stroke-width="2.6" stroke-linecap="round" opacity="0.48"/>'
        )

    # Cardinal collar brackets where the 4 star arms pierce the master bezel (echoing cu-seal.png)
    collars_svg = []
    for deg in (0, 90, 180, 270):
        collars_svg.append(f'''
        <g transform="rotate({deg} {cx:.0f} {cy:.0f})">
          <polygon points="{cx - 46:.1f},{cy - ring_r + 12:.1f} {cx:.1f},{cy - ring_r - 24:.1f} {cx + 46:.1f},{cy - ring_r + 12:.1f} {cx + 30:.1f},{cy - ring_r + 16:.1f} {cx:.1f},{cy - ring_r - 8:.1f} {cx - 30:.1f},{cy - ring_r + 16:.1f}"
                   fill="url(#bezelBody)" stroke="#151220" stroke-width="2"/>
        </g>''')

    # Two bold interlocking diagonal chain links (SW to NE, -45 deg).
    # Using userSpaceOnUse metallic gradients so lighting matches the top-left studio key light.
    def link_group(tx: float, gid: str) -> str:
        w = 274
        h = 148
        rx = 74
        x = tx - w / 2
        y = -h / 2
        return f'''
        <g id="{gid}" transform="translate({cx:.0f},{cy:.0f}) rotate(-45)">
          <!-- Deep cast recess -->
          <rect x="{x:.1f}" y="{y:.1f}" width="{w}" height="{h}" rx="{rx}" ry="{rx}"
                fill="none" stroke="#141020" stroke-width="48"/>
          <!-- Outer chamfer rim -->
          <rect x="{x:.1f}" y="{y:.1f}" width="{w}" height="{h}" rx="{rx}" ry="{rx}"
                fill="none" stroke="#3B2F5A" stroke-width="40"/>
          <!-- Main brushed lavender-chrome link body -->
          <rect x="{x:.1f}" y="{y:.1f}" width="{w}" height="{h}" rx="{rx}" ry="{rx}"
                fill="none" stroke="url(#chainBodyWorld)" stroke-width="32"/>
          <!-- Machined specular ridge -->
          <rect x="{x:.1f}" y="{y:.1f}" width="{w}" height="{h}" rx="{rx}" ry="{rx}"
                fill="none" stroke="url(#chainSpecWorld)" stroke-width="12"/>
          <!-- Crisp inner hairline highlight -->
          <rect x="{x:.1f}" y="{y:.1f}" width="{w}" height="{h}" rx="{rx}" ry="{rx}"
                fill="none" stroke="#F8F5FF" stroke-width="2.2" opacity="0.52"/>
        </g>'''

    svg = f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <defs>
    <!-- Tile background matching the obsidian plugin tiles -->
    <linearGradient id="tileBg" x1="12%" y1="4%" x2="88%" y2="96%">
      <stop offset="0%" stop-color="#191822"/>
      <stop offset="48%" stop-color="#111116"/>
      <stop offset="100%" stop-color="#0A0A0E"/>
    </linearGradient>

    <linearGradient id="tileRim" x1="15%" y1="0%" x2="85%" y2="100%">
      <stop offset="0%" stop-color="#706492" stop-opacity="0.62"/>
      <stop offset="42%" stop-color="#3C3650" stop-opacity="0.34"/>
      <stop offset="100%" stop-color="#1A1824" stop-opacity="0.68"/>
    </linearGradient>

    <!-- Atmospheric Hub energy behind the emblem -->
    <radialGradient id="hubAura" cx="50%" cy="50%" r="48%">
      <stop offset="0%" stop-color="#B07BFF" stop-opacity="0.30"/>
      <stop offset="34%" stop-color="#6B4CE6" stop-opacity="0.20"/>
      <stop offset="68%" stop-color="#2D1E58" stop-opacity="0.10"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>

    <!-- Subtle warm sunset heart glow (the Hub's unique warm signature) -->
    <radialGradient id="sunsetAura" cx="50%" cy="50%" r="28%">
      <stop offset="0%" stop-color="#FFB36B" stop-opacity="0.42"/>
      <stop offset="38%" stop-color="#FF6BB5" stop-opacity="0.22"/>
      <stop offset="72%" stop-color="#8A5CFF" stop-opacity="0.08"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>

    <!-- Outer master bezel gradients (consistent top-left studio light) -->
    <linearGradient id="bezelBody" gradientUnits="userSpaceOnUse" x1="180" y1="160" x2="844" y2="864">
      <stop offset="0%" stop-color="#EAE3FA"/>
      <stop offset="28%" stop-color="#A591D4"/>
      <stop offset="62%" stop-color="#5C4D84"/>
      <stop offset="100%" stop-color="#2F2648"/>
    </linearGradient>

    <linearGradient id="bezelRim" gradientUnits="userSpaceOnUse" x1="160" y1="140" x2="864" y2="884">
      <stop offset="0%" stop-color="#FFFFFF" stop-opacity="0.95"/>
      <stop offset="36%" stop-color="#CEBDF2" stop-opacity="0.68"/>
      <stop offset="70%" stop-color="#6A5894" stop-opacity="0.46"/>
      <stop offset="100%" stop-color="#2A2240" stop-opacity="0.72"/>
    </linearGradient>

    <linearGradient id="bezelInnerShade" gradientUnits="userSpaceOnUse" x1="840" y1="840" x2="180" y2="180">
      <stop offset="0%" stop-color="#BCA8EA" stop-opacity="0.52"/>
      <stop offset="50%" stop-color="#3E335A" stop-opacity="0.68"/>
      <stop offset="100%" stop-color="#14111E" stop-opacity="0.88"/>
    </linearGradient>

    <linearGradient id="tickGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#FFFFFF"/>
      <stop offset="100%" stop-color="#967ECE"/>
    </linearGradient>

    <!-- Chain link metallic gradients in rotated local coords (-45 deg): top-left of tile is local (0, -1), bottom-right is (0, +1) -->
    <linearGradient id="chainBodyWorld" gradientUnits="userSpaceOnUse" x1="20" y1="-180" x2="-20" y2="180">
      <stop offset="0%" stop-color="#F6F2FE"/>
      <stop offset="30%" stop-color="#CFC0F2"/>
      <stop offset="60%" stop-color="#8F78C4"/>
      <stop offset="88%" stop-color="#54437E"/>
      <stop offset="100%" stop-color="#7B67AC"/>
    </linearGradient>

    <linearGradient id="chainSpecWorld" gradientUnits="userSpaceOnUse" x1="20" y1="-180" x2="-20" y2="180">
      <stop offset="0%" stop-color="#FFFFFF" stop-opacity="0.86"/>
      <stop offset="42%" stop-color="#E2D6FA" stop-opacity="0.42"/>
      <stop offset="74%" stop-color="#5A4884" stop-opacity="0.06"/>
      <stop offset="100%" stop-color="#CBB9F0" stop-opacity="0.32"/>
    </linearGradient>

    <!-- 8-Facet Star Gradients (exact top-left key light matching umbra/quazar/vaultz) -->
    <linearGradient id="fTopL" x1="50%" y1="0%" x2="50%" y2="100%">
      <stop offset="0%" stop-color="#FFFFFF"/>
      <stop offset="55%" stop-color="#F4EFFC"/>
      <stop offset="100%" stop-color="#E4DBF6"/>
    </linearGradient>
    <linearGradient id="fTopR" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#CDBCF0"/>
      <stop offset="60%" stop-color="#B199E2"/>
      <stop offset="100%" stop-color="#967CD0"/>
    </linearGradient>
    <linearGradient id="fRightT" x1="0%" y1="50%" x2="100%" y2="50%">
      <stop offset="0%" stop-color="#F5F0FD"/>
      <stop offset="60%" stop-color="#EAE2F9"/>
      <stop offset="100%" stop-color="#DCD0F3"/>
    </linearGradient>
    <linearGradient id="fRightB" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#B9A2E6"/>
      <stop offset="55%" stop-color="#9B80D4"/>
      <stop offset="100%" stop-color="#7B61B4"/>
    </linearGradient>
    <linearGradient id="fBotL" x1="50%" y1="0%" x2="50%" y2="100%">
      <stop offset="0%" stop-color="#CEC0EA"/>
      <stop offset="55%" stop-color="#B4A2DA"/>
      <stop offset="100%" stop-color="#9581C2"/>
    </linearGradient>
    <linearGradient id="fBotR" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#6F5E94"/>
      <stop offset="55%" stop-color="#524372"/>
      <stop offset="100%" stop-color="#382C52"/>
    </linearGradient>
    <linearGradient id="fLeftT" x1="100%" y1="50%" x2="0%" y2="50%">
      <stop offset="0%" stop-color="#F6F2FE"/>
      <stop offset="60%" stop-color="#E9E0F9"/>
      <stop offset="100%" stop-color="#DACDF3"/>
    </linearGradient>
    <linearGradient id="fLeftB" x1="100%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#A890D8"/>
      <stop offset="55%" stop-color="#8B72C2"/>
      <stop offset="100%" stop-color="#6D55A4"/>
    </linearGradient>

    <!-- Radiant Hub Nexus Core (warm sunset-rose spark seamlessly emanating from the crystal center) -->
    <radialGradient id="coreHalo" cx="50%" cy="50%" r="50%">
      <stop offset="0%" stop-color="#FFFDF8" stop-opacity="1"/>
      <stop offset="15%" stop-color="#FFD29D" stop-opacity="0.92"/>
      <stop offset="38%" stop-color="#FF74B8" stop-opacity="0.56"/>
      <stop offset="68%" stop-color="#9B6BFF" stop-opacity="0.20"/>
      <stop offset="100%" stop-color="#9B6BFF" stop-opacity="0"/>
    </radialGradient>

    <radialGradient id="coreFlare" cx="50%" cy="50%" r="50%">
      <stop offset="0%" stop-color="#FFFFFF" stop-opacity="0.95"/>
      <stop offset="45%" stop-color="#FFE0BC" stop-opacity="0.55"/>
      <stop offset="100%" stop-color="#FF74B8" stop-opacity="0"/>
    </radialGradient>

    <!-- Filters -->
    <filter id="ringShadow" x="-20%" y="-20%" width="140%" height="140%">
      <feDropShadow dx="0" dy="10" stdDeviation="16" flood-color="#05040A" flood-opacity="0.78"/>
    </filter>

    <filter id="chainShadow" x="-25%" y="-25%" width="150%" height="150%">
      <feDropShadow dx="8" dy="14" stdDeviation="14" flood-color="#040308" flood-opacity="0.82"/>
    </filter>

    <filter id="starShadow" x="-25%" y="-25%" width="150%" height="150%">
      <feDropShadow dx="16" dy="20" stdDeviation="15" flood-color="#040308" flood-opacity="0.86"/>
    </filter>

    <filter id="softGlow" x="-60%" y="-60%" width="220%" height="220%">
      <feGaussianBlur stdDeviation="8"/>
    </filter>

    <!-- Tile clip path -->
    <clipPath id="tileClip">
      <rect x="6" y="6" width="1012" height="1012" rx="228" ry="228"/>
    </clipPath>
  </defs>

  <!-- 1. Obsidian Tile -->
  <g clip-path="url(#tileClip)">
    <rect x="0" y="0" width="1024" height="1024" fill="url(#tileBg)"/>

    <!-- Subtle radial energy aura -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="490" fill="url(#hubAura)"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="285" fill="url(#sunsetAura)"/>

    <!-- 2. Master Bezel Ring & Cardinal Mounts (the Hub chassis) -->
    <g filter="url(#ringShadow)">
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{ring_r:.0f}" fill="none" stroke="#14111F" stroke-width="28"/>
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{ring_r:.0f}" fill="none" stroke="url(#bezelBody)" stroke-width="20"/>
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{ring_r + 9.5:.1f}" fill="none" stroke="url(#bezelRim)" stroke-width="2.4"/>
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{ring_r - 9.5:.1f}" fill="none" stroke="url(#bezelInnerShade)" stroke-width="2.4"/>
      {''.join(collars_svg)}
    </g>

    <!-- Inner recessed precision ring & 4 diagonal faceted studs -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="308" fill="none" stroke="#9B88C8" stroke-width="1.8" opacity="0.26"/>
    {''.join(diag_nodes_svg)}
    {''.join(crown_arcs)}

    <!-- 3. Interlocking Diagonal Chain Links (the "Chained Up" clasp weaving through the hub) -->
    <g filter="url(#chainShadow)">
      {link_group(-118, 'linkSW')}
      {link_group(118, 'linkNE')}
    </g>

    <!-- 4. Master 4-Point Faceted Star (exact parent geometry of all 11 plugins) -->
    <g filter="url(#starShadow)">
      <!-- Top arm -->
      <polygon points="{pts((cx, cy), top, nw)}" fill="url(#fTopL)"/>
      <polygon points="{pts((cx, cy), top, ne)}" fill="url(#fTopR)"/>
      <!-- Right arm -->
      <polygon points="{pts((cx, cy), right, ne)}" fill="url(#fRightT)"/>
      <polygon points="{pts((cx, cy), right, se)}" fill="url(#fRightB)"/>
      <!-- Bottom arm -->
      <polygon points="{pts((cx, cy), bottom, sw)}" fill="url(#fBotL)"/>
      <polygon points="{pts((cx, cy), bottom, se)}" fill="url(#fBotR)"/>
      <!-- Left arm -->
      <polygon points="{pts((cx, cy), left, nw)}" fill="url(#fLeftT)"/>
      <polygon points="{pts((cx, cy), left, sw)}" fill="url(#fLeftB)"/>

      <!-- Crisp machined spine highlights -->
      <line x1="{cx:.1f}" y1="{cy - R + 2:.1f}" x2="{cx:.1f}" y2="{cy:.1f}" stroke="#FFFFFF" stroke-width="1.6" opacity="0.88"/>
      <line x1="{cx - R + 2:.1f}" y1="{cy:.1f}" x2="{cx:.1f}" y2="{cy:.1f}" stroke="#FFFFFF" stroke-width="1.4" opacity="0.74"/>
      <line x1="{cx:.1f}" y1="{cy:.1f}" x2="{cx + R - 2:.1f}" y2="{cy:.1f}" stroke="#EFE8FC" stroke-width="1.2" opacity="0.52"/>
      <line x1="{cx:.1f}" y1="{cy:.1f}" x2="{cx:.1f}" y2="{cy + R - 2:.1f}" stroke="#443662" stroke-width="1.2" opacity="0.65"/>
    </g>

    <!-- 5. Radiant Hub Nexus Core (warm sunset-rose light emanating from inside the crystal vertex) -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="98" fill="url(#coreHalo)"/>
    <!-- Delicate 4-point internal flare along the star ridges -->
    <polygon points="{cx:.1f},{cy-42:.1f} {cx+8:.1f},{cy-8:.1f} {cx+42:.1f},{cy:.1f} {cx+8:.1f},{cy+8:.1f} {cx:.1f},{cy+42:.1f} {cx-8:.1f},{cy+8:.1f} {cx-42:.1f},{cy:.1f} {cx-8:.1f},{cy-8:.1f}"
             fill="url(#coreFlare)" opacity="0.92"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="11" fill="#FFF8EE" filter="url(#softGlow)" opacity="0.92"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="5.5" fill="#FFFFFF"/>
  </g>

  <!-- Crisp outer tile rim -->
  <rect x="7" y="7" width="1010" height="1010" rx="227" ry="227"
        fill="none" stroke="url(#tileRim)" stroke-width="2.6"/>
</svg>
'''
    return svg


def render():
    svg_path = os.path.join(OUT, 'hub-logo.svg')
    raw_2048 = os.path.join(OUT, '_hub-logo-2048.png')
    with open(svg_path, 'w') as f:
        f.write(build_svg())

    subprocess.run(
        ['rsvg-convert', '-w', '2048', '-h', '2048', svg_path, '-o', raw_2048],
        check=True,
    )

    icon = Image.open(raw_2048).convert('RGBA')
    for size in (1024, 512):
        icon.resize((size, size), Image.LANCZOS).save(os.path.join(OUT, f'hub-logo-{size}.png'))
    os.remove(raw_2048)

    # Context sheet: Hub centerpiece above the 11 plug-in variations + real-size README strip
    names = [
        'umbra', 'tranzit', 'eclipze', 'quazar', 'fuzion', 'implozion',
        'pryzm', 'starburzt', 'seizmic', 'chronoz', 'vaultz',
    ]
    W, H = 1480, 860
    sheet = Image.new('RGBA', (W, H), (22, 16, 30, 255))
    dr = ImageDraw.Draw(sheet)

    big = icon.resize((320, 320), Image.LANCZOS)
    sheet.alpha_composite(big, ((W - 320) // 2, 42))

    font_title = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial Bold.ttf', 22)
    font_sub = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', 13)
    font_lbl = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', 12)

    t = 'CHAINED UP AUDIO HUB'
    dr.text(((W - dr.textlength(t, font=font_title)) / 2, 378), t, font=font_title, fill=(240, 236, 248, 255))
    sub = 'CENTERPIECE MASTER MARK  •  PLUG-INS AS VARIATIONS'
    dr.text(((W - dr.textlength(sub, font=font_sub)) / 2, 408), sub, font=font_sub, fill=(166, 152, 194, 255))

    x0 = (W - (len(names) * 118 - 22)) // 2
    first_cx = x0 + 48
    last_cx = x0 + (len(names) - 1) * 118 + 48
    dr.line([(W // 2, 434), (W // 2, 456)], fill=(120, 104, 156, 140), width=2)
    dr.line([(first_cx, 456), (last_cx, 456)], fill=(120, 104, 156, 110), width=2)

    for i, n in enumerate(names):
        ic = Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA').resize((96, 96), Image.LANCZOS)
        x = x0 + i * 118
        dr.line([(x + 48, 456), (x + 48, 474)], fill=(120, 104, 156, 95), width=1)
        sheet.alpha_composite(ic, (x, 478))
        dr.text((x + (96 - dr.textlength(n.upper(), font=font_lbl)) / 2, 584), n.upper(), font=font_lbl, fill=(190, 182, 208, 255))

    # README strip at 64px (real size)
    lbl64 = 'README STRIP (64 PX)'
    dr.text(((W - dr.textlength(lbl64, font=font_lbl)) / 2, 636), lbl64, font=font_lbl, fill=(138, 126, 162, 255))
    strip_y = 660
    for i, n in enumerate(['HUB'] + names):
        src = icon if n == 'HUB' else Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA')
        sheet.alpha_composite(src.resize((64, 64), Image.LANCZOS), ((W - 12 * 74 + 10) // 2 + i * 74, strip_y))

    # Mini dock/favicon check at 32px
    lbl32 = 'SMALL SIZE CHECK (32 PX)'
    dr.text(((W - dr.textlength(lbl32, font=font_lbl)) / 2, 750), lbl32, font=font_lbl, fill=(138, 126, 162, 255))
    strip32_y = 774
    for i, n in enumerate(['HUB'] + names):
        src = icon if n == 'HUB' else Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA')
        sheet.alpha_composite(src.resize((32, 32), Image.LANCZOS), ((W - 12 * 42 + 10) // 2 + i * 42, strip32_y))

    sheet.convert('RGB').save(os.path.join(OUT, 'hub-logo-sheet.png'))
    print('wrote', OUT)


if __name__ == '__main__':
    render()
