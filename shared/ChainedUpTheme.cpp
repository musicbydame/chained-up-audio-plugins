#include "ChainedUpTheme.h"
#include "ChainedUpBrandImages.h"
#include "ChainedUpFonts.h"
#include "DameLogo.h"
#include "ChainedUpMarks.h"
#include "ChainedUpEqIcons.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace juce;

// ==================================================================================== palettes

namespace {

struct FinishSpec {
    uint32 voidC, panel, panelHi, panel2, well, edge, edgeHi, bone, steel, dimC, acc, acc2, accInk;
    uint32 knobHi, knobMid, knobLo, knobCap, alt, ref;
};

// Tokens from the 2027 suite (musicbydame.com design system + the cu5 hardware finishes).
const FinishSpec kSpecs[4] = {
    // Chrome: liquid mercury + UV lilac
    { 0xff070709, 0xff101014, 0xff1b1b22, 0xff141419, 0xff050507, 0xff2a2a34, 0xff4d4d5e, 0xffeceae6, 0xffb6b5bd, 0xff74747c,
      0xffa288e3, 0xff5a189a, 0xff0a0a0a, 0xfff7f7fc, 0xff9b9ca8, 0xff22232b, 0xff141419, 0xfff062a8, 0xffe3c27a },
    // Frost: cryogenic titanium + sapphire
    { 0xff04080e, 0xff09121d, 0xff122234, 0xff0c1826, 0xff03070c, 0xff1b3044, 0xff396082, 0xffeaf4ff, 0xff94b1cc, 0xff57738b,
      0xffa4daff, 0xff1e6aa5, 0xff04080e, 0xffffffff, 0xff8ec1e6, 0xff16283b, 0xff0b1623, 0xffff8ec4, 0xffff8ec4 },
    // Lime: obsidian gunmetal + anodized lime
    { 0xff050605, 0xff0c0e0a, 0xff161a12, 0xff10130d, 0xff050604, 0xff252b1d, 0xff485434, 0xffeff4e6, 0xff9ba48b, 0xff626b55,
      0xffb6ff00, 0xff4b7300, 0xff050605, 0xfff7faef, 0xff9da68e, 0xff202618, 0xff0d100a, 0xffff5cab, 0xff8f9dff },
    // Sunset (mock-up only, CUA_FINISH=sunset): the Dame Master Hub palette, violet night + pink, orange second series
    { 0xff0c0712, 0xff191122, 0xff21172c, 0xff150e1d, 0xff0a0610, 0xff2c2136, 0xff4e3b5e, 0xfff2ecf5, 0xffac9fb7, 0xff74687e,
      0xffff6fb5, 0xff7a5cff, 0xff22061a, 0xfffbf5fa, 0xffa99bb0, 0xff261b2e, 0xff150e1d, 0xffffa24d, 0xff9a86ff },
};

Colour* const kTokens[] = { &Cua::bg, &Cua::side, &Cua::well, &Cua::raised, &Cua::line, &Cua::lineHi, &Cua::grid, &Cua::gridMaj,
                            &Cua::track, &Cua::ink, &Cua::dim, &Cua::faint, &Cua::purple, &Cua::purpleHi, &Cua::purpleLo,
                            &Cua::onAccent, &Cua::shade, &Cua::bass, &Cua::alt, &Cua::altPale, &Cua::refTone, &Cua::refPale, &Cua::knobHi, &Cua::knobMid,
                            &Cua::knobLo, &Cua::knobCap, &Cua::knobRim, &Cua::ok, &Cua::warn };
constexpr int kNumTokens = (int) (sizeof(kTokens) / sizeof(kTokens[0]));
Colour previous[kNumTokens];
Colour plateTop, plateBottom, voidCol;

Cua::Finish current = Cua::Finish::Chrome;
int gen = 0;

void apply(Cua::Finish f) {
    const auto& s = kSpecs[(int) f];
    const Colour panel(s.panel), panelHi(s.panelHi), panel2(s.panel2), wellC(s.well), bone(s.bone), acc(s.acc), acc2(s.acc2);
    for (int i = 0; i < kNumTokens; ++i) previous[i] = *kTokens[i];
    voidCol = Colour(s.voidC);
    plateTop = panelHi;
    plateBottom = panel;
    Cua::bg = panel2;
    Cua::side = panel.interpolatedWith(voidCol, 0.55f);
    Cua::well = wellC;
    Cua::raised = panelHi;
    Cua::line = Colour(s.edge);
    Cua::lineHi = Colour(s.edgeHi);
    Cua::grid = wellC.interpolatedWith(bone, 0.05f);
    Cua::gridMaj = wellC.interpolatedWith(bone, 0.11f);
    Cua::track = Colour(s.edge);
    Cua::ink = bone;
    Cua::dim = Colour(s.steel);
    Cua::faint = Colour(s.dimC);
    Cua::purple = acc;
    Cua::purpleHi = acc.interpolatedWith(Colours::white, 0.35f);
    Cua::purpleLo = acc2;
    Cua::onAccent = Colour(s.accInk);
    Cua::shade = acc.interpolatedWith(bone, 0.3f);
    Cua::bass = wellC.interpolatedWith(acc2, 0.45f);
    Cua::alt = Colour(s.alt);
    Cua::altPale = wellC.interpolatedWith(Colour(s.alt), 0.38f);
    // reference / sample material: the accent's complement, about 150 degrees round the wheel, softened
    Cua::refTone = Colour(s.ref);
    Cua::refPale = wellC.interpolatedWith(Colour(s.ref), 0.38f);
    Cua::knobHi = Colour(s.knobHi);
    Cua::knobMid = Colour(s.knobMid);
    Cua::knobLo = Colour(s.knobLo);
    Cua::knobCap = Colour(s.knobCap);
    Cua::knobRim = acc.withAlpha(0.4f);
    Cua::ok = Colour(0xff34d399);
    Cua::warn = Colour(0xfff59e0b);
    current = f;
    ++gen;
}

std::string settingsPath() {
#if JUCE_MAC
    return File::getSpecialLocation(File::userHomeDirectory)
        .getChildFile("Library/Application Support/Chained Up Audio/finish.txt").getFullPathName().toStdString();
#else
    return File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile("Chained Up Audio/finish.txt").getFullPathName().toStdString();
#endif
}

bool parse(const std::string& s, Cua::Finish& out) {
    if (s.rfind("chrome", 0) == 0) { out = Cua::Finish::Chrome; return true; }
    if (s.rfind("frost", 0) == 0)  { out = Cua::Finish::Frost; return true; }
    if (s.rfind("lime", 0) == 0)   { out = Cua::Finish::Lime; return true; }
    return false;
}

// shortcut: Sunset is only reachable from CUA_FINISH (snapshot mock-ups); add it to parse() and the picker to ship it.
bool parseEnv(const std::string& s, Cua::Finish& out) {
    if (s.rfind("sunset", 0) == 0) { out = Cua::Finish::Sunset; return true; }
    return parse(s, out);
}

bool readSaved(Cua::Finish& out) {
    std::ifstream in(settingsPath());
    std::string s;
    return in && std::getline(in, s) && parse(s, out);
}

// Runs at load time, before any editor exists: the snapshot tools can force a finish with CUA_FINISH.
struct Init {
    Init() {
        auto f = Cua::Finish::Chrome;
        if (const char* e = std::getenv("CUA_FINISH"); e == nullptr || !parseEnv(e, f)) readSaved(f);
        apply(f);
        apply(f); // twice, so "previous" matches too
    }
} init;

ListenerList<Cua::FinishListener>& listeners() {
    static ListenerList<Cua::FinishListener> l;
    return l;
}

const String kMono { "Menlo" }, kDisplay { "DIN Condensed" };

} // namespace

namespace Cua {

Finish finish() { return current; }
int generation() { return gen; }

void setFinish(Finish f, bool persist) {
    if (f == current) return;
    apply(f);
    if (persist) {
        const File file { String(settingsPath()) };
        file.getParentDirectory().createDirectory();
        file.replaceWithText(finishName(f).toLowerCase());
    }
    listeners().call([](FinishListener& l) { l.finishChanged(); });
}

String finishName(Finish f) { return f == Finish::Sunset ? "Sunset" : f == Finish::Frost ? "Frost" : f == Finish::Lime ? "Lime" : "Chrome"; }
String finishDetail(Finish f) {
    return f == Finish::Sunset ? "Violet night + sunset" : f == Finish::Frost ? "Cryo titanium + ice" : f == Finish::Lime ? "Gunmetal + anodized lime" : "Liquid mercury + UV";
}
Colour finishSwatch(Finish f) { return Colour(kSpecs[(int) f].acc); }

void addListener(FinishListener* l) { listeners().add(l); }
void removeListener(FinishListener* l) { listeners().remove(l); }

void refreshTree(Component& root) {
    std::function<void(Component&)> remap = [&](Component& c) {
        auto& props = c.getProperties();
        for (int i = 0; i < props.size(); ++i) {
            const auto name = props.getName(i).toString();
            if (!name.startsWith("jcclr_")) continue;
            const auto argb = (uint32) (int) props.getValueAt(i);
            for (int t = 0; t < kNumTokens; ++t)
                if (previous[t].getARGB() == argb) { props.set(props.getName(i), (int) kTokens[t]->getARGB()); break; }
        }
        for (auto* ch : c.getChildren()) remap(*ch);
    };
    remap(root);
    root.sendLookAndFeelChange();
    root.repaint();
}

// ==================================================================================== fonts

// The musicbydame.com faces, loaded once from the embedded font data: Bolden Display for headings,
// Apfel Grotezk (Regular, Mittel for bold) for text. Their caps match DIN Condensed's, and Apfel is
// scaled up 6 % to sit at the system font's optical size, so every layout keeps its proportions.
static Typeface::Ptr brandFace(const unsigned char* data, std::size_t size) {
    return Typeface::createSystemTypefaceFor(data, size);
}
static const Typeface::Ptr& bolden() {
    static const Typeface::Ptr t = brandFace(cua::fonts::bolden, cua::fonts::boldenSize);
    return t;
}
static const Typeface::Ptr& apfel(bool mittel) {
    static const Typeface::Ptr r = brandFace(cua::fonts::apfelRegular, cua::fonts::apfelRegularSize);
    static const Typeface::Ptr m = brandFace(cua::fonts::apfelMittel, cua::fonts::apfelMittelSize);
    return mittel ? m : r;
}
constexpr float kApfelScale = 1.06f;

Font display(float h) {
    if (auto& t = bolden()) return Font(FontOptions(t).withHeight(h)).withExtraKerningFactor(0.01f);
    return Font(FontOptions(kDisplay, h, Font::bold)).withExtraKerningFactor(0.02f);
}
// Readouts and captions: Apfel with every digit one width (see tools/make-brand-fonts.py), so
// changing values don't jitter. 1.03x keeps the digits as wide as Menlo's were.
static const Typeface::Ptr& apfelTab(bool mittel) {
    static const Typeface::Ptr r = brandFace(cua::fonts::apfelRegularTab, cua::fonts::apfelRegularTabSize);
    static const Typeface::Ptr m = brandFace(cua::fonts::apfelMittelTab, cua::fonts::apfelMittelTabSize);
    return mittel ? m : r;
}
constexpr float kTabScale = 1.03f;
Font mono(float h) {
    if (auto& t = apfelTab(false)) return Font(FontOptions(t).withHeight(h * kTabScale));
    return Font(FontOptions(kMono, h, Font::plain));
}
Font captionFace(float h) {
    if (auto& t = apfelTab(true)) return Font(FontOptions(t).withHeight(h * kTabScale));
    return Font(FontOptions(kMono, h, Font::plain));
}
bool isMonoFace(const Font& f) {
    const auto n = f.getTypefaceName();
    return n == kMono || n.endsWith(" Tab");
}

// ==================================================================================== painting

void paintChassis(Graphics& g, Rectangle<int> bounds, int sideW) {
    const auto r = bounds.toFloat();
    g.setGradientFill(ColourGradient(plateTop, 0, r.getY(), plateBottom, 0, r.getBottom(), false));
    g.fillRect(r);
    // brushed sheen: a faint accent glow from the top-right corner
    g.setGradientFill(ColourGradient(purple.withAlpha(0.07f), r.getRight(), r.getY(), Colours::transparentBlack, r.getRight() - r.getWidth() * 0.6f,
                                     r.getY() + r.getHeight() * 0.7f, true));
    g.fillRect(r);

    // top bar strip above the main column
    const auto top = Rectangle<float>((float) sideW, r.getY(), r.getWidth() - (float) sideW, 52.0f);
    g.setGradientFill(ColourGradient(ink.withAlpha(0.035f), 0, top.getY(), Colours::transparentBlack, 0, top.getBottom(), false));
    g.fillRect(top);
    g.setColour(line);
    g.fillRect(top.withTop(top.getBottom() - 1.0f));

    // sidebar
    const auto sb = r.withWidth((float) sideW);
    g.setColour(side);
    g.fillRect(sb);
    if (current == Finish::Sunset) { // the sidebar sits in the evening sky, faintly (as in the Dame hub)
        ColourGradient sky(Colour(0x294b3bd0), 0, sb.getY(), Colour(0x14ff8c46), 0, sb.getBottom(), false);
        sky.addColour(0.55, Colour(0x1a96187a));
        g.setGradientFill(sky);
        g.fillRect(sb);
    }
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.06f), sb.getX(), sb.getY(), Colours::black.withAlpha(0.3f),
                                     sb.getX() + sb.getWidth() * 0.2f, sb.getBottom(), false));
    g.fillRect(sb);
    // accent glow from the top-left of the sidebar (radial-gradient(120% 55% at 15% 0%, --acc-glow))
    g.setGradientFill(ColourGradient(purple.withAlpha(0.22f), sb.getX() + sb.getWidth() * 0.15f, sb.getY(), Colours::transparentBlack,
                                     sb.getX() + sb.getWidth() * 0.15f, sb.getY() + jmin(sb.getHeight() * 0.32f, sb.getWidth() * 1.1f), true));
    g.fillRect(sb);
    // and from the top centre of the main column
    const auto mainR = r.withTrimmedLeft((float) sideW);
    g.setGradientFill(ColourGradient(purple.withAlpha(0.10f), mainR.getCentreX(), mainR.getY(), Colours::transparentBlack,
                                     mainR.getCentreX() + mainR.getWidth() * 0.45f, mainR.getY(), true));
    g.fillRect(mainR.withHeight(mainR.getHeight() * 0.5f));
    g.setColour(line);
    g.fillRect(Rectangle<float>(16.0f, 68.0f, (float) sideW - 32.0f, 1.0f));
    g.setColour(lineHi);
    g.fillRect(Rectangle<float>((float) sideW, r.getY(), 1.0f, r.getHeight()));
}

static Image finishIcon(const unsigned char* data, int size) {
    auto source = ImageCache::getFromMemory(data, size);
    if (current == Finish::Chrome || !source.isValid()) return source;

    // Each embedded PNG has a distinct address. Reserve one cache key per alternate finish.
    const auto key = reinterpret_cast<intptr_t>(data + static_cast<int>(current));
    auto tinted = ImageCache::getFromHashCode(key);
    if (tinted.isValid()) return tinted;

    tinted = source.createCopy();
    const auto& spec = kSpecs[static_cast<int>(current)];
    ColourGradient palette(Colour(spec.voidC), 0, 0, Colour(spec.knobHi), 1, 0, false);
    palette.addColour(0.15, Colour(spec.edge));
    palette.addColour(0.35, Colour(spec.acc2));
    palette.addColour(0.60, Colour(spec.acc));
    palette.addColour(0.85, Colour(current == Finish::Sunset ? spec.alt : spec.bone));
    Image::BitmapData pixels(tinted, Image::BitmapData::readWrite);
    for (int y = 0; y < pixels.height; ++y) {
        for (int x = 0; x < pixels.width; ++x) {
            const auto original = pixels.getPixelColour(x, y);
            pixels.setPixelColour(x, y, palette.getColourAtPosition(original.getPerceivedBrightness())
                                            .withAlpha(original.getAlpha()));
        }
    }
    ImageCache::addImageToCache(tinted, key);
    return tinted;
}

Image pluginIcon(const String& name) {
    using namespace cua::brand;
    const auto n = name.toUpperCase();
    if (n == "UMBRA") return finishIcon(umbra, (int) umbraSize);
    if (n == "TRANZIT") return finishIcon(tranzit, (int) tranzitSize);
    if (n == "ECLIPZE") return finishIcon(eclipze, (int) eclipzeSize);
    if (n == "QUAZAR") return finishIcon(quazar, (int) quazarSize);
    if (n == "FUZION") return finishIcon(fuzion, (int) fuzionSize);
    if (n == "IMPLOZION") return finishIcon(implozion, (int) implozionSize);
    if (n == "PRYZM") return finishIcon(pryzm, (int) pryzmSize);
    if (n == "STARBURZT") return finishIcon(starburzt, (int) starburztSize);
    if (n == "SEIZMIC" || n == "SEIZMIC FX") return finishIcon(seizmic, (int) seizmicSize);
    if (n == "CHRONOZ") return finishIcon(chronoz, (int) chronozSize);
    return ImageCache::getFromMemory(cuMonogram, (int) cuMonogramSize);
}

void paintBrand(Graphics& g, const String& name, const String& subtitle, float y, int sideW) {
    const auto ir = Rectangle<float>(22, y - 1, 44, 44);
    const auto n = name.toUpperCase();
    const bool hasTileIcon = n == "UMBRA" || n == "TRANZIT" || n == "ECLIPZE" || n == "QUAZAR" || n == "FUZION" || n == "IMPLOZION" || n == "PRYZM" || n == "STARBURZT" || n == "SEIZMIC" || n == "SEIZMIC FX" || n == "CHRONOZ";
    const auto icon = pluginIcon(name);
    if (icon.isValid()) {
        if (hasTileIcon) {
            // a soft drop shadow only for opaque square tile icons, never behind the freeform CU monogram
            g.setColour(Colours::black.withAlpha(0.45f));
            g.fillRoundedRectangle(ir.translated(0, 2).reduced(1), 10.0f);
        }
        g.setOpacity(1.0f); // drawImage takes the current colour's alpha
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(icon, ir, RectanglePlacement::centred);
    }
    const float tx = ir.getRight() + 12;
    g.setColour(ink);
    g.setFont(display(31.0f));
    g.drawText(name, Rectangle<float>(tx, y - 2, 190, 30), Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.setColour(dim);
    const float tw = (float) sideW - 34.0f - tx; // leave room for the finish menu button
    g.drawFittedText(subtitle, Rectangle<float>(tx, y + 27, tw, 15).toNearestInt(), Justification::centredLeft, 1, 0.8f);
}

// CHAINED UP AUDIO (Bolden Display) x [DAME star]; drops words if the stretch is too narrow.
void paintMakerMark(Graphics& g, Rectangle<float> gap) {
    static const Path star = Drawable::parseSVGPath(umbra_brand::kDameStarPath);
    const float h = jmin(28.0f, gap.getHeight());
    const float starSize = jmin(26.0f, gap.getHeight() - 2.0f);
    const float xw = 20.0f; // the "x" between CHAINED UP AUDIO and the DAME star, with its spacing
    const String words = "CHAINED UP AUDIO";
    const auto font = display(16.0f);
    const float ww = GlyphArrangement::getStringWidth(font, words) + 2.0f;
    const float full = ww + xw + starSize;
    const float avail = gap.getWidth() - 4.0f;
    if (avail < starSize) return;
    const bool withWords = avail >= full;
    auto r = Rectangle<float>(withWords ? full : starSize, h).withCentre(gap.getCentre());
    if (withWords) {
        g.setColour(dim);
        g.setFont(font);
        g.drawText(words, r.removeFromLeft(ww), Justification::centredLeft, false);
        const auto xr = r.removeFromLeft(xw).withSizeKeepingCentre(7.5f, 7.5f);
        g.setColour(dim);
        g.drawLine(Line<float>(xr.getTopLeft(), xr.getBottomRight()), 1.5f);
        g.drawLine(Line<float>(xr.getBottomLeft(), xr.getTopRight()), 1.5f);
    }
    const auto sr = r.removeFromLeft(starSize).withSizeKeepingCentre(starSize, starSize);
    const auto tx = star.getTransformToScaleToFit(sr, true);
    g.setColour(ink.withAlpha(0.95f));
    g.fillPath(star, tx);
    g.setColour(ink.withAlpha(0.45f));
    g.strokePath(star, PathStrokeType(0.55f), tx);
}

void paintCard(Graphics& g, Rectangle<float> r, bool tick) {
    constexpr float rad = 9.0f;
    // Liquid Glass translucent card body with directional specular top sheen
    ColourGradient glass(Colours::white.withAlpha(0.085f), r.getX(), r.getY(),
                         voidCol.withAlpha(0.72f), r.getX(), r.getBottom(), false);
    glass.addColour(0.32, bg.interpolatedWith(raised, 0.35f).withAlpha(0.82f));
    g.setGradientFill(glass);
    g.fillRoundedRectangle(r, rad);

    // Subtle specular top rim highlight + crisp glass edge
    g.setColour(Colours::white.withAlpha(0.14f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.24f), r.getX() + 12.0f, r.getY() + 1.0f,
                                     Colours::transparentWhite, r.getRight() - 12.0f, r.getY() + 1.0f, false));
    g.fillRect(Rectangle<float>(r.getX() + rad, r.getY() + 0.5f, jmax(0.0f, r.getWidth() - rad * 2.0f), 1.0f));
    if (tick) {
        g.setColour(purple);
        g.fillRoundedRectangle(Rectangle<float>(r.getX() + 12.0f, r.getY(), 26.0f, 2.0f), 1.0f);
    }
}

void paintWell(Graphics& g, Rectangle<float> r) {
    constexpr float rad = 7.0f;
    g.setColour(well);
    g.fillRoundedRectangle(r, rad);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.52f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 18.0f, false));
    g.fillRoundedRectangle(r.withHeight(jmin(18.0f, r.getHeight())), rad);
    g.setColour(Colours::white.withAlpha(0.13f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
}

void paintChip(Graphics& g, Rectangle<float> r, Colour dot, const String& text) {
    constexpr float rad = 6.0f;
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.07f), 0, r.getY(), well.withAlpha(0.88f), 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, rad);
    g.setColour(Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
    const auto d = Rectangle<float>(0, 0, 6.5f, 6.5f).withCentre({ r.getX() + 14.0f, r.getCentreY() });
    g.setColour(dot.withAlpha(0.32f));
    g.fillEllipse(d.expanded(3.0f));
    g.setColour(dot);
    g.fillEllipse(d);
    g.setColour(ink);
    g.setFont(mono(11.5f));
    g.drawText(text, r.withTrimmedLeft(26).withTrimmedRight(6), Justification::centredLeft);
}

void paintDisplayWell(Graphics& g, Rectangle<float> r) {
    constexpr float rad = 10.0f;
    g.setGradientFill(ColourGradient(Colour(0xff030305), 0, r.getY(), well.interpolatedWith(voidCol, 0.3f).brighter(0.08f), 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, rad);
    {   // radial-gradient(75% 48% at 50% 100%, --acc-glow)
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, rad);
        g.reduceClipRegion(clip);
        const float sy = 0.48f * r.getHeight() / (0.75f * r.getWidth()); // squash a circle into the 75% x 48% ellipse
        g.addTransform(AffineTransform::scale(1.0f, sy, r.getCentreX(), r.getBottom()));
        g.setGradientFill(ColourGradient(purple.withAlpha(0.22f), r.getCentreX(), r.getBottom(), Colours::transparentBlack,
                                         r.getCentreX() + r.getWidth() * 0.75f, r.getBottom(), true));
        g.fillRect(Rectangle<float>(r.getX(), r.getBottom() - r.getHeight() / sy, r.getWidth(), r.getHeight() / sy));
    }
    // inset 0 18px 42px black: the well falls away under its top edge
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.6f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 42.0f, false));
    g.fillRoundedRectangle(r.withHeight(jmin(42.0f, r.getHeight())), rad);
    g.setColour(Colours::white.withAlpha(0.15f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.16f), r.getCentreX(), r.getY(), Colours::transparentWhite, r.getX() + rad, r.getY(), false));
    g.fillRect(Rectangle<float>(r.getX() + rad, r.getY() + 0.5f, r.getWidth() - rad * 2.0f, 1.0f));
}

Rectangle<float> paintLegend(Graphics& g, float x, float y, std::initializer_list<std::pair<Colour, String>> items) {
    const auto f = ChainedUpLookAndFeel::font(11.0f);
    float w = 24.0f - 14.0f;
    for (auto& it : items) w += 10.0f + 6.0f + GlyphArrangement::getStringWidth(f, it.second) + 14.0f;
    const auto pill = Rectangle<float>(x, y, w, 24.0f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.07f), 0, pill.getY(), Colour(0xff08080d).withAlpha(0.72f), 0, pill.getBottom(), false));
    g.fillRoundedRectangle(pill, 7.0f);
    g.setColour(Colours::white.withAlpha(0.11f));
    g.drawRoundedRectangle(pill.reduced(0.5f), 7.0f, 1.0f);
    g.setColour(Colours::white.withAlpha(0.18f));
    g.fillRect(Rectangle<float>(pill.getX() + 7.0f, pill.getY() + 0.5f, pill.getWidth() - 14.0f, 1.0f));
    g.setFont(f);
    float cx = pill.getX() + 12.0f;
    for (auto& it : items) {
        g.setColour(it.first);
        g.fillRoundedRectangle(Rectangle<float>(cx, pill.getCentreY() - 1.25f, 10.0f, 2.5f), 1.25f);
        cx += 16.0f;
        const float tw = GlyphArrangement::getStringWidth(f, it.second);
        g.setColour(dim);
        g.drawText(it.second, Rectangle<float>(cx, pill.getY(), tw + 2.0f, pill.getHeight()), Justification::centredLeft);
        cx += tw + 14.0f;
    }
    return pill;
}

void paintHeading(Graphics& g, const String& text, Rectangle<float> r, Justification j, float size) {
    if (j.testFlags(Justification::left)) { // section title: a short glowing accent bar before the words
        const auto bar = Rectangle<float>(2.5f, size * 0.46f).withPosition(r.getX(), r.getCentreY() - size * 0.23f - 1.0f);
        g.setColour(purple.withAlpha(0.22f));
        g.fillRoundedRectangle(bar.expanded(2.0f), 2.0f);
        g.setColour(purple);
        g.fillRoundedRectangle(bar, 1.0f);
        r.removeFromLeft(9.5f);
    }
    g.setColour(ink);
    g.setFont(display(size));
    g.drawText(text.toUpperCase(), r, j);
}

} // namespace Cua

// ==================================================================================== finish picker

namespace cua {

namespace {
// swatch gradients, light to deep, one per finish (Chrome, Frost, Lime)
const uint32 kSwatch[4][3] = { { 0xffeaeaf4, 0xffa288e3, 0xff5a189a },
                               { 0xfff2faff, 0xff9fd4ff, 0xff1e6aa5 },
                               { 0xffb6ff00, 0xff4b7300, 0xff151a11 },
                               { 0xff7a5cff, 0xffff5fa2, 0xffffa24d } };

void paintSwatch(Graphics& g, Rectangle<float> s, int i) {
    ColourGradient grad(Colour(kSwatch[i][0]), s.getX(), s.getY(), Colour(kSwatch[i][2]), s.getRight(), s.getBottom(), false);
    grad.addColour(0.48, Colour(kSwatch[i][1]));
    g.setGradientFill(grad);
    g.fillRect(s);
    g.setColour(Colours::black.withAlpha(0.55f));
    g.drawRect(s, 1.0f);
}

// The finish's own mark (the chain-star in chrome, frost or lime), decoded once and cached.
Image finishMark(int i) {
    switch (i) {
        case 1: return ImageCache::getFromMemory(cua::marks::frost, (int) cua::marks::frostSize);
        case 2: return ImageCache::getFromMemory(cua::marks::lime, (int) cua::marks::limeSize);
        default: return ImageCache::getFromMemory(cua::marks::chrome, (int) cua::marks::chromeSize);
    }
}

// The side menu: covers the editor, slides a panel over the sidebar, dims the rest.
// Click outside the panel, the close mark or press Escape to close; Up/Down switch finishes.
class FinishMenu : public Component {
public:
    FinishMenu(int sideWidth, std::function<void()> close) : sideW(sideWidth), onClose(std::move(close)) {
        setTitle("Finish menu");
        setWantsKeyboardFocus(true);
        opened = Time::getMillisecondCounterHiRes();
    }

    void paint(Graphics& g) override {
        const float e = eased();
        g.setColour(Colours::black.withAlpha(0.34f * e));
        g.fillRect(getLocalBounds().toFloat().withTrimmedLeft((float) sideW * e));

        Graphics::ScopedSaveState ss(g);
        g.addTransform(AffineTransform::translation(-(1.0f - e) * (float) sideW, 0.0f));
        const auto pnl = panel();
        g.setGradientFill(ColourGradient(Cua::side.brighter(0.04f), 0, 0, Cua::side, 0, pnl.getBottom(), false));
        g.fillRect(pnl);
        g.setColour(Cua::lineHi);
        g.fillRect(pnl.withLeft(pnl.getRight() - 1.0f));
        g.setColour(Colours::black.withAlpha(0.35f));
        g.fillRect(Rectangle<float>(pnl.getRight(), 0, 6, pnl.getHeight()).withWidth(1.0f).translated(1, 0));

        // header
        g.setFont(Cua::mono(10.0f).withExtraKerningFactor(0.12f));
        g.setColour(Cua::faint);
        g.drawText("THEME // HARDWARE FINISH", Rectangle<float>(16, 18, pnl.getWidth() - 56, 14), Justification::centredLeft);
        const auto cr = closeRect();
        g.setColour(hoverClose ? Cua::ink : Cua::dim);
        g.drawLine(cr.getX() + 5, cr.getY() + 5, cr.getRight() - 5, cr.getBottom() - 5, 1.4f);
        g.drawLine(cr.getRight() - 5, cr.getY() + 5, cr.getX() + 5, cr.getBottom() - 5, 1.4f);
        Cua::paintHeading(g, "Finish", Rectangle<float>(16, 38, pnl.getWidth() - 32, 26), Justification::centredLeft, 26.0f);
        g.setFont(Cua::mono(10.0f));
        g.setColour(Cua::dim);
        g.drawText("Re-skins every Chained Up plug-in", Rectangle<float>(16, 66, pnl.getWidth() - 32, 14), Justification::centredLeft);
        g.setColour(Cua::line);
        g.fillRect(Rectangle<float>(16, 90, pnl.getWidth() - 32, 1));

        for (int i = 0; i < 3; ++i) paintRow(g, i);

        g.setFont(Cua::mono(9.5f));
        g.setColour(Cua::faint);
        g.drawText("Esc closes  " + String(CharPointer_UTF8("\xc2\xb7")) + "  Up / Down switch", Rectangle<float>(16, pnl.getBottom() - 30, pnl.getWidth() - 32, 14),
                   Justification::centredLeft);
    }

    void mouseMove(const MouseEvent& e) override {
        int h = -1;
        for (int i = 0; i < 3; ++i) if (row(i).contains(e.position)) h = i;
        const bool hc = closeRect().expanded(4).contains(e.position);
        if (h != hover || hc != hoverClose) {
            hover = h;
            hoverClose = hc;
            setMouseCursor(h >= 0 || hc ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
            repaint();
        }
    }
    void mouseExit(const MouseEvent&) override { hover = -1; hoverClose = false; repaint(); }
    void mouseUp(const MouseEvent& e) override {
        if (!panel().contains(e.position) || closeRect().expanded(4).contains(e.position)) { onClose(); return; }
        for (int i = 0; i < 3; ++i)
            if (row(i).contains(e.position)) Cua::setFinish((Cua::Finish) i, true);
    }
    bool keyPressed(const KeyPress& k) override {
        if (k == KeyPress::escapeKey) { onClose(); return true; }
        const int cur = (int) Cua::finish();
        if (k == KeyPress::upKey) { Cua::setFinish((Cua::Finish) ((cur + 2) % 3), true); return true; }
        if (k == KeyPress::downKey) { Cua::setFinish((Cua::Finish) ((cur + 1) % 3), true); return true; }
        return false;
    }

private:
    float eased() const {
        const float t = jlimit(0.0f, 1.0f, (float) ((Time::getMillisecondCounterHiRes() - opened) / 170.0));
        return 1.0f - std::pow(1.0f - t, 3.0f);
    }
    Rectangle<float> panel() const { return { 0.0f, 0.0f, (float) sideW, (float) getHeight() }; }
    Rectangle<float> closeRect() const { return { (float) sideW - 36.0f, 13.0f, 22.0f, 22.0f }; }
    Rectangle<float> row(int i) const { return { 16.0f, 104.0f + (float) i * 80.0f, (float) sideW - 32.0f, 70.0f }; }

    void paintRow(Graphics& g, int i) {
        const auto f = (Cua::Finish) i;
        const bool on = Cua::finish() == f, hot = hover == i;
        const auto r = row(i);
        g.setColour(Cua::raised.withAlpha(hot ? 0.95f : 0.6f));
        g.fillRect(r);
        g.setColour(on ? Cua::purple : hot ? Cua::lineHi : Cua::line);
        g.drawRect(r, on ? 1.4f : 1.0f);
        if (on) { g.setColour(Cua::purple); g.fillRect(r.withWidth(3.0f)); }

        const auto mark = finishMark(i);
        const auto mr = Rectangle<float>(r.getX() + 8, r.getCentreY() - 22, 44, 44);
        if (mark.isValid()) {
            g.setOpacity(on || hot ? 1.0f : 0.8f);
            g.setImageResamplingQuality(Graphics::highResamplingQuality);
            g.drawImage(mark, mr, RectanglePlacement::centred);
            g.setOpacity(1.0f);
        } else {
            paintSwatch(g, mr.reduced(6.0f), i);
        }

        const float tx = r.getX() + 58, tw = r.getWidth() - 58 - 52;
        g.setColour(Cua::ink);
        g.setFont(Cua::display(21.0f));
        g.drawText(Cua::finishName(f).toUpperCase(), Rectangle<float>(tx, r.getY() + 9, tw, 22), Justification::centredLeft);
        g.setFont(Cua::mono(9.5f));
        g.setColour(Cua::dim);
        g.drawText(Cua::finishDetail(f), Rectangle<float>(tx, r.getY() + 33, tw + 40, 13), Justification::centredLeft, true);
        g.setColour(Cua::faint);
        g.drawText("#" + Cua::finishSwatch(f).toDisplayString(false), Rectangle<float>(tx, r.getY() + 48, tw, 13), Justification::centredLeft);

        const auto pill = Rectangle<float>(r.getRight() - 46, r.getY() + 10, 34, 18);
        g.setFont(Cua::mono(9.5f).withExtraKerningFactor(0.1f));
        if (on) {
            g.setColour(Cua::purple);
            g.fillRect(pill);
            g.setColour(Cua::onAccent);
            g.drawText("ON", pill, Justification::centred);
        } else {
            g.setColour(hot ? Cua::dim : Cua::lineHi);
            g.drawRect(pill, 1.0f);
            g.setColour(hot ? Cua::ink : Cua::dim);
            g.drawText("SET", pill, Justification::centred);
        }
    }

    const int sideW;
    std::function<void()> onClose;
    double opened = 0.0;
    int hover = -1;
    bool hoverClose = false;
    // repaints only while the panel slides in
    VBlankAttachment vblank { this, [this](double) { if (Time::getMillisecondCounterHiRes() - opened < 220.0) repaint(); } };
};
} // namespace

FinishPicker::FinishPicker() {
    Cua::addListener(this);
    setTitle("Finish menu");
    lastSeen = File(String(settingsPath())).getLastModificationTime();
    startTimer(1000);
}

FinishPicker::~FinishPicker() {
    stopTimer();
    Cua::removeListener(this);
    menu.reset();
}

void FinishPicker::paint(Graphics& g) {
    const auto b = getLocalBounds().toFloat();
    // the current finish's swatch on top, a small menu glyph under it
    const auto s = Rectangle<float>(12.0f, 12.0f).withCentre({ b.getCentreX(), 8.0f });
    paintSwatch(g, s, (int) Cua::finish());
    if (hover || isMenuOpen()) {
        g.setColour(isMenuOpen() ? Cua::purple : Cua::dim);
        g.drawRect(s.expanded(2.0f), 1.0f);
    }
    g.setColour(isMenuOpen() ? Cua::purple : hover ? Cua::ink : Cua::dim);
    for (int i = 0; i < 3; ++i) g.fillRect(Rectangle<float>(b.getCentreX() - 5.0f, 22.0f + (float) i * 5.0f, 10.0f, 1.4f));
}

String FinishPicker::getTooltip() {
    return "Finish: " + Cua::finishName(Cua::finish()) + ". Click for the finish menu (Chrome, Frost, Lime).";
}

void FinishPicker::mouseEnter(const MouseEvent&) {
    hover = true;
    setMouseCursor(MouseCursor::PointingHandCursor);
    repaint();
}

void FinishPicker::mouseExit(const MouseEvent&) {
    hover = false;
    repaint();
}

void FinishPicker::mouseUp(const MouseEvent&) {
    if (isMenuOpen()) closeMenu();
    else showMenu();
}

void FinishPicker::showMenu() {
    auto* parent = getParentComponent();
    if (parent == nullptr || menu != nullptr) return;
    const int sideW = getRight() + 14; // boundsFor() puts the picker 30 px in from the sidebar's edge
    SafePointer<FinishPicker> safe(this);
    menu = std::make_unique<FinishMenu>(sideW, [safe] {
        // closing is requested from inside the menu's own callbacks: delete it afterwards
        MessageManager::callAsync([safe] { if (safe != nullptr) safe->closeMenu(); });
    });
    menu->setBounds(parent->getLocalBounds());
    parent->addAndMakeVisible(*menu);
    menu->toFront(true);
    menu->grabKeyboardFocus();
    repaint();
}

void FinishPicker::closeMenu() {
    menu.reset();
    repaint();
}

void FinishPicker::timerCallback() {
    // another Chained Up plug-in may have switched the finish
    const auto t = File(String(settingsPath())).getLastModificationTime();
    if (t == lastSeen) return;
    lastSeen = t;
    if (Cua::Finish f; readSaved(f)) Cua::setFinish(f, false);
}

void FinishPicker::finishChanged() {
    lastSeen = File(String(settingsPath())).getLastModificationTime();
    if (auto* ed = findParentComponentOfClass<AudioProcessorEditor>()) Cua::refreshTree(*ed);
    else if (auto* top = getTopLevelComponent()) Cua::refreshTree(*top);
    else repaint();
}

} // namespace cua

// ==================================================================================== look and feel

namespace {
constexpr int kPillH = 22;
bool isCaption(const Label& l) { return Cua::isMonoFace(l.getFont()) && l.getFont().getHeight() < 11.5f * Cua::kTabScale; }
} // namespace

ChainedUpLookAndFeel::ChainedUpLookAndFeel() {
    Cua::addListener(this);
    applyColours();
}

ChainedUpLookAndFeel::~ChainedUpLookAndFeel() { Cua::removeListener(this); }

void ChainedUpLookAndFeel::applyColours() {
    setColour(ResizableWindow::backgroundColourId, Cua::bg);
    setColour(Label::textColourId, Cua::ink);
    setColour(Slider::textBoxTextColourId, Cua::ink);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Cua::purple.withAlpha(0.3f));
    setColour(TextEditor::backgroundColourId, Cua::well);
    setColour(TextEditor::textColourId, Cua::ink);
    setColour(TextEditor::highlightColourId, Cua::purple.withAlpha(0.3f));
    setColour(TextEditor::highlightedTextColourId, Cua::ink);
    setColour(TextEditor::outlineColourId, Cua::lineHi);
    setColour(TextEditor::focusedOutlineColourId, Cua::purple);
    setColour(CaretComponent::caretColourId, Cua::purple);
    setColour(ComboBox::backgroundColourId, Cua::well);
    setColour(ComboBox::textColourId, Cua::ink);
    setColour(ComboBox::outlineColourId, Cua::lineHi);
    setColour(ComboBox::arrowColourId, Cua::dim);
    setColour(PopupMenu::backgroundColourId, Cua::raised);
    setColour(PopupMenu::textColourId, Cua::ink);
    setColour(PopupMenu::headerTextColourId, Cua::dim);
    setColour(PopupMenu::highlightedBackgroundColourId, Cua::purple.withAlpha(0.2f));
    setColour(PopupMenu::highlightedTextColourId, Cua::ink);
    setColour(TextButton::buttonColourId, Cua::raised);
    setColour(TextButton::buttonOnColourId, Cua::purple);
    setColour(TextButton::textColourOffId, Cua::dim);
    setColour(TextButton::textColourOnId, Cua::onAccent);
    setColour(TooltipWindow::backgroundColourId, Cua::raised);
    setColour(TooltipWindow::textColourId, Cua::ink);
    setColour(TooltipWindow::outlineColourId, Cua::lineHi);
    setColour(ScrollBar::thumbColourId, Cua::lineHi);
    setColour(ListBox::backgroundColourId, Cua::well);
    setColour(ListBox::textColourId, Cua::ink);
    setColour(AlertWindow::backgroundColourId, Cua::raised);
    setColour(AlertWindow::textColourId, Cua::ink);
    setColour(AlertWindow::outlineColourId, Cua::lineHi);
}

Font ChainedUpLookAndFeel::font(float height, bool bold) {
    if (auto& t = Cua::apfel(bold)) return Font(FontOptions(t).withHeight(height * Cua::kApfelScale));
    return Font(FontOptions(height, bold ? Font::bold : Font::plain));
}

// Anything that asks for the default sans (JUCE's own widgets, alert windows) gets Apfel too.
Typeface::Ptr ChainedUpLookAndFeel::getTypefaceForFont(const Font& f) {
    if (f.getTypefaceName() == Font::getDefaultSansSerifFontName())
        if (auto& t = Cua::apfel(f.isBold())) return t;
    return LookAndFeel_V4::getTypefaceForFont(f);
}
Font ChainedUpLookAndFeel::caption() { return Cua::captionFace(10.0f).withExtraKerningFactor(0.14f); }

// ------------------------------------------------------------------------------------ knobs

Slider::SliderLayout ChainedUpLookAndFeel::getSliderLayout(Slider& s) {
    Slider::SliderLayout l;
    if (!s.isRotary()) {
        l.sliderBounds = s.getLocalBounds();
        l.textBoxBounds = s.getLocalBounds();
        return l;
    }
    auto r = s.getLocalBounds();
    auto pill = r.removeFromBottom(kPillH);
    r.removeFromBottom(6);
    l.sliderBounds = r;
    // the value box follows the dial: a little wider than it, never a slab under a small knob, and
    // always 7 px clear of its column so neighbouring boxes and section edges get breathing room
    const int dial = jmin(r.getWidth(), r.getHeight()) / 2 * 2;
    l.textBoxBounds = pill.withSizeKeepingCentre(jmin(pill.getWidth() - 14, jlimit(56, 70, dial + 6)) / 2 * 2, kPillH);
    return l;
}

Label* ChainedUpLookAndFeel::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setJustificationType(Justification::centred);
    l->setFont(Cua::mono(12.0f));
    l->setBorderSize({ 1, 3, 1, 3 }); // values like "-24.0 dB" fit a 60px box
    l->setColour(Label::textColourId, Cua::ink);
    l->setColour(Label::backgroundColourId, Colours::transparentBlack);
    l->setColour(Label::outlineColourId, Colours::transparentBlack);
    l->setColour(TextEditor::backgroundColourId, Cua::well);
    l->setColour(TextEditor::textColourId, Cua::ink);
    l->setColour(TextEditor::highlightColourId, Cua::purple.withAlpha(0.3f));
    return l;
}

// Option A Machined Hardware Knobs: finish-matched brushed metal / cryo-glass / anodized gunmetal
// rotary dials with knurled outer collars, glowing LED indicator arcs, and illuminated pointer notches.
void ChainedUpLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    // even size on a whole-pixel centre, so rings, ticks and the cap land on the pixel grid
    const float size = (float) (jmin(w, h) / 2 * 2);
    const auto c = Point<float>((float) (x + w / 2), (float) (y + h / 2));
    const float angle = start + pos * (end - start);
    const bool enabled = s.isEnabled();
    const bool hero = size >= 90.0f;
    const auto finish = Cua::finish();
    if (!enabled) g.beginTransparencyLayer(0.42f);
    auto pt = [&](float a, float rad) { return Point<float>(c.x + std::sin(a) * rad, c.y - std::cos(a) * rad); };
    const auto col = s.isColourSpecified(Slider::rotarySliderFillColourId) ? s.findColour(Slider::rotarySliderFillColourId) : Cua::purple;
    const auto colHot = col.interpolatedWith(Colours::white, 0.70f);
    const float r = size * 0.40f;
    const float k = size / 46.0f; // stroke widths are calibrated for the 46 px dial

    // subtle outer tick ring
    const int ticks = hero ? 15 : 11;
    const float tIn = r + (hero ? 5.8f : 3.8f) * jmin(1.0f, k), tOut = r + (hero ? 8.6f : 5.6f) * jmin(1.0f, k);
    for (int i = 0; i < ticks; ++i) {
        const float a = start + (end - start) * (float) i / (float) (ticks - 1);
        const bool lit = a <= angle + 0.02f;
        g.setColour(lit ? col.withAlpha(0.76f) : Colours::white.withAlpha(0.11f));
        g.drawLine(Line<float>(pt(a, tIn), pt(a, tOut)), hero ? 1.25f : 1.0f);
    }

    // recessed LED track and multi-pass glowing value arc (start-to-angle, or bipolar from 0)
    const float arcR = r + 0.8f;
    const float thick = hero ? 3.8f : jmax(2.0f, 2.6f * jmin(1.35f, k));
    Path trackArc;
    trackArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour(Colours::black.withAlpha(0.55f));
    g.strokePath(trackArc, PathStrokeType(thick + 1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(Colours::white.withAlpha(0.08f));
    g.strokePath(trackArc, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));

    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength(0.0) * (end - start) : start;
    if (std::abs(angle - from) > 0.001f) {
        Path valueArc;
        valueArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, jmin(from, angle), jmax(from, angle), true);
        g.setColour(col.withAlpha(0.16f));
        g.strokePath(valueArc, PathStrokeType(thick * 2.9f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(col.withAlpha(0.36f));
        g.strokePath(valueArc, PathStrokeType(thick * 1.65f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(col);
        g.strokePath(valueArc, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(colHot.withAlpha(0.88f));
        g.strokePath(valueArc, PathStrokeType(thick * 0.42f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // machined knob body: ambient drop shadow + knurled outer collar + concentric brushed cap
    const float outerR = r * 0.84f;
    const float capR = r * 0.72f;
    const auto outerRect = Rectangle<float>(outerR * 2.0f, outerR * 2.0f).withCentre(c);
    const auto capRect = Rectangle<float>(capR * 2.0f, capR * 2.0f).withCentre(c);

    // soft cast shadow
    {
        const auto sc = c.translated(0.0f, 0.11f * size);
        const float sr = outerR + 0.18f * size;
        ColourGradient sh(Colours::black.withAlpha(0.62f), sc.x, sc.y, Colours::transparentBlack, sc.x + sr, sc.y, true);
        sh.addColour((double) (outerR / sr), Colours::black.withAlpha(0.38f));
        g.setGradientFill(sh);
        g.fillEllipse(Rectangle<float>(sr * 2.0f, sr * 2.0f).withCentre(sc));
    }

    // finish-specific metal tones
    Colour collarHi, collarLo, faceHi, faceMid, faceLo, rimHi;
    if (finish == Cua::Finish::Frost) {
        collarHi = Colour(0xffd6ecff);
        collarLo = Colour(0xff233a52);
        faceHi   = Colour(0xffd2e9fa);
        faceMid  = Colour(0xff7ba2c4);
        faceLo   = Colour(0xff2e4d69);
        rimHi    = Colour(0xffeaf6ff);
    } else if (finish == Cua::Finish::Lime) {
        collarHi = Colour(0xff52594a);
        collarLo = Colour(0xff0b0d09);
        faceHi   = Colour(0xff4a5044);
        faceMid  = Colour(0xff252922);
        faceLo   = Colour(0xff0d0f0b);
        rimHi    = Colour(0xff7d8a6c);
    } else {
        // Chrome (Liquid Mercury + UV) & Sunset
        collarHi = Colour(0xffe8e9f0);
        collarLo = Colour(0xff262730);
        faceHi   = Colour(0xfff0f1f6);
        faceMid  = Colour(0xff9a9ca8);
        faceLo   = Colour(0xff353742);
        rimHi    = Colour(0xffffffff);
    }

    // knurled outer collar
    g.setGradientFill(ColourGradient(collarHi, outerRect.getX(), outerRect.getY(),
                                     collarLo, outerRect.getRight(), outerRect.getBottom(), false));
    g.fillEllipse(outerRect);
    {
        const int knurls = hero ? 64 : 36;
        const float kIn = capR + 0.4f;
        const float kOut = outerR - 0.6f;
        for (int i = 0; i < knurls; ++i) {
            const float ka = MathConstants<float>::twoPi * (float) i / (float) knurls;
            const float light = 0.5f + 0.5f * std::cos(ka + 0.85f); // top-left studio key light
            const bool tooth = (i & 1) == 0;
            g.setColour(tooth ? Colours::white.withAlpha(0.10f + 0.34f * light)
                              : Colours::black.withAlpha(0.28f + 0.40f * (1.0f - light)));
            g.drawLine(Line<float>(pt(ka, kIn), pt(ka, kOut)), hero ? 1.15f : 0.85f);
        }
    }
    // outer bevel ring
    g.setGradientFill(ColourGradient(rimHi.withAlpha(0.65f), c.x, outerRect.getY(),
                                     Colours::black.withAlpha(0.80f), c.x, outerRect.getBottom(), false));
    g.drawEllipse(outerRect.reduced(0.5f), 1.1f);

    // dark machined chamfer groove between knurl collar and brushed cap
    g.setColour(Colours::black.withAlpha(0.78f));
    g.fillEllipse(capRect.expanded(1.2f));

    // concentric brushed metal cap (anisotropic radial sheen wedges clipped to cap)
    {
        Graphics::ScopedSaveState ss(g);
        Path capClip;
        capClip.addEllipse(capRect);
        g.reduceClipRegion(capClip);

        g.setGradientFill(ColourGradient(faceHi, capRect.getX(), capRect.getY(),
                                         faceLo, capRect.getRight(), capRect.getBottom(), false));
        g.fillEllipse(capRect);

        // anisotropic brushed-metal conic wedges (two bright opposing specular lobes + two dark wedges)
        auto drawWedge = [&](float a0, float a1, Colour wc) {
            Path p;
            p.startNewSubPath(c);
            p.lineTo(pt(a0, capR * 1.15f));
            p.lineTo(pt(a1, capR * 1.15f));
            p.closeSubPath();
            g.setColour(wc);
            g.fillPath(p);
        };
        const int slices = 24;
        for (int i = 0; i < slices; ++i) {
            const float a0 = MathConstants<float>::twoPi * (float) i / (float) slices;
            const float a1 = MathConstants<float>::twoPi * (float) (i + 1) / (float) slices;
            const float am = 0.5f * (a0 + a1);
            // cos(2 * (angle - key)) creates authentic twin-lobe brushed aluminum reflections
            const float lobe = std::cos(2.0f * (am + 0.55f));
            if (lobe > 0.0f)
                drawWedge(a0, a1, Colours::white.withAlpha((finish == Cua::Finish::Lime ? 0.14f : 0.28f) * lobe * lobe));
            else
                drawWedge(a0, a1, Colours::black.withAlpha((finish == Cua::Finish::Lime ? 0.34f : 0.26f) * lobe * lobe));
        }

        // fine concentric lathe grooves
        const int rings = hero ? 7 : 3;
        for (int i = 1; i <= rings; ++i) {
            const float rr = capR * (float) i / (float) (rings + 1);
            g.setColour(Colours::white.withAlpha(finish == Cua::Finish::Lime ? 0.035f : 0.055f));
            g.drawEllipse(Rectangle<float>(rr * 2.0f, rr * 2.0f).withCentre(c), 0.6f);
        }

        // Frost finish: translucent frosted sapphire-ice glass dome overlay
        if (finish == Cua::Finish::Frost) {
            ColourGradient cryo(Colour(0xffe6f5ff).withAlpha(0.32f), c.x, c.y - capR * 0.25f,
                                Colour(0xff1e6aa5).withAlpha(0.28f), c.x + capR, c.y + capR * 0.5f, true);
            cryo.addColour(0.65, Colour(0xffa4daff).withAlpha(0.22f));
            g.setGradientFill(cryo);
            g.fillEllipse(capRect);

            const auto dome = Rectangle<float>(capR * 1.35f, capR * 0.72f).withCentre({ c.x, c.y - capR * 0.36f });
            g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.36f), c.x, dome.getY(),
                                             Colours::transparentWhite, c.x, dome.getBottom(), false));
            g.fillEllipse(dome);
        } else if (finish == Cua::Finish::Lime) {
            // subtle acid-lime environmental bounce along the bottom-left bevel
            g.setGradientFill(ColourGradient(Colours::transparentBlack, c.x, c.y,
                                             col.withAlpha(0.14f), c.x, capRect.getBottom(), false));
            g.fillEllipse(capRect);
        }
    }

    // crisp chamfered cap rim highlight
    ColourGradient capRim(rimHi.withAlpha(finish == Cua::Finish::Lime ? 0.42f : 0.75f), c.x, capRect.getY(),
                          Colours::black.withAlpha(0.68f), c.x, capRect.getBottom(), false);
    capRim.addColour(0.5, col.withAlpha(0.22f));
    g.setGradientFill(capRim);
    g.drawEllipse(capRect.reduced(0.5f), hero ? 1.35f : 1.0f);

    // illuminated LED pointer notch (machined slot + glowing accent core)
    const auto p0 = pt(angle, capR * 0.34f);
    const auto p1 = pt(angle, capR * 0.82f);
    const float pw = hero ? 3.0f : 2.1f;
    g.setColour(Colours::black.withAlpha(0.65f));
    g.drawLine(Line<float>(p0, p1), pw + 1.4f);
    g.setColour(col.withAlpha(0.38f));
    g.drawLine(Line<float>(p0, p1), pw * 2.0f);
    g.setColour(col);
    g.drawLine(Line<float>(p0, p1), pw);
    g.setColour(colHot.withAlpha(0.92f));
    g.drawLine(Line<float>(p0, p1), pw * 0.45f);

    if (!enabled) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::drawLabel(Graphics& g, Label& l) {
    if (auto* s = dynamic_cast<Slider*>(l.getParentComponent()); s != nullptr) {
        const float a = s->isEnabled() ? 1.0f : 0.42f;
        if (s->isRotary()) {
            // Liquid Glass value pill under a knob
            const auto r = l.getLocalBounds().toFloat().reduced(0.5f);
            g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.06f * a), 0, r.getY(),
                                             Cua::well.withAlpha(0.92f * a), 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, 5.5f);
            const bool accent = s->isColourSpecified(Slider::rotarySliderFillColourId);
            g.setColour(accent ? s->findColour(Slider::rotarySliderFillColourId).withAlpha(0.55f * a)
                               : Colours::white.withAlpha(0.12f * a));
            g.drawRoundedRectangle(r, 5.5f, 1.0f);
        }
        if (!l.isBeingEdited()) {
            g.setColour(Cua::ink.withMultipliedAlpha(a));
            g.setFont(Cua::mono(12.0f));
            g.drawFittedText(l.getText(), l.getLocalBounds().reduced(3, 0), Justification::centred, 1, 0.8f);
        }
        return;
    }
    if (isCaption(l) && !l.isBeingEdited()) {
        g.setColour(l.findColour(Label::textColourId).withMultipliedAlpha(l.isEnabled() ? 1.0f : 0.5f));
        g.setFont(l.getFont());
        g.drawFittedText(l.getText().toUpperCase(), l.getBorderSize().subtractedFrom(l.getLocalBounds()), l.getJustificationType(), 1, 0.85f);
        return;
    }
    LookAndFeel_V4::drawLabel(g, l);
}

// Mix / Out fields: a recessed value well you drag horizontally, filled with the accent up to the value.
void ChainedUpLookAndFeel::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          Slider::SliderStyle style, Slider& s) {
    if (style != Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, 0, 0, style, s); return; }
    auto r = Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(0.5f);
    constexpr float rad = 5.5f;
    g.setColour(Cua::well);
    g.fillRoundedRectangle(r, rad);
    const float frac = (float) s.valueToProportionOfLength(s.getValue());
    if (frac > 0.005f) {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, rad);
        g.reduceClipRegion(clip);
        const auto fill = r.withWidth(r.getWidth() * frac);
        g.setGradientFill(ColourGradient(Cua::purpleLo.withAlpha(0.52f), fill.getX(), 0, Cua::purple.withAlpha(0.46f), fill.getRight(), 0, false));
        g.fillRect(fill);
    }
    g.setColour(s.isMouseOverOrDragging() ? Colours::white.withAlpha(0.24f) : Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(r, rad, 1.0f);
}

// ------------------------------------------------------------------------------------ buttons
// Option C Liquid Glass Orb Buttons: recessed machined titanium/gunmetal bezel holding a sculpted
// 3D liquid-glass orb (liquid mercury + UV rim in Chrome, frosted sapphire cryo-orb in Frost,
// matte obsidian + glowing acid-lime curved rim in Lime).
void ChainedUpLookAndFeel::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool tab = b.getProperties().contains("tab");
    const bool on = b.getToggleState();
    const auto accent = b.findColour(TextButton::buttonOnColourId);
    const auto finish = Cua::finish();
    const float rad = tab ? jmin(7.0f, jmin(r.getWidth(), r.getHeight()) * 0.28f)
                          : jmin(r.getWidth(), r.getHeight()) * 0.5f;
    if (!b.isEnabled()) g.beginTransparencyLayer(0.4f);

    // 1. Machined outer bezel ring (recessed hardware housing)
    Colour bezelHi, bezelLo;
    if (finish == Cua::Finish::Frost) {
        bezelHi = Colour(0xffd0e8fc).withAlpha(on ? 0.92f : hi ? 0.72f : 0.50f);
        bezelLo = Colour(0xff1e354d).withAlpha(0.92f);
    } else if (finish == Cua::Finish::Lime) {
        bezelHi = Colour(0xff525c46).withAlpha(on ? 0.92f : hi ? 0.78f : 0.58f);
        bezelLo = Colour(0xff0b0e09).withAlpha(0.95f);
    } else {
        bezelHi = Colour(0xff6b6d7d).withAlpha(on ? 0.90f : hi ? 0.72f : 0.52f);
        bezelLo = Colour(0xff121318).withAlpha(0.95f);
    }
    g.setGradientFill(ColourGradient(bezelHi, r.getX(), r.getY(), bezelLo, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, rad);

    // Recessed inner dark channel
    const auto wellR = r.reduced(1.4f);
    const float wellRad = jmax(1.0f, rad - 1.4f);
    g.setColour(Colours::black.withAlpha(0.86f));
    g.fillRoundedRectangle(wellR, wellRad);

    // 2. Sculpted 3D Liquid Glass Orb interior
    const auto orb = r.reduced(2.1f);
    const float orbRad = jmax(1.0f, rad - 2.1f);
    const auto oc = orb.getCentre();
    const float press = down ? 0.16f : 0.0f;
    {
        Graphics::ScopedSaveState ss(g);
        Path orbClip;
        orbClip.addRoundedRectangle(orb, orbRad);
        g.reduceClipRegion(orbClip);

        if (on) {
            // Active luminous liquid-glass orb
            if (finish == Cua::Finish::Frost) {
                // Translucent frosted cryo-glass glowing intensely from the sapphire-cyan core
                const auto core = accent.interpolatedWith(Colours::white, down ? 0.40f : 0.62f);
                const auto mid  = accent.interpolatedWith(Colours::white, hi ? 0.18f : 0.08f);
                const auto edge = accent.darker(0.42f);
                ColourGradient cryo(core, oc.x, oc.y, edge, orb.getRight(), orb.getBottom(), true);
                cryo.addColour(0.55, mid);
                g.setGradientFill(cryo);
                g.fillRect(orb);
            } else if (finish == Cua::Finish::Lime) {
                // Electric glowing acid-lime orb with rich depth
                const auto core = accent.interpolatedWith(Colours::white, down ? 0.25f : 0.45f);
                const auto edge = accent.darker(0.28f);
                ColourGradient limeOrb(core, oc.x, orb.getY() + orb.getHeight() * 0.35f,
                                       edge, orb.getRight(), orb.getBottom(), true);
                limeOrb.addColour(0.60, accent);
                g.setGradientFill(limeOrb);
                g.fillRect(orb);
            } else {
                // Chrome: liquid mercury + radiant UV violet orb
                const auto core = accent.interpolatedWith(Colours::white, down ? 0.30f : hi ? 0.56f : 0.46f);
                const auto edge = accent.darker(0.36f);
                ColourGradient uvOrb(core, oc.x, orb.getY() + orb.getHeight() * 0.32f,
                                     edge, orb.getRight(), orb.getBottom(), true);
                uvOrb.addColour(0.58, accent);
                g.setGradientFill(uvOrb);
                g.fillRect(orb);
            }

            // Glass dome specular reflection on upper half
            const auto spec = Rectangle<float>(orb.getWidth() * 0.86f, orb.getHeight() * 0.52f)
                                  .withCentre({ oc.x, orb.getY() + orb.getHeight() * 0.26f });
            g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.52f - press), oc.x, spec.getY(),
                                             Colours::transparentWhite, oc.x, spec.getBottom(), false));
            g.fillEllipse(spec);

            // Radiant inner rim caustic
            g.setColour(Colours::white.withAlpha(0.45f));
            g.drawRoundedRectangle(orb.reduced(0.5f), jmax(1.0f, orbRad - 0.5f), 1.15f);
        } else {
            // Inactive sculpted dark liquid-glass orb
            if (finish == Cua::Finish::Frost) {
                // Dark frosted cryogenic sapphire glass
                ColourGradient cryoOff(Colour(0xff1e3d5c).brighter(hi ? 0.22f : 0.0f), oc.x, oc.y - orb.getHeight() * 0.1f,
                                       Colour(0xff06101c), orb.getRight(), orb.getBottom(), true);
                cryoOff.addColour(0.55, Colour(0xff10263d));
                g.setGradientFill(cryoOff);
                g.fillRect(orb);

                // Soft internal sapphire glow
                ColourGradient glow(Colour(0xffa4daff).withAlpha(hi ? 0.30f : 0.16f), oc.x, oc.y,
                                    Colours::transparentBlack, orb.getRight(), orb.getBottom(), true);
                g.setGradientFill(glow);
                g.fillRect(orb);
            } else if (finish == Cua::Finish::Lime) {
                // Matte anodized obsidian sphere with smooth satin sheen
                ColourGradient obs(Colour(0xff252b20).brighter(hi ? 0.18f : 0.0f),
                                   orb.getX() + orb.getWidth() * 0.30f, orb.getY() + orb.getHeight() * 0.22f,
                                   Colour(0xff060805), orb.getRight(), orb.getBottom(), true);
                obs.addColour(0.55, Colour(0xff11150e));
                g.setGradientFill(obs);
                g.fillRect(orb);
            } else {
                // Chrome: dark liquid-mercury mirror glass orb
                ColourGradient merc(Colour(0xff3e404e).brighter(hi ? 0.20f : 0.0f),
                                    orb.getX() + orb.getWidth() * 0.32f, orb.getY() + orb.getHeight() * 0.18f,
                                    Colour(0xff09090d), orb.getRight(), orb.getBottom(), true);
                merc.addColour(0.50, Colour(0xff1b1c24));
                g.setGradientFill(merc);
                g.fillRect(orb);
            }

            // Curved liquid-glass specular dome highlight across upper half
            const auto dome = Rectangle<float>(orb.getWidth() * 0.88f, orb.getHeight() * 0.56f)
                                  .withCentre({ oc.x, orb.getY() + orb.getHeight() * 0.24f });
            const float specAlpha = (finish == Cua::Finish::Lime ? 0.16f : 0.30f) + (hi ? 0.08f : 0.0f) - press;
            g.setGradientFill(ColourGradient(Colours::white.withAlpha(jmax(0.04f, specAlpha)), oc.x, dome.getY(),
                                             Colours::transparentWhite, oc.x, dome.getBottom(), false));
            g.fillEllipse(dome);

            // Signature Option C curved accent crescent rim light along lower-right edge
            ColourGradient crescent(Colours::transparentBlack, orb.getX(), orb.getY(),
                                    accent.withAlpha(hi ? 0.62f : 0.28f), orb.getRight(), orb.getBottom(), false);
            crescent.addColour(0.55, Colours::transparentBlack);
            g.setGradientFill(crescent);
            g.drawRoundedRectangle(orb.reduced(0.6f), jmax(1.0f, orbRad - 0.6f), hi ? 1.7f : 1.25f);
        }
    }

    // Subtle crisp outer bezel highlight
    g.setColour(on ? accent.brighter(0.35f).withAlpha(0.70f)
                   : hi ? Colours::white.withAlpha(0.28f) : Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(r, rad, 0.9f);

    // Preserve EQ band-tab status indicator (dot or filter shape) on inactive band tabs
    if (tab && !on && b.getProperties().contains("bandOn")) {
        const bool bandOn = b.getProperties()["bandOn"];
        const auto c = bandOn ? accent : Cua::faint.withAlpha(0.55f);
        if (b.getProperties().contains("eqType"))
            cua::eq::drawShape(g, (int) b.getProperties()["eqType"],
                               Rectangle<float>(0, 0, 14, 7).withCentre({ r.getCentreX(), r.getBottom() - 7.0f }), c, 1.3f);
        else {
            g.setColour(c);
            g.fillEllipse(Rectangle<float>(0, 0, 5, 5).withCentre({ r.getCentreX(), r.getBottom() - 6.0f }));
        }
    }

    if (!b.isEnabled()) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::drawButtonText(Graphics& g, TextButton& b, bool hi, bool) {
    const bool tab = b.getProperties().contains("tab");
    const bool on = b.getToggleState();
    const bool caps = !b.getProperties().contains("noCaps");
    g.setFont(tab ? Cua::mono(12.0f) : Cua::mono(10.5f).withExtraKerningFactor(caps ? 0.12f : 0.02f));
    g.setColour(on ? Cua::onAccent : !b.isEnabled() ? Cua::faint : (hi || tab) ? Cua::ink : Cua::dim);
    const auto text = caps ? b.getButtonText().toUpperCase() : b.getButtonText();
    const int padX = b.getWidth() < 34 ? 2 : 6;
    g.drawFittedText(text, b.getLocalBounds().reduced(padX, 0).withTrimmedBottom(tab && !on && b.getProperties().contains("bandOn") ? 6 : 0), Justification::centred, 1, 0.8f);
}

// ------------------------------------------------------------------------------------ combo

void ChainedUpLookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) {
    auto r = Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    constexpr float rad = 5.0f;
    if (!box.isEnabled()) g.beginTransparencyLayer(0.42f);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(r, rad);
    g.setColour(box.isMouseOver(true) ? Colours::white.withAlpha(0.2f) : Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(r, rad, 1.0f);
    const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
    Path arrow; // the mock-up's small "▾"
    arrow.addTriangle(ax - 3.0f, ay - 1.6f, ax + 3.0f, ay - 1.6f, ax, ay + 2.2f);
    g.setColour(Cua::faint);
    g.fillPath(arrow);
    // filter-type boxes show the selected shape before its name
    if (box.getProperties().contains("eqIcons") && box.getSelectedItemIndex() >= 0)
        cua::eq::drawShape(g, box.getSelectedItemIndex(), Rectangle<float>(10.0f, (float) h * 0.5f - 7.0f, 22.0f, 14.0f), Cua::purple, 1.6f);
    if (!box.isEnabled()) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::positionComboBoxText(ComboBox& box, Label& l) {
    const int left = box.getProperties().contains("eqIcons") ? 40 : 10;
    l.setBounds(left, 0, box.getWidth() - left - 20, box.getHeight());
    l.setFont(getComboBoxFont(box));
    l.setJustificationType(Justification::centredLeft);
}

void ChainedUpLookAndFeel::drawPopupMenuBackground(Graphics& g, int w, int h) {
    g.fillAll(Cua::raised);
    g.setColour(Cua::lineHi);
    g.drawRect(0, 0, w, h);
}

void ChainedUpLookAndFeel::drawTooltip(Graphics& g, const String& text, int w, int h) {
    g.fillAll(Cua::raised);
    g.setColour(Cua::lineHi);
    g.drawRect(0, 0, w, h);
    g.setColour(Cua::ink);
    g.setFont(font(13.0f));
    g.drawFittedText(text, Rectangle<int>(w, h).reduced(8, 4), Justification::centredLeft, 8);
}
