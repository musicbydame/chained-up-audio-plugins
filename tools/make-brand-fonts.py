"""Regenerates shared/ChainedUpFonts.h from the musicbydame.com fonts in assets/fonts/.

Bolden Display (headings) and Apfel Grotezk Regular + Mittel (text), the faces the website uses.
The site ships them as .woff2; JUCE needs TrueType/OpenType data, so they are decompressed here
and embedded as byte arrays, like the brand images.
It also grafts authentic SMuFL musical chord-symbol glyphs (♯, ♭, ♮, 𝄪, 𝄫, Δ, and chord quality
marks) from LelandText.otf (MuseScore, SIL OFL 1.1) into Apfel Grotezk so accidentals and chords
render with real engraved musical typography everywhere (combos, menus, tooltips, chord blocks).
It also derives "tabular" copies of both Apfel weights for readouts and captions: every digit is
redrawn centred in one fixed width (Apfel has no tnum feature, so changing values would jitter) and
kerning is dropped, under its own family name so it never clashes with the real face.
Run from the repo root: python3 tools/make-brand-fonts.py   (needs fontTools + brotli)
"""
import io, math, os
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._c_m_a_p import CmapSubtable
from fontTools.pens.t2CharStringPen import T2CharStringPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTS = (('bolden', 'BoldenDisplay.woff2', None), ('apfelRegular', 'ApfelGrotezk-Regular.woff2', None),
         ('apfelMittel', 'ApfelGrotezk-Mittel.woff2', None),
         ('apfelRegularTab', 'ApfelGrotezk-Regular.woff2', 'Apfel Grotezk Tab'),
         ('apfelMittelTab', 'ApfelGrotezk-Mittel.woff2', 'Apfel Grotezk Mittel Tab'))
DIGITS = ('zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine')

# Real SMuFL chord-symbol glyphs from LelandText.otf (SIL OFL 1.1), scaled and baseline-aligned to
# Apfel Grotezk (UPM 1000, capHeight 650, xHeight 500):
#   (target glyph name, LelandText glyph, scale, dy, lsb, rsb, unicode codepoints)
MUSIC_GLYPHS = (
    ('musicFlat',        'csymAccidentalFlat',        0.78, 135, 22, 34, (0x266D, 0xED60)),
    ('musicNatural',     'csymAccidentalNatural',     0.72, 175, 26, 34, (0x266E, 0xED61)),
    ('musicSharp',       'csymAccidentalSharp',       0.72, 165, 26, 34, (0x266F, 0xED62)),
    ('musicDoubleSharp', 'csymAccidentalDoubleSharp', 0.85, 240, 28, 34, (0x1D12A, 0xED63)),
    ('musicDoubleFlat',  'csymAccidentalDoubleFlat',  0.78, 135, 22, 34, (0x1D12B, 0xED64)),
    ('musicDim',         'csymDiminished',            0.48, 315, 24, 30, (0xE870,)),
    ('musicHalfDim',     'csymHalfDiminished',        0.54, 265, 24, 30, (0xE871,)),
    ('musicAug',         'csymAugmented',             0.76, 185, 24, 30, (0xE872,)),
    ('musicMaj7',        'csymMajorSeventh',          0.78,  45, 30, 35, (0x0394, 0x25B3, 0xE873)),
)

def add_cmap_entries(f, bmp_add, full_add):
    base_map = dict(f.getBestCmap())
    base_map.update(full_add)
    has_fmt12_win = False
    has_fmt12_uni = False
    for st in f['cmap'].tables:
        if not st.isUnicode():
            continue
        if st.format == 4:
            st.cmap.update(bmp_add)
        elif st.format == 12:
            st.cmap.update(full_add)
            if st.platformID == 3 and st.platEncID == 10:
                has_fmt12_win = True
            if st.platformID == 0 and st.platEncID == 4:
                has_fmt12_uni = True
    for present, pid, eid in ((has_fmt12_uni, 0, 4), (has_fmt12_win, 3, 10)):
        if not present:
            st = CmapSubtable.newSubtable(12)
            st.platformID, st.platEncID, st.language = pid, eid, 0
            st.cmap = dict(base_map)
            f['cmap'].tables.append(st)

# ---- Bolden Display-matched musical glyphs (heavy condensed rounded-corner TrueType vectors
# matching BoldenDisplay.woff2: UPM 1000, capHeight 772, condensed stems, rounded corners).

def _draw_rounded_poly_cw(pen, pts, r):
    """Draw a closed clockwise polygon with quadratic-rounded corners of radius r."""
    n = len(pts)
    for i in range(n):
        p0 = pts[(i - 1) % n]
        p1 = pts[i]
        p2 = pts[(i + 1) % n]
        v1 = (p0[0] - p1[0], p0[1] - p1[1])
        v2 = (p2[0] - p1[0], p2[1] - p1[1])
        l1 = math.hypot(*v1)
        l2 = math.hypot(*v2)
        cr = min(r, l1 * 0.45, l2 * 0.45)
        a = (p1[0] + v1[0] * (cr / l1), p1[1] + v1[1] * (cr / l1))
        b = (p1[0] + v2[0] * (cr / l2), p1[1] + v2[1] * (cr / l2))
        if i == 0:
            pen.moveTo(a)
        else:
            pen.lineTo(a)
        pen.qCurveTo(p1, b)
    pen.closePath()

def _draw_ellipse(pen, cx, cy, rx, ry, cw=True):
    k = 0.5522847498
    if cw:
        pen.moveTo((cx, cy + ry))
        pen.curveTo((cx + rx * k, cy + ry), (cx + rx, cy + ry * k), (cx + rx, cy))
        pen.curveTo((cx + rx, cy - ry * k), (cx + rx * k, cy - ry), (cx, cy - ry))
        pen.curveTo((cx - rx * k, cy - ry), (cx - rx, cy - ry * k), (cx - rx, cy))
        pen.curveTo((cx - rx, cy + ry * k), (cx - rx * k, cy + ry), (cx, cy + ry))
    else:
        pen.moveTo((cx, cy + ry))
        pen.curveTo((cx - rx * k, cy + ry), (cx - rx, cy + ry * k), (cx - rx, cy))
        pen.curveTo((cx - rx, cy - ry * k), (cx - rx * k, cy - ry), (cx, cy - ry))
        pen.curveTo((cx + rx * k, cy - ry), (cx + rx, cy - ry * k), (cx + rx, cy))
        pen.curveTo((cx + rx, cy + ry * k), (cx + rx * k, cy + ry), (cx, cy + ry))
    pen.closePath()

def _draw_bolden_flat_at(pen, ox=0.0):
    # Outer CW contour: tall bold left stem + sculpted musical drop belly (not a lowercase 'b')
    pen.moveTo((ox + 22, 748))
    pen.curveTo((ox + 22, 766), (ox + 36, 776), (ox + 54, 776))
    pen.lineTo((ox + 82, 776))
    pen.curveTo((ox + 100, 776), (ox + 112, 766), (ox + 112, 748))
    pen.lineTo((ox + 112, 520))
    # Spring into the raised musical flat shoulder
    pen.curveTo((ox + 146, 548), (ox + 190, 560), (ox + 230, 554))
    pen.curveTo((ox + 292, 545), (ox + 318, 494), (ox + 308, 430))
    # Steep musical taper down to the heel
    pen.curveTo((ox + 296, 350), (ox + 226, 286), (ox + 108, 224))
    pen.curveTo((ox + 76, 208), (ox + 48, 202), (ox + 36, 210))
    pen.curveTo((ox + 26, 216), (ox + 22, 228), (ox + 22, 246))
    pen.closePath()
    # Inner CCW musical counter: crisp teardrop slit
    pen.moveTo((ox + 112, 444))
    pen.lineTo((ox + 112, 314))
    pen.curveTo((ox + 174, 352), (ox + 210, 396), (ox + 214, 434))
    pen.curveTo((ox + 217, 464), (ox + 196, 480), (ox + 168, 476))
    pen.curveTo((ox + 144, 472), (ox + 124, 460), (ox + 112, 444))
    pen.closePath()

def _draw_bolden_sharp(pen):
    # Two bold condensed vertical stems (CW)
    _draw_rounded_poly_cw(pen, [(64, 738), (132, 738), (132, 198), (64, 198)], 18)
    _draw_rounded_poly_cw(pen, [(204, 776), (272, 776), (272, 236), (204, 236)], 18)
    # Two heavier rising musical beams (+14° slope, CW)
    _draw_rounded_poly_cw(pen, [(12, 608), (324, 686), (324, 594), (12, 516)], 16)
    _draw_rounded_poly_cw(pen, [(12, 396), (324, 474), (324, 382), (12, 304)], 16)

def _draw_bolden_natural(pen):
    _draw_rounded_poly_cw(pen, [(22, 776), (92, 776), (92, 312), (22, 312)], 18)
    _draw_rounded_poly_cw(pen, [(172, 660), (242, 660), (242, 198), (172, 198)], 18)
    _draw_rounded_poly_cw(pen, [(22, 596), (242, 656), (242, 566), (22, 506)], 14)
    _draw_rounded_poly_cw(pen, [(22, 398), (242, 458), (242, 368), (22, 308)], 14)

def _draw_bolden_double_sharp(pen):
    _draw_rounded_poly_cw(pen, [(24, 666), (112, 666), (312, 350), (224, 350)], 18)
    _draw_rounded_poly_cw(pen, [(224, 666), (312, 666), (112, 350), (24, 350)], 18)

def _draw_bolden_double_flat(pen):
    _draw_bolden_flat_at(pen, 0.0)
    _draw_bolden_flat_at(pen, 268.0)

def _draw_bolden_dim(pen):
    _draw_ellipse(pen, 162, 622, 134, 150, cw=True)
    _draw_ellipse(pen, 162, 622, 50, 66, cw=False)

def _draw_bolden_half_dim(pen):
    _draw_ellipse(pen, 178, 594, 136, 154, cw=True)
    _draw_ellipse(pen, 178, 594, 52, 68, cw=False)
    _draw_rounded_poly_cw(pen, [(274, 770), (324, 738), (82, 418), (32, 450)], 14)

def _draw_bolden_slash(pen):
    _draw_rounded_poly_cw(pen, [(196, 772), (308, 772), (132, 0), (20, 0)], 22)

def _draw_bolden_minor_m(pen):
    # Bold condensed lowercase 'm' matching BoldenDisplay's heavy stems & tight arches (y = 0..524)
    r = 22
    # Single CW outer contour
    pen.moveTo((18, 24))
    pen.lineTo((18, 496))
    pen.curveTo((18, 514), (32, 524), (50, 524))
    pen.lineTo((96, 524))
    pen.curveTo((114, 524), (124, 512), (124, 494))
    pen.lineTo((124, 480))
    # Arch 1 over first gap into middle stem
    pen.curveTo((144, 514), (176, 528), (212, 528))
    pen.curveTo((252, 528), (278, 508), (290, 476))
    # Arch 2 over second gap into right stem
    pen.curveTo((310, 512), (344, 528), (382, 528))
    pen.curveTo((432, 528), (464, 492), (464, 430))
    pen.lineTo((464, 24))
    pen.curveTo((464, 8), (452, 0), (436, 0))
    pen.lineTo((382, 0))
    pen.curveTo((366, 0), (356, 8), (356, 24))
    # Right arch inner channel up & around
    pen.lineTo((356, 370))
    pen.curveTo((356, 404), (342, 420), (324, 420))
    pen.curveTo((306, 420), (294, 404), (294, 370))
    pen.lineTo((294, 24))
    pen.curveTo((294, 8), (284, 0), (268, 0))
    pen.lineTo((214, 0))
    pen.curveTo((198, 0), (188, 8), (188, 24))
    # Left arch inner channel up & around
    pen.lineTo((188, 370))
    pen.curveTo((188, 404), (174, 420), (156, 420))
    pen.curveTo((138, 420), (124, 404), (124, 370))
    pen.lineTo((124, 24))
    pen.curveTo((124, 8), (114, 0), (98, 0))
    pen.lineTo((44, 0))
    pen.curveTo((28, 0), (18, 8), (18, 24))
    pen.closePath()

BOLDEN_MUSIC_GLYPHS = (
    ('boldenFlat',        _draw_bolden_flat_at,      328, (0x266D, 0xED60)),
    ('boldenNatural',     _draw_bolden_natural,      268, (0x266E, 0xED61)),
    ('boldenSharp',       _draw_bolden_sharp,        342, (0x266F, 0xED62)),
    ('boldenDoubleSharp', _draw_bolden_double_sharp, 336, (0x1D12A, 0xED63)),
    ('boldenDoubleFlat',  _draw_bolden_double_flat,  596, (0x1D12B, 0xED64)),
    ('boldenDim',         _draw_bolden_dim,          324, (0x00B0, 0xE870)),
    ('boldenHalfDim',     _draw_bolden_half_dim,     356, (0x00F8, 0xE871)),
    ('boldenSlash',       _draw_bolden_slash,        326, (0x002F,)),
    ('boldenMinorM',      _draw_bolden_minor_m,      486, (0xE875,)),
)

def add_bolden_music_glyphs(f):
    glyf = f['glyf']
    hm = f['hmtx']
    order = list(f.getGlyphOrder())
    bmp_add = {}
    full_add = {}
    for gname, draw_fn, adv, codepoints in BOLDEN_MUSIC_GLYPHS:
        ttpen = TTGlyphPen(None)
        c2q = Cu2QuPen(ttpen, max_err=1.0, reverse_direction=False)
        draw_fn(c2q)
        g = ttpen.glyph()
        g.recalcBounds(glyf)
        if gname not in order:
            order.append(gname)
        glyf[gname] = g
        hm[gname] = (adv, g.xMin if g.numberOfContours else 0)
        for cp in codepoints:
            full_add[cp] = gname
            if cp <= 0xFFFF:
                bmp_add[cp] = gname
    # Small-height 's' and 'u' derived from BoldenDisplay's own S and U (matching boldenMinorM x-height 528)
    gs = f.getGlyphSet()
    for gname, src_name, cp in (('boldenSmallS', 'S', 0xE876), ('boldenSmallU', 'U', 0xE877)):
        scale = 0.68
        ttpen = TTGlyphPen(None)
        gs[src_name].draw(TransformPen(ttpen, (scale, 0, 0, scale, 0, 0)))
        g = ttpen.glyph()
        g.recalcBounds(glyf)
        if gname not in order:
            order.append(gname)
        glyf[gname] = g
        hm[gname] = (int(round(hm[src_name][0] * scale)), g.xMin if g.numberOfContours else 0)
        bmp_add[cp] = gname
        full_add[cp] = gname
    f.setGlyphOrder(order)
    add_cmap_entries(f, bmp_add, full_add)

def graft_music_glyphs(f, music_font):
    cff = f['CFF '].cff
    top = cff[cff.fontNames[0]]
    cs = top.CharStrings
    hm = f['hmtx']
    mgs = music_font.getGlyphSet()
    mcs = music_font['CFF '].cff[music_font['CFF '].cff.fontNames[0]].CharStrings
    ref_cs = cs['A']
    order = list(f.getGlyphOrder())
    bmp_add = {}
    full_add = {}
    for gname, src_name, scale, dy, lsb, rsb, codepoints in MUSIC_GLYPHS:
        b = mcs[src_name].calcBounds(mcs)
        x0, _, x1, _ = b
        w = (x1 - x0) * scale
        dx = lsb - x0 * scale
        adv = int(round(w + lsb + rsb))
        pen = T2CharStringPen(adv, None)
        mgs[src_name].draw(TransformPen(pen, (scale, 0, 0, scale, dx, dy)))
        new_cs = pen.getCharString(private=ref_cs.private, globalSubrs=ref_cs.globalSubrs)
        if gname not in cs.charStrings:
            order.append(gname)
            top.charset.append(gname)
            cs.charStrings[gname] = len(cs.charStringsIndex)
            cs.charStringsIndex.append(new_cs)
        else:
            cs[gname] = new_cs
        nb = new_cs.calcBounds(cs)
        hm[gname] = (adv, int(round(nb[0])) if nb else lsb)
        for cp in codepoints:
            full_add[cp] = gname
            if cp <= 0xFFFF:
                bmp_add[cp] = gname
    f.setGlyphOrder(order)
    add_cmap_entries(f, bmp_add, full_add)

def make_tabular(f, family):
    cff = f['CFF '].cff
    top = cff[cff.fontNames[0]]
    cs = top.CharStrings
    gs = f.getGlyphSet()
    hm = f['hmtx']
    width = max(hm[g][0] for g in DIGITS)
    for g in DIGITS:
        adv, _ = hm[g]
        dx = (width - adv) / 2.0
        pen = T2CharStringPen(width, gs)
        gs[g].draw(TransformPen(pen, (1, 0, 0, 1, dx, 0)))
        c = pen.getCharString(private=cs[g].private, globalSubrs=cs[g].globalSubrs)
        cs[g] = c
        b = c.calcBounds(cs) if hasattr(c, 'calcBounds') else None
        hm[g] = (width, int(round(b[0])) if b else 0)
    if 'GPOS' in f:
        del f['GPOS']  # kerning would undo the fixed widths
    for rec in f['name'].names:
        if rec.nameID in (1, 16):
            rec.string = family
        elif rec.nameID in (4, 6):
            rec.string = family.replace(' ', '' if rec.nameID == 6 else ' ')
    top.FamilyName = family
    top.FullName = family

music_font = TTFont(os.path.join(ROOT, 'assets', 'fonts', 'LelandText.otf'))
out = ['#pragma once', '', '// Generated by tools/make-brand-fonts.py from assets/fonts/. Do not edit by hand.', '',
       '#include <cstddef>', '', 'namespace cua::fonts {', '']
for name, file, tab_family in FONTS:
    f = TTFont(os.path.join(ROOT, 'assets', 'fonts', file))
    f.flavor = None
    if name == 'bolden':
        add_bolden_music_glyphs(f)
    elif name.startswith('apfel'):
        graft_music_glyphs(f, music_font)
    if tab_family:
        make_tabular(f, tab_family)
    buf = io.BytesIO()
    f.save(buf)
    data = buf.getvalue()
    rows = [', '.join(str(b) for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    out.append(f'inline constexpr unsigned char {name}[] = {{')
    out.extend('    ' + r + ',' for r in rows)
    out.append('};')
    out.append(f'inline constexpr std::size_t {name}Size = sizeof({name});')
    out.append('')
out.append('} // namespace cua::fonts')
open(os.path.join(ROOT, 'shared', 'ChainedUpFonts.h'), 'w').write('\n'.join(out) + '\n')
print('wrote shared/ChainedUpFonts.h')
