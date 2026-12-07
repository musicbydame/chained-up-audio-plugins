"""Mock-ups (v3): Bold, sculptural 3D celestial/artifact designs for UMBRA, TRANZIT,
and ECLIPZE — built to stand shoulder-to-shoulder with IMPLOZION, PRYZM, STARBURZT,
and VAULTZ as variations of the Hub centerpiece.

Run from repo root: python3 docs/mockups/plugin-icons-v2/render.py
Needs: rsvg-convert, Pillow
"""
import math
import os
import subprocess
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
OUT = os.path.join(ROOT, 'docs', 'mockups', 'plugin-icons-v2')
os.makedirs(OUT, exist_ok=True)


def shared_defs() -> str:
    return '''
    <linearGradient id="tileBg" x1="12%" y1="4%" x2="88%" y2="96%">
      <stop offset="0%" stop-color="#14141A"/>
      <stop offset="55%" stop-color="#101014"/>
      <stop offset="100%" stop-color="#0B0B0F"/>
    </linearGradient>

    <!-- 8-Facet Star Gradients (exact family DNA matching QUAZAR/STARBURZT/VAULTZ) -->
    <linearGradient id="fTopL" x1="50%" y1="0%" x2="50%" y2="100%">
      <stop offset="0%" stop-color="#FFFFFF"/>
      <stop offset="55%" stop-color="#F4EFFC"/>
      <stop offset="100%" stop-color="#E3DAF5"/>
    </linearGradient>
    <linearGradient id="fTopR" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#CDBCF0"/>
      <stop offset="60%" stop-color="#B098E2"/>
      <stop offset="100%" stop-color="#947ACE"/>
    </linearGradient>
    <linearGradient id="fRightT" x1="0%" y1="50%" x2="100%" y2="50%">
      <stop offset="0%" stop-color="#F5F0FD"/>
      <stop offset="60%" stop-color="#EAE2F9"/>
      <stop offset="100%" stop-color="#DBD0F3"/>
    </linearGradient>
    <linearGradient id="fRightB" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#B8A1E6"/>
      <stop offset="55%" stop-color="#997FD2"/>
      <stop offset="100%" stop-color="#795FB2"/>
    </linearGradient>
    <linearGradient id="fBotL" x1="50%" y1="0%" x2="50%" y2="100%">
      <stop offset="0%" stop-color="#CEC0EA"/>
      <stop offset="55%" stop-color="#B3A1D9"/>
      <stop offset="100%" stop-color="#9480C1"/>
    </linearGradient>
    <linearGradient id="fBotR" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#6E5D92"/>
      <stop offset="55%" stop-color="#514270"/>
      <stop offset="100%" stop-color="#372B50"/>
    </linearGradient>
    <linearGradient id="fLeftT" x1="100%" y1="50%" x2="0%" y2="50%">
      <stop offset="0%" stop-color="#F6F2FE"/>
      <stop offset="60%" stop-color="#E8DFF9"/>
      <stop offset="100%" stop-color="#D9CCF3"/>
    </linearGradient>
    <linearGradient id="fLeftB" x1="100%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#A78FD7"/>
      <stop offset="55%" stop-color="#8A71C1"/>
      <stop offset="100%" stop-color="#6C54A2"/>
    </linearGradient>

    <radialGradient id="coolCore" cx="50%" cy="50%" r="50%">
      <stop offset="0%" stop-color="#FFFFFF" stop-opacity="0.98"/>
      <stop offset="28%" stop-color="#E7D8FF" stop-opacity="0.65"/>
      <stop offset="65%" stop-color="#9B7BE8" stop-opacity="0.22"/>
      <stop offset="100%" stop-color="#9B7BE8" stop-opacity="0"/>
    </radialGradient>

    <filter id="starShadow" x="-25%" y="-25%" width="150%" height="150%">
      <feDropShadow dx="14" dy="18" stdDeviation="14" flood-color="#030207" flood-opacity="0.88"/>
    </filter>
    <filter id="deepShadow" x="-30%" y="-30%" width="160%" height="160%">
      <feDropShadow dx="0" dy="10" stdDeviation="18" flood-color="#020106" flood-opacity="0.92"/>
    </filter>
    <filter id="glowWide" x="-50%" y="-50%" width="200%" height="200%">
      <feGaussianBlur stdDeviation="18"/>
    </filter>
    <filter id="glowSoft" x="-40%" y="-40%" width="180%" height="180%">
      <feGaussianBlur stdDeviation="9"/>
    </filter>
    <filter id="glowTight" x="-40%" y="-40%" width="180%" height="180%">
      <feGaussianBlur stdDeviation="4"/>
    </filter>

    <clipPath id="tileClip">
      <rect x="6" y="6" width="1012" height="1012" rx="228" ry="228"/>
    </clipPath>
'''


def star_layer(cx=512.0, cy=512.0, R=424.0, W=62.0, core_r=0.0, core_op=0.0) -> str:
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

    core = ''
    if core_r > 0:
        core = f'<circle cx="{cx:.0f}" cy="{cy:.0f}" r="{core_r:.0f}" fill="url(#coolCore)" opacity="{core_op:.2f}"/>'

    return f'''
    <g filter="url(#starShadow)">
      <polygon points="{pts((cx, cy), top, nw)}" fill="url(#fTopL)"/>
      <polygon points="{pts((cx, cy), top, ne)}" fill="url(#fTopR)"/>
      <polygon points="{pts((cx, cy), right, ne)}" fill="url(#fRightT)"/>
      <polygon points="{pts((cx, cy), right, se)}" fill="url(#fRightB)"/>
      <polygon points="{pts((cx, cy), bottom, sw)}" fill="url(#fBotL)"/>
      <polygon points="{pts((cx, cy), bottom, se)}" fill="url(#fBotR)"/>
      <polygon points="{pts((cx, cy), left, nw)}" fill="url(#fLeftT)"/>
      <polygon points="{pts((cx, cy), left, sw)}" fill="url(#fLeftB)"/>
      <line x1="{cx:.1f}" y1="{cy - R + 2:.1f}" x2="{cx:.1f}" y2="{cy:.1f}" stroke="#FFFFFF" stroke-width="1.5" opacity="0.85"/>
      <line x1="{cx - R + 2:.1f}" y1="{cy:.1f}" x2="{cx:.1f}" y2="{cy:.1f}" stroke="#FFFFFF" stroke-width="1.3" opacity="0.72"/>
    </g>
    {core}
'''


def build_umbra_svg() -> str:
    """UMBRA: Sculptural Dark-Twin Shadow Star + Recessed Obsidian Void Core.
    Concept: A dark obsidian faceted 4-point shadow-twin rotated 45 deg with razor silver-lilac
    rims + a recessed beveled obsidian diamond void carved right into the heart of the star
    (absorbing harsh resonance into calm shadow, mirroring IMPLOZION's architectural depth).
    """
    cx, cy = 512.0, 512.0

    # Rotated 45-degree dark obsidian twin star (8 facets, dark gunmetal-violet with bright rim)
    R2 = 344.0
    W2 = 54.0
    diag_arms = []
    for k, (ang_deg, col_a, col_b) in enumerate([
        (-135, '#4A3C6B', '#251C3A'),
        (-45,  '#3E315E', '#1E1730'),
        (45,   '#2C2244', '#140F22'),
        (135,  '#382C56', '#1B142C'),
    ]):
        a = math.radians(ang_deg)
        tx, ty = cx + R2 * math.cos(a), cy + R2 * math.sin(a)
        a_l = math.radians(ang_deg - 45)
        a_r = math.radians(ang_deg + 45)
        wl = (cx + W2 * math.cos(a_l), cy + W2 * math.sin(a_l))
        wr = (cx + W2 * math.cos(a_r), cy + W2 * math.sin(a_r))
        diag_arms.append(
            f'<polygon points="{cx:.1f},{cy:.1f} {tx:.1f},{ty:.1f} {wl[0]:.1f},{wl[1]:.1f}" fill="{col_a}" stroke="#9E87D8" stroke-width="2.2" stroke-linejoin="round"/>'
            f'<polygon points="{cx:.1f},{cy:.1f} {tx:.1f},{ty:.1f} {wr[0]:.1f},{wr[1]:.1f}" fill="{col_b}" stroke="#6B569C" stroke-width="1.8" stroke-linejoin="round"/>'
            f'<line x1="{cx:.1f}" y1="{cy:.1f}" x2="{tx:.1f}" y2="{ty:.1f}" stroke="#DFD3FA" stroke-width="1.8" opacity="0.72"/>'
        )

    # Concentric recessed shadow-diamond rings carved OVER the center of the main star
    # Gives UMBRA a dramatic obsidian "void absorber" focal point that reads at every size!
    void_rings = []
    for r, fill, stroke, sw in [
        (106, '#0E0B18', 'url(#bevelRim)', 5.5),
        (76,  '#151024', '#B7A0EC', 2.8),
        (48,  '#090710', '#E8DFFF', 2.2),
    ]:
        pts_d = f'{cx:.1f},{cy-r:.1f} {cx+r:.1f},{cy:.1f} {cx:.1f},{cy+r:.1f} {cx-r:.1f},{cy:.1f}'
        void_rings.append(f'<polygon points="{pts_d}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round"/>')

    return f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <defs>
    {shared_defs()}
    <radialGradient id="umbraHalo" cx="50%" cy="50%" r="48%">
      <stop offset="0%" stop-color="#8A68E8" stop-opacity="0.34"/>
      <stop offset="50%" stop-color="#483284" stop-opacity="0.18"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="bevelRim" x1="15%" y1="10%" x2="85%" y2="90%">
      <stop offset="0%" stop-color="#FFFFFF"/>
      <stop offset="45%" stop-color="#C8B4F2"/>
      <stop offset="100%" stop-color="#5B4888"/>
    </linearGradient>
    <linearGradient id="shieldArc" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#F4EEFF" stop-opacity="0.95"/>
      <stop offset="50%" stop-color="#A68EE0" stop-opacity="0.72"/>
      <stop offset="100%" stop-color="#4C3B78" stop-opacity="0.35"/>
    </linearGradient>
  </defs>

  <g clip-path="url(#tileClip)">
    <rect x="0" y="0" width="1024" height="1024" fill="url(#tileBg)"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="450" fill="url(#umbraHalo)"/>

    <!-- Sculpted outer penumbra containment ring (subtle faceted octagon frame) -->
    <polygon points="512,174 751,273 850,512 751,751 512,850 273,751 174,512 273,273"
             fill="none" stroke="url(#shieldArc)" stroke-width="3.5" opacity="0.48"/>
    <polygon points="512,214 723,301 810,512 723,723 512,810 301,723 214,512 301,301"
             fill="none" stroke="#8C74C6" stroke-width="1.8" stroke-dasharray="10 10" opacity="0.34"/>

    <!-- 45-degree Obsidian Shadow-Twin Star (dark mirror behind the primary star) -->
    <g filter="url(#deepShadow)">
      {''.join(diag_arms)}
    </g>

    <!-- Primary 4-point faceted star -->
    {star_layer(cx, cy, R=430.0, W=62.0)}

    <!-- Recessed Obsidian Void Absorber carved into the star's center (OVER the star) -->
    <g filter="url(#deepShadow)">
      <!-- Subtle violet rim-glow leaking from beneath the dark void -->
      <polygon points="{cx:.1f},{cy-116:.1f} {cx+116:.1f},{cy:.1f} {cx:.1f},{cy+116:.1f} {cx-116:.1f},{cy:.1f}"
               fill="none" stroke="#B79BFF" stroke-width="14" opacity="0.42" filter="url(#glowSoft)"/>
      {''.join(void_rings)}
      <!-- Calm razor-sharp inner crosshair glint inside the obsidian void -->
      <line x1="{cx:.1f}" y1="{cy-26:.1f}" x2="{cx:.1f}" y2="{cy+26:.1f}" stroke="#EAE2FC" stroke-width="2.4" stroke-linecap="round" opacity="0.88"/>
      <line x1="{cx-26:.1f}" y1="{cy:.1f}" x2="{cx+26:.1f}" y2="{cy:.1f}" stroke="#EAE2FC" stroke-width="2.4" stroke-linecap="round" opacity="0.88"/>
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="5.5" fill="#FFFFFF"/>
    </g>
  </g>
</svg>
'''


def build_tranzit_svg() -> str:
    """TRANZIT: Kinetic Mach-Cone / Razor Warp-Chevrons & Luminous Slash.
    Concept: Tapered, razor-pointed 3D metallic thrust chevrons (>>) launching the
    star forward + sleek luminous warp ribbons slicing dynamically over the star's
    blazing core. Uncluttered, aggressive, unmistakably kinetic at every size.
    """
    cx, cy = 540.0, 512.0

    # Razor-pointed 3D beveled thrust chevrons (tapered to sharp needle tips like the star)
    def razor_chevron(x_tip, half_h, thick, op=1.0):
        x_back = x_tip - half_h * 0.72
        # Upper outer/inner wing facets
        top_outer = f'{x_tip:.1f},{cy:.1f} {x_back:.1f},{cy - half_h:.1f} {x_tip - thick * 0.55:.1f},{cy:.1f}'
        top_inner = f'{x_tip - thick * 0.55:.1f},{cy:.1f} {x_back:.1f},{cy - half_h:.1f} {x_tip - thick:.1f},{cy:.1f}'
        # Lower outer/inner wing facets
        bot_outer = f'{x_tip:.1f},{cy:.1f} {x_back:.1f},{cy + half_h:.1f} {x_tip - thick * 0.55:.1f},{cy:.1f}'
        bot_inner = f'{x_tip - thick * 0.55:.1f},{cy:.1f} {x_back:.1f},{cy + half_h:.1f} {x_tip - thick:.1f},{cy:.1f}'
        return f'''
        <g opacity="{op:.2f}">
          <polygon points="{top_outer}" fill="url(#chevLight)"/>
          <polygon points="{top_inner}" fill="url(#chevMid)"/>
          <polygon points="{bot_outer}" fill="url(#chevMid)"/>
          <polygon points="{bot_inner}" fill="url(#chevDark)"/>
          <line x1="{x_back:.1f}" y1="{cy - half_h:.1f}" x2="{x_tip:.1f}" y2="{cy:.1f}" stroke="#FFFFFF" stroke-width="2" opacity="0.75"/>
          <line x1="{x_back:.1f}" y1="{cy + half_h:.1f}" x2="{x_tip:.1f}" y2="{cy:.1f}" stroke="#CBB8F6" stroke-width="1.6" opacity="0.55"/>
        </g>'''

    # Sweeping luminous velocity ribbons crossing behind & in front of the star
    ribbon_back = 'M 84,332 Q 338,354 540,512 Q 736,656 942,672'
    ribbon_front = 'M 84,692 Q 338,670 540,512 Q 736,368 942,352'

    return f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <defs>
    {shared_defs()}
    <radialGradient id="warpGlow" cx="53%" cy="50%" r="48%">
      <stop offset="0%" stop-color="#D8C6FF" stop-opacity="0.44"/>
      <stop offset="42%" stop-color="#7B5CE6" stop-opacity="0.22"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="chevLight" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#FFFFFF"/>
      <stop offset="55%" stop-color="#D4C2F8"/>
      <stop offset="100%" stop-color="#9A82D6"/>
    </linearGradient>
    <linearGradient id="chevMid" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#AE96E2"/>
      <stop offset="60%" stop-color="#755EB0"/>
      <stop offset="100%" stop-color="#4A3878"/>
    </linearGradient>
    <linearGradient id="chevDark" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#69539E"/>
      <stop offset="60%" stop-color="#413168"/>
      <stop offset="100%" stop-color="#22183A"/>
    </linearGradient>
    <linearGradient id="ribbonGrad" gradientUnits="userSpaceOnUse" x1="84" y1="512" x2="942" y2="512">
      <stop offset="0%" stop-color="#8B72CE" stop-opacity="0"/>
      <stop offset="26%" stop-color="#E2D6FC" stop-opacity="0.92"/>
      <stop offset="55%" stop-color="#FFFFFF" stop-opacity="1"/>
      <stop offset="82%" stop-color="#C8B4F2" stop-opacity="0.88"/>
      <stop offset="100%" stop-color="#7C64BC" stop-opacity="0"/>
    </linearGradient>
    <linearGradient id="tailGrad" gradientUnits="userSpaceOnUse" x1="76" y1="0" x2="360" y2="0">
      <stop offset="0%" stop-color="#7B62C0" stop-opacity="0"/>
      <stop offset="60%" stop-color="#C8B4F4" stop-opacity="0.65"/>
      <stop offset="100%" stop-color="#FFFFFF" stop-opacity="0.92"/>
    </linearGradient>
  </defs>

  <g clip-path="url(#tileClip)">
    <rect x="0" y="0" width="1024" height="1024" fill="url(#tileBg)"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="440" fill="url(#warpGlow)"/>

    <!-- Subtle twin trailing jet lines tucked cleanly behind the left arm -->
    <line x1="78" y1="464" x2="352" y2="464" stroke="url(#tailGrad)" stroke-width="3.5" stroke-linecap="round" opacity="0.65"/>
    <line x1="78" y1="560" x2="352" y2="560" stroke="url(#tailGrad)" stroke-width="3.5" stroke-linecap="round" opacity="0.65"/>

    <!-- Razor-pointed 3D beveled thrust chevrons (>>) -->
    <g filter="url(#deepShadow)">
      {razor_chevron(368, 286, 62, 0.62)}
      {razor_chevron(484, 344, 78, 0.96)}
    </g>

    <!-- Back warp ribbon -->
    <path d="{ribbon_back}" fill="none" stroke="#B498FF" stroke-width="14" opacity="0.34" filter="url(#glowSoft)"/>
    <path d="{ribbon_back}" fill="none" stroke="url(#ribbonGrad)" stroke-width="5.5" stroke-linecap="round"/>

    <!-- Primary 4-point faceted star -->
    {star_layer(cx, cy, R=418.0, W=60.0)}

    <!-- Front luminous kinetic slash / warp ribbon weaving OVER the star's center! -->
    <path d="{ribbon_front}" fill="none" stroke="#C8B2FF" stroke-width="16" opacity="0.40" filter="url(#glowSoft)"/>
    <path d="{ribbon_front}" fill="none" stroke="url(#ribbonGrad)" stroke-width="6.5" stroke-linecap="round"/>

    <!-- Blazing kinetic core flare -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="90" fill="url(#coolCore)" opacity="0.95"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="18" fill="#FFFFFF" filter="url(#glowTight)"/>
  </g>
</svg>
'''


def build_eclipze_svg() -> str:
    """ECLIPZE: Total Solar Eclipse + Diamond-Ring Corona OVER the Star.
    Concept: A dramatic pitch-black obsidian eclipse sphere seated right at the heart
    of the star, rimmed by a blazing white-violet totality corona and an explosive
    upper-left diamond-ring flare, framed by a sculpted beveled outer crescent halo
    and a twin opposing A/B phase arc.
    """
    cx, cy = 512.0, 512.0

    # Diamond-ring flare position on the upper-left limb of the totality ring (r=136 at -135 deg)
    dr_r = 136.0
    dr_ang = math.radians(-135)
    fx = cx + dr_r * math.cos(dr_ang)
    fy = cy + dr_r * math.sin(dr_ang)

    return f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <defs>
    {shared_defs()}
    <radialGradient id="eclipseAura" cx="46%" cy="46%" r="48%">
      <stop offset="0%" stop-color="#E2D4FF" stop-opacity="0.45"/>
      <stop offset="38%" stop-color="#8B6BE6" stop-opacity="0.28"/>
      <stop offset="72%" stop-color="#3A266E" stop-opacity="0.12"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>

    <radialGradient id="obsidianOrb" cx="62%" cy="62%" r="58%">
      <stop offset="0%" stop-color="#1C162C"/>
      <stop offset="55%" stop-color="#0C0914"/>
      <stop offset="100%" stop-color="#05040A"/>
    </radialGradient>

    <linearGradient id="coronaRingGrad" x1="15%" y1="10%" x2="88%" y2="90%">
      <stop offset="0%" stop-color="#FFFFFF"/>
      <stop offset="32%" stop-color="#E6DAFF"/>
      <stop offset="68%" stop-color="#9A7CE8"/>
      <stop offset="100%" stop-color="#523E86"/>
    </linearGradient>

    <linearGradient id="crescentBody" x1="14%" y1="10%" x2="80%" y2="90%">
      <stop offset="0%" stop-color="#F6F2FF"/>
      <stop offset="30%" stop-color="#B7A0EA"/>
      <stop offset="70%" stop-color="#5D4A8C"/>
      <stop offset="100%" stop-color="#2A1F46"/>
    </linearGradient>

    <radialGradient id="diamondFlare" cx="50%" cy="50%" r="50%">
      <stop offset="0%" stop-color="#FFFFFF" stop-opacity="1"/>
      <stop offset="22%" stop-color="#F2E8FF" stop-opacity="0.92"/>
      <stop offset="55%" stop-color="#B08EFF" stop-opacity="0.42"/>
      <stop offset="100%" stop-color="#8A64E8" stop-opacity="0"/>
    </radialGradient>

    <mask id="outerCrescentMask">
      <rect x="0" y="0" width="1024" height="1024" fill="black"/>
      <circle cx="484" cy="512" r="324" fill="white"/>
      <circle cx="578" cy="512" r="292" fill="black"/>
    </mask>
  </defs>

  <g clip-path="url(#tileClip)">
    <rect x="0" y="0" width="1024" height="1024" fill="url(#tileBg)"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="450" fill="url(#eclipseAura)"/>

    <!-- Sculpted outer metallic crescent halo ("A" body) -->
    <g mask="url(#outerCrescentMask)">
      <circle cx="484" cy="512" r="324" fill="url(#crescentBody)"/>
      <circle cx="578" cy="512" r="296" fill="none" stroke="#140F22" stroke-width="14" opacity="0.72"/>
    </g>

    <!-- Twin opposing "B" orbital arc on the right -->
    <path d="M 556,220 A 296,296 0 0 1 556,804" fill="none" stroke="#C4B0F2" stroke-width="6" stroke-linecap="round" opacity="0.58"/>
    <path d="M 578,194 A 322,322 0 0 1 578,830" fill="none" stroke="#9B82D8" stroke-width="2.2" stroke-dasharray="10 12" opacity="0.34"/>

    <!-- Primary 4-point faceted star -->
    {star_layer(cx, cy, R=434.0, W=64.0)}

    <!-- TOTAL ECLIPSE CORE OVER THE STAR: Pitch-black obsidian orb + blazing corona ring -->
    <g filter="url(#deepShadow)">
      <!-- Wide atmospheric corona bloom around the totality ring -->
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{dr_r:.0f}" fill="none" stroke="#C8B0FF" stroke-width="26" opacity="0.58" filter="url(#glowWide)"/>
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{dr_r:.0f}" fill="none" stroke="#F0E6FF" stroke-width="12" opacity="0.82" filter="url(#glowTight)"/>

      <!-- Pitch-black occulting obsidian sphere -->
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{dr_r - 3:.0f}" fill="url(#obsidianOrb)"/>

      <!-- Razor-bright metallic totality ring -->
      <circle cx="{cx:.0f}" cy="{cy:.0f}" r="{dr_r:.0f}" fill="none" stroke="url(#coronaRingGrad)" stroke-width="7.5"/>

      <!-- Subtle inner shadow-crescent bevel inside the black orb -->
      <circle cx="{cx + 12:.0f}" cy="{cy + 12:.0f}" r="{dr_r - 18:.0f}" fill="none" stroke="#4D3C7A" stroke-width="2.2" opacity="0.45"/>
    </g>

    <!-- Explosive "Diamond Ring" flare at the upper-left limb of totality -->
    <circle cx="{fx:.1f}" cy="{fy:.1f}" r="112" fill="url(#diamondFlare)"/>
    <polygon points="{fx:.1f},{fy-64:.1f} {fx+8:.1f},{fy-8:.1f} {fx+64:.1f},{fy:.1f} {fx+8:.1f},{fy+8:.1f} {fx:.1f},{fy+64:.1f} {fx-8:.1f},{fy+8:.1f} {fx-64:.1f},{fy:.1f} {fx-8:.1f},{fy-8:.1f}"
             fill="#FFFFFF" opacity="0.96"/>
    <circle cx="{fx:.1f}" cy="{fy:.1f}" r="14" fill="#FFFFFF" filter="url(#glowTight)"/>
  </g>
</svg>
'''


def mini_star(x: float, y: float, r: float, fill='#FFFFFF', stroke='#3A2A62', sw=1.2, opacity=1.0, glow_op=0.34) -> str:
    """Crisp upright 4-point Chained Up mini-star centered at (x, y)."""
    w = r * 0.24
    pts = [
        (x, y - r), (x + w, y - w),
        (x + r, y), (x + w, y + w),
        (x, y + r), (x - w, y + w),
        (x - r, y), (x - w, y - w),
    ]
    p_str = ' '.join(f'{px:.1f},{py:.1f}' for px, py in pts)
    stroke_attr = f'stroke="{stroke}" stroke-width="{sw:.1f}" stroke-linejoin="round"' if sw > 0 else ''
    return (
        f'<g opacity="{opacity:.2f}">'
        f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r * 0.95:.1f}" fill="#D6C4FF" opacity="{glow_op:.2f}" filter="url(#glowTight)"/>'
        f'<polygon points="{p_str}" fill="{fill}" {stroke_attr}/>'
        f'</g>'
    )


def build_quazar_svg() -> str:
    """QUAZAR (refined + depth lighting): Architectural twin-orbit gyroscope with
    recessed back arcs, cast drop-shadows from the front arcs onto the star,
    consistent top-left studio lighting, and depth-shaded upright 4-point mini-stars.
    """
    cx, cy = 512.0, 512.0

    def orbit_star(rx, ry, tilt_deg, param_deg, r=10.5, fill='#EAE2FF', opacity=0.58, glow_op=0.18):
        a = math.radians(param_deg)
        lx, ly = rx * math.cos(a), ry * math.sin(a)
        t = math.radians(tilt_deg)
        wx = cx + lx * math.cos(t) - ly * math.sin(t)
        wy = cy + lx * math.sin(t) + ly * math.cos(t)
        return mini_star(wx, wy, r, fill=fill, stroke='', sw=0, opacity=opacity, glow_op=glow_op)

    # Subtle vertical pitch-lock graduation ticks behind the upper & lower star spine
    pole_ticks = []
    for dy in (-286, -242, -198, 198, 242, 286):
        hw = 16 if abs(dy) == 242 else 10
        op = '0.40' if abs(dy) == 242 else '0.24'
        pole_ticks.append(
            f'<line x1="{cx - hw:.1f}" y1="{cy + dy:.1f}" x2="{cx + hw:.1f}" y2="{cy + dy:.1f}" '
            f'stroke="#DFD2FF" stroke-width="1.8" stroke-linecap="round" opacity="{op}"/>'
        )

    # Whisper-subtle depth-shaded satellites matching FUZION's delicate glint treatment
    back_satellites_svg = (
        orbit_star(366, 124, -20, 202, 9.5, fill='#D8CAFA', opacity=0.40, glow_op=0.10) +
        orbit_star(338, 116, 22, -22, 8.5, fill='#CBB8F2', opacity=0.34, glow_op=0.08)
    )
    front_satellites_svg = (
        orbit_star(366, 124, -20, 22, 11.0, fill='#F2ECFF', opacity=0.64, glow_op=0.16) +
        orbit_star(338, 116, 22, 158, 10.0, fill='#EAE2FF', opacity=0.54, glow_op=0.14)
    )

    return f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <defs>
    {shared_defs()}
    <radialGradient id="qSubtleAura" cx="46%" cy="46%" r="44%">
      <stop offset="0%" stop-color="#D8C6FF" stop-opacity="0.24"/>
      <stop offset="48%" stop-color="#6F52D8" stop-opacity="0.11"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>
    <!-- Continuous 3D depth-lit gradients: identical color at y=0 (zero seam), dark recessed at y=-130 (back), bright lit at y=+130 (front) -->
    <linearGradient id="ringMain3D" gradientUnits="userSpaceOnUse" x1="-180" y1="-130" x2="180" y2="130">
      <stop offset="0%" stop-color="#5A478E"/>
      <stop offset="42%" stop-color="#9A82D4"/>
      <stop offset="72%" stop-color="#E2D6FC"/>
      <stop offset="100%" stop-color="#FFFFFF"/>
    </linearGradient>
    <linearGradient id="ringSpec3D" gradientUnits="userSpaceOnUse" x1="0" y1="-130" x2="0" y2="130">
      <stop offset="0%" stop-color="#C8B6F2" stop-opacity="0.18"/>
      <stop offset="50%" stop-color="#E6DCFF" stop-opacity="0.48"/>
      <stop offset="100%" stop-color="#FFFFFF" stop-opacity="0.88"/>
    </linearGradient>
    <linearGradient id="ringSec3D" gradientUnits="userSpaceOnUse" x1="140" y1="-125" x2="-140" y2="125">
      <stop offset="0%" stop-color="#4B3B78" stop-opacity="0.58"/>
      <stop offset="48%" stop-color="#8A72C6" stop-opacity="0.76"/>
      <stop offset="100%" stop-color="#EAE2FC" stop-opacity="0.94"/>
    </linearGradient>
    <filter id="ringCastShadow" x="-25%" y="-25%" width="150%" height="150%">
      <feDropShadow dx="5" dy="12" stdDeviation="9" flood-color="#030208" flood-opacity="0.82"/>
    </filter>
    <clipPath id="qBackClip">
      <rect x="-480" y="-260" width="960" height="261"/>
    </clipPath>
    <clipPath id="qFrontClip">
      <rect x="-480" y="-1" width="960" height="261"/>
    </clipPath>
  </defs>

  <g clip-path="url(#tileClip)">
    <rect x="0" y="0" width="1024" height="1024" fill="url(#tileBg)"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="420" fill="url(#qSubtleAura)"/>

    <!-- Subtle circular harmonic reference halo & axial pitch-lock ticks -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="242" fill="none" stroke="#8C74C4" stroke-width="1.5" stroke-dasharray="6 10" opacity="0.22"/>
    {''.join(pole_ticks)}

    <!-- BACK HALVES (smoothly recessed into shadow behind the star, zero seam at y=0) -->
    <g transform="translate({cx:.0f},{cy:.0f}) rotate(22)" clip-path="url(#qBackClip)">
      <ellipse cx="0" cy="0" rx="358" ry="128" fill="none" stroke="url(#ringSec3D)" stroke-width="1.6" opacity="0.42"/>
      <ellipse cx="0" cy="0" rx="338" ry="116" fill="none" stroke="url(#ringSec3D)" stroke-width="5.6"/>
    </g>
    <g transform="translate({cx:.0f},{cy:.0f}) rotate(-20)" clip-path="url(#qBackClip)">
      <ellipse cx="0" cy="0" rx="386" ry="136" fill="none" stroke="url(#ringMain3D)" stroke-width="1.8" opacity="0.46"/>
      <ellipse cx="0" cy="0" rx="366" ry="124" fill="none" stroke="url(#ringMain3D)" stroke-width="8.4"/>
      <ellipse cx="0" cy="0" rx="366" ry="124" fill="none" stroke="url(#ringSpec3D)" stroke-width="2.2"/>
      <ellipse cx="0" cy="0" rx="284" ry="88" fill="none" stroke="url(#ringMain3D)" stroke-width="2.2" opacity="0.54"/>
    </g>
    {back_satellites_svg}

    <!-- Primary 4-point faceted star -->
    {star_layer(cx, cy, R=426.0, W=62.0, core_r=68.0, core_op=0.80)}

    <!-- Crisp PRYZM-style center refraction micro-rays along the star core -->
    <line x1="{cx - 42:.1f}" y1="{cy + 15:.1f}" x2="{cx + 42:.1f}" y2="{cy - 15:.1f}" stroke="#FFFFFF" stroke-width="1.6" opacity="0.54"/>
    <line x1="{cx - 32:.1f}" y1="{cy - 13:.1f}" x2="{cx + 32:.1f}" y2="{cy + 13:.1f}" stroke="#EAE2FF" stroke-width="1.3" opacity="0.38"/>

    <!-- FRONT HALVES (cast real drop-shadow onto the star, seamless wrap from back) -->
    <g transform="translate({cx:.0f},{cy:.0f}) rotate(22)" filter="url(#ringCastShadow)">
      <g clip-path="url(#qFrontClip)">
        <ellipse cx="0" cy="0" rx="358" ry="128" fill="none" stroke="url(#ringSec3D)" stroke-width="1.6" opacity="0.42"/>
        <ellipse cx="0" cy="0" rx="338" ry="116" fill="none" stroke="#A68CE8" stroke-width="10" opacity="0.16" filter="url(#glowTight)"/>
        <ellipse cx="0" cy="0" rx="338" ry="116" fill="none" stroke="url(#ringSec3D)" stroke-width="5.6"/>
        <ellipse cx="0" cy="0" rx="338" ry="116" fill="none" stroke="url(#ringSpec3D)" stroke-width="1.6"/>
      </g>
    </g>
    <g transform="translate({cx:.0f},{cy:.0f}) rotate(-20)" filter="url(#ringCastShadow)">
      <g clip-path="url(#qFrontClip)">
        <ellipse cx="0" cy="0" rx="386" ry="136" fill="none" stroke="url(#ringMain3D)" stroke-width="1.8" opacity="0.46"/>
        <ellipse cx="0" cy="0" rx="366" ry="124" fill="none" stroke="#B79BFF" stroke-width="14" opacity="0.20" filter="url(#glowSoft)"/>
        <ellipse cx="0" cy="0" rx="366" ry="124" fill="none" stroke="url(#ringMain3D)" stroke-width="8.4"/>
        <ellipse cx="0" cy="0" rx="366" ry="124" fill="none" stroke="url(#ringSpec3D)" stroke-width="2.2"/>
        <ellipse cx="0" cy="0" rx="284" ry="88" fill="none" stroke="url(#ringMain3D)" stroke-width="2.2" opacity="0.54"/>
      </g>
    </g>

    <!-- Front depth-lit upright mini-stars -->
    {front_satellites_svg}
  </g>
</svg>
'''


def build_fuzion_svg() -> str:
    """FUZION (refined + subtle aligned mini-stars): Sleek braided harmonic waves with
    translucent phase-glue shimmer, exact Bezier-aligned vertical phase bridges &
    whisper-subtle upright 4-point mini-star glint nodes.
    """
    cx, cy = 512.0, 512.0

    def cubic_pt(p0, p1, p2, p3, t):
        u = 1.0 - t
        x = u**3 * p0[0] + 3 * u**2 * t * p1[0] + 3 * u * t**2 * p2[0] + t**3 * p3[0]
        y = u**3 * p0[1] + 3 * u**2 * t * p1[1] + 3 * u * t**2 * p2[1] + t**3 * p3[1]
        return x, y

    p0, p1, p2, p3 = (-16.0, 356.0), (142.0, 334.0), (256.0, 282.0), (372.0, 386.0)
    w_front = 'M -16,356 C 142,334 256,282 372,386 C 430,438 472,474 512,512 C 552,550 594,586 652,638 C 768,742 882,690 1040,668'
    w_back  = 'M -16,668 C 142,690 256,742 372,638 C 430,586 472,550 512,512 C 552,474 594,438 652,386 C 768,282 882,334 1040,356'

    w_front_hi = 'M -16,318 C 146,294 266,240 386,350 C 440,400 478,448 512,512 C 546,576 584,624 638,674 C 758,784 878,730 1040,706'
    w_back_lo  = 'M -16,706 C 146,730 266,784 386,674 C 440,624 478,576 512,512 C 546,448 584,400 638,350 C 758,240 878,294 1040,318'

    left_pocket  = 'M -16,356 C 142,334 256,282 372,386 C 430,438 472,474 512,512 C 472,550 430,586 372,638 C 256,742 142,690 -16,668 Z'
    right_pocket = 'M 1040,356 C 882,334 768,282 652,386 C 594,438 552,474 512,512 C 552,550 594,586 652,638 C 768,742 882,690 1040,668 Z'

    # Exact Bezier-aligned vertical phase bridges + whisper-subtle mini-star glints
    bridge_lines_svg = []
    bridge_stars_svg = []
    for t_val, star_r, op in ((0.44, 8.5, 0.46), (0.74, 10.5, 0.58)):
        lx, ly = cubic_pt(p0, p1, p2, p3, t_val)
        for bx in (lx, 1024.0 - lx):
            y_top = ly
            y_bot = 1024.0 - ly
            bridge_lines_svg.append(
                f'<line x1="{bx:.1f}" y1="{y_top:.1f}" x2="{bx:.1f}" y2="{y_bot:.1f}" '
                f'stroke="#A890DE" stroke-width="1.4" stroke-dasharray="5 7" opacity="0.26"/>'
            )
            bridge_stars_svg.append(mini_star(bx, y_top, star_r, fill='#EAE2FF', stroke='', sw=0, opacity=op, glow_op=0.16))
            bridge_stars_svg.append(mini_star(bx, y_bot, star_r, fill='#DFD2FA', stroke='', sw=0, opacity=op * 0.90, glow_op=0.14))

    return f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <defs>
    {shared_defs()}
    <radialGradient id="fuzionPocket" cx="50%" cy="50%" r="50%">
      <stop offset="0%" stop-color="#B79BFF" stop-opacity="0.28"/>
      <stop offset="52%" stop-color="#6B4EC8" stop-opacity="0.14"/>
      <stop offset="100%" stop-color="#101014" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="waveMain" gradientUnits="userSpaceOnUse" x1="0" y1="340" x2="1024" y2="684">
      <stop offset="0%" stop-color="#A892DC"/>
      <stop offset="28%" stop-color="#E4D8FC"/>
      <stop offset="50%" stop-color="#FFFFFF"/>
      <stop offset="72%" stop-color="#D6C6F8"/>
      <stop offset="100%" stop-color="#9A82D2"/>
    </linearGradient>
    <linearGradient id="waveSec" gradientUnits="userSpaceOnUse" x1="0" y1="684" x2="1024" y2="340">
      <stop offset="0%" stop-color="#8B74C4" stop-opacity="0.72"/>
      <stop offset="30%" stop-color="#CBB9F2" stop-opacity="0.92"/>
      <stop offset="50%" stop-color="#EFE8FF" stop-opacity="0.96"/>
      <stop offset="70%" stop-color="#B7A0EA" stop-opacity="0.90"/>
      <stop offset="100%" stop-color="#7F68BA" stop-opacity="0.72"/>
    </linearGradient>
  </defs>

  <g clip-path="url(#tileClip)">
    <rect x="0" y="0" width="1024" height="1024" fill="url(#tileBg)"/>

    <!-- Translucent harmonic-glue field between the two converging bass layers -->
    <path d="{left_pocket}" fill="url(#fuzionPocket)"/>
    <path d="{right_pocket}" fill="url(#fuzionPocket)"/>

    <!-- Concentric razor-thin fusion coherence rings behind the star core -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="186" fill="none" stroke="#9A82D6" stroke-width="1.6" stroke-dasharray="8 10" opacity="0.30"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="134" fill="none" stroke="#C8B4F2" stroke-width="2.4" opacity="0.46"/>

    <!-- Exact Bezier-aligned vertical phase-alignment bridges -->
    {''.join(bridge_lines_svg)}

    <!-- BACK WAVE PAIR (behind the star) -->
    <path d="{w_back_lo}" fill="none" stroke="url(#waveSec)" stroke-width="3.2" opacity="0.56"/>
    <path d="{w_back}" fill="none" stroke="#B79BFF" stroke-width="14" opacity="0.24" filter="url(#glowTight)"/>
    <path d="{w_back}" fill="none" stroke="url(#waveSec)" stroke-width="7.4"/>
    <path d="{w_back}" fill="none" stroke="#F4EEFF" stroke-width="2.0" opacity="0.74"/>

    <!-- Primary 4-point faceted star -->
    {star_layer(cx, cy, R=426.0, W=62.0)}

    <!-- FRONT WAVE PAIR (weaving cleanly OVER the star's center) -->
    <path d="{w_front_hi}" fill="none" stroke="url(#waveMain)" stroke-width="3.4" opacity="0.62"/>
    <path d="{w_front}" fill="none" stroke="#C4ACFF" stroke-width="16" opacity="0.30" filter="url(#glowSoft)"/>
    <path d="{w_front}" fill="none" stroke="url(#waveMain)" stroke-width="8.0"/>
    <path d="{w_front}" fill="none" stroke="#FFFFFF" stroke-width="2.4" opacity="0.94"/>

    <!-- Exact wave-aligned upright 4-point mini-star lock nodes -->
    {''.join(bridge_stars_svg)}

    <!-- Clean restrained star-core fusion glint -->
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="74" fill="url(#coolCore)" opacity="0.92"/>
    <circle cx="{cx:.0f}" cy="{cy:.0f}" r="13" fill="#FFFFFF" filter="url(#glowTight)"/>
  </g>
</svg>
'''


def render():
    builders = {
        'umbra': build_umbra_svg,
        'tranzit': build_tranzit_svg,
        'eclipze': build_eclipze_svg,
        'quazar': build_quazar_svg,
        'fuzion': build_fuzion_svg,
    }
    rendered = {}
    for name, fn in builders.items():
        svg_path = os.path.join(OUT, f'{name}.svg')
        raw_2048 = os.path.join(OUT, f'_{name}-2048.png')
        with open(svg_path, 'w') as f:
            f.write(fn())
        subprocess.run(
            ['rsvg-convert', '-w', '2048', '-h', '2048', svg_path, '-o', raw_2048],
            check=True,
        )
        im = Image.open(raw_2048).convert('RGBA')
        for size in (1024, 512):
            im.resize((size, size), Image.LANCZOS).save(os.path.join(OUT, f'{name}-{size}.png'))
        os.remove(raw_2048)
        rendered[name] = im

    hub_icon = Image.open(os.path.join(ROOT, 'docs', 'mockups', 'hub-logo', 'hub-logo-1024.png')).convert('RGBA')
    names = [
        'umbra', 'tranzit', 'eclipze', 'quazar', 'fuzion', 'implozion',
        'pryzm', 'starburzt', 'seizmic', 'chronoz', 'vaultz',
    ]

    W, H = 1480, 960
    sheet = Image.new('RGBA', (W, H), (22, 16, 30, 255))
    dr = ImageDraw.Draw(sheet)

    font_title = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial Bold.ttf', 20)
    font_sub = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', 13)
    font_lbl = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', 12)

    title = 'QUAZAR  •  FUZION — SCULPTURAL UPGRADE MOCKUPS (WITH FULL SUITE)'
    dr.text(((W - dr.textlength(title, font=font_title)) / 2, 32), title, font=font_title, fill=(240, 236, 248, 255))

    targets = ['quazar', 'fuzion']
    pair_w = 500
    gap = 64
    start_x = (W - (2 * pair_w + gap)) // 2
    y_pair = 82
    for idx, name in enumerate(targets):
        px = start_x + idx * (pair_w + gap)
        old_im = Image.open(os.path.join(ROOT, 'assets', 'icons', f'{name}.png')).convert('RGBA').resize((196, 196), Image.LANCZOS)
        new_im = rendered[name].resize((196, 196), Image.LANCZOS)

        dr.rounded_rectangle([px, y_pair, px + pair_w, y_pair + 256], radius=18, fill=(30, 22, 42, 255), outline=(66, 54, 92, 255), width=1)
        sheet.alpha_composite(old_im, (px + 24, y_pair + 18))
        sheet.alpha_composite(new_im, (px + pair_w - 24 - 196, y_pair + 18))

        ax = px + pair_w // 2
        ay = y_pair + 116
        dr.text((ax - dr.textlength('→', font=font_title) / 2, ay - 12), '→', font=font_title, fill=(168, 150, 208, 255))

        dr.text((px + 24 + (196 - dr.textlength('CURRENT', font=font_lbl)) / 2, y_pair + 224), 'CURRENT', font=font_lbl, fill=(138, 126, 162, 255))
        dr.text((px + pair_w - 24 - 196 + (196 - dr.textlength(f'NEW {name.upper()}', font=font_lbl)) / 2, y_pair + 224), f'NEW {name.upper()}', font=font_lbl, fill=(230, 222, 248, 255))

    ctx_title = 'FULL SUITE IN CONTEXT (HUB CENTERPIECE + ALL 5 UPGRADED ICONS)'
    dr.text(((W - dr.textlength(ctx_title, font=font_sub)) / 2, 372), ctx_title, font=font_sub, fill=(166, 152, 194, 255))

    sheet.alpha_composite(hub_icon.resize((136, 136), Image.LANCZOS), ((W - 136) // 2, 398))
    dr.text(((W - dr.textlength('HUB', font=font_lbl)) / 2, 540), 'HUB', font=font_lbl, fill=(236, 230, 248, 255))

    x0 = (W - (len(names) * 118 - 22)) // 2
    first_cx = x0 + 48
    last_cx = x0 + (len(names) - 1) * 118 + 48
    dr.line([(W // 2, 560), (W // 2, 578)], fill=(120, 104, 156, 140), width=2)
    dr.line([(first_cx, 578), (last_cx, 578)], fill=(120, 104, 156, 110), width=2)

    for i, n in enumerate(names):
        src = rendered[n] if n in rendered else Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA')
        ic = src.resize((96, 96), Image.LANCZOS)
        x = x0 + i * 118
        dr.line([(x + 48, 578), (x + 48, 596)], fill=(120, 104, 156, 95), width=1)
        sheet.alpha_composite(ic, (x, 600))
        lbl_col = (244, 236, 255, 255) if n in rendered else (178, 170, 196, 255)
        dr.text((x + (96 - dr.textlength(n.upper(), font=font_lbl)) / 2, 706), n.upper(), font=font_lbl, fill=lbl_col)

    lbl64 = 'README STRIP (64 PX)'
    dr.text(((W - dr.textlength(lbl64, font=font_lbl)) / 2, 752), lbl64, font=font_lbl, fill=(138, 126, 162, 255))
    strip_y = 776
    for i, n in enumerate(['HUB'] + names):
        if n == 'HUB':
            src = hub_icon
        elif n in rendered:
            src = rendered[n]
        else:
            src = Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA')
        sheet.alpha_composite(src.resize((64, 64), Image.LANCZOS), ((W - 12 * 74 + 10) // 2 + i * 74, strip_y))

    lbl32 = 'SMALL SIZE CHECK (32 PX)'
    dr.text(((W - dr.textlength(lbl32, font=font_lbl)) / 2, 864), lbl32, font=font_lbl, fill=(138, 126, 162, 255))
    strip32_y = 888
    for i, n in enumerate(['HUB'] + names):
        if n == 'HUB':
            src = hub_icon
        elif n in rendered:
            src = rendered[n]
        else:
            src = Image.open(os.path.join(ROOT, 'assets', 'icons', f'{n}.png')).convert('RGBA')
        sheet.alpha_composite(src.resize((32, 32), Image.LANCZOS), ((W - 12 * 42 + 10) // 2 + i * 42, strip32_y))

    sheet.convert('RGB').save(os.path.join(OUT, 'quazar-fuzion-sheet.png'))
    print('wrote', OUT)


if __name__ == '__main__':
    render()
