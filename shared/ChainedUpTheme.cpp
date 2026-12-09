#include "ChainedUpTheme.h"
#include "ChainedUpBrandImages.h"
#include "ChainedUpFonts.h"
#include "DameLogo.h"
#include "ChainedUpMarks.h"
#include "ChainedUpEqIcons.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdlib>
#include <fstream>
#include <map>
#include <tuple>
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

// Studio V5 tokens (docs/mockups/studio-v5/styles.css), one row per finish; Sunset borrows Chrome's surfaces.
struct StudioSpec {
    uint32 chassis, deckTop, deckBot, bayTop, bayBot, keyTop, keyBot, keyHover, keyOnTop, keyOnBot;
    uint32 silverTop, silverMid, silverBot, silverEdge, silverInk, seam, edge;
    uint32 ink1, ink2, ink3, acc, accHi, accLo, rimCatch, rimWarm, horizonDeep, alt, ref, well;
};
const StudioSpec kStudio[3] = {
    { 0xff07070a, 0xff121218, 0xff09090d, 0xff0b0b10, 0xff060609, 0xff1a1a22, 0xff121218, 0xff21212c, 0xff1e1e28, 0xff14141c,
      0xffe4e5eb, 0xffc8cad4, 0xffb2b5c2, 0x8cffffff, 0xff08080c, 0x13ffffff, 0x25ffffff,
      0xfff0eff0, 0xffa5a5b5, 0xff78788a, 0xffa88cf2, 0xffe2d7ff, 0xff4c2ba6, 0x9ecebaff, 0x5cebb8d8, 0x5c221256, 0xffeb72b0, 0xffe3c482, 0xff030305 },
    { 0xff05080d, 0xff0e1520, 0xff070b12, 0xff090f18, 0xff05080e, 0xff15202e, 0xff0e1621, 0xff1c2a3c, 0xff182536, 0xff101926,
      0xffe5eff8, 0xffc4d7ea, 0xffabc4dc, 0x99e2f2ff, 0xff05080d, 0x15c4e2ff, 0x28c4e2ff,
      0xffedf4fb, 0xff98b1ca, 0xff6c86a0, 0xff84ccfc, 0xffdef2ff, 0xff1a5ba8, 0xa6a4deff, 0x57a89ef8, 0x660c2c5c, 0xfff086bc, 0xffebd090, 0xff020408 },
    { 0xff060806, 0xff10140e, 0xff080a07, 0xff0b0e09, 0xff050704, 0xff181e14, 0xff11150e, 0xff20281b, 0xff1c2417, 0xff131910,
      0xffe7ece0, 0xffcbd3c0, 0xffb4beaa, 0x8febf8d6, 0xff060805, 0x14daf4b6, 0x25daf4b6,
      0xffeff3e8, 0xff9da88e, 0xff747e67, 0xffaef230, 0xffe4ffa8, 0xff3e6e0c, 0x94c4fa60, 0x5758d6a2, 0x611c3a0a, 0xffed6aa4, 0xff92a4f8, 0xff030403 },
};

Colour* const kTokens[] = { &Cua::bg, &Cua::side, &Cua::well, &Cua::raised, &Cua::line, &Cua::lineHi, &Cua::grid, &Cua::gridMaj,
                            &Cua::track, &Cua::ink, &Cua::dim, &Cua::faint, &Cua::purple, &Cua::purpleHi, &Cua::purpleLo,
                            &Cua::onAccent, &Cua::shade, &Cua::bass, &Cua::alt, &Cua::altPale, &Cua::refTone, &Cua::refPale, &Cua::knobHi, &Cua::knobMid,
                            &Cua::knobLo, &Cua::knobCap, &Cua::knobRim, &Cua::ok, &Cua::warn };
constexpr int kNumTokens = (int) (sizeof(kTokens) / sizeof(kTokens[0]));
Colour previous[kNumTokens];
Colour plateBottom, voidCol;

Cua::Finish current = Cua::Finish::Chrome;
int gen = 0;

void apply(Cua::Finish f) {
    const auto& s = kSpecs[(int) f];
    const Colour panel(s.panel), panelHi(s.panelHi), panel2(s.panel2), wellC(s.well), bone(s.bone), acc(s.acc), acc2(s.acc2);
    for (int i = 0; i < kNumTokens; ++i) previous[i] = *kTokens[i];
    voidCol = Colour(s.voidC);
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
    {
        const auto& v = kStudio[f == Cua::Finish::Sunset ? 0 : (int) f];
        Cua::chassis = Colour(v.chassis);
        Cua::deckTop = Colour(v.deckTop); Cua::deckBot = Colour(v.deckBot);
        Cua::bayTop = Colour(v.bayTop); Cua::bayBot = Colour(v.bayBot);
        Cua::keyTop = Colour(v.keyTop); Cua::keyBot = Colour(v.keyBot); Cua::keyHover = Colour(v.keyHover);
        Cua::keyOnTop = Colour(v.keyOnTop); Cua::keyOnBot = Colour(v.keyOnBot);
        Cua::silverTop = Colour(v.silverTop); Cua::silverMid = Colour(v.silverMid); Cua::silverBot = Colour(v.silverBot);
        Cua::silverEdge = Colour(v.silverEdge); Cua::silverInk = Colour(v.silverInk);
        Cua::seam = Colour(v.seam); Cua::edge = Colour(v.edge);
        Cua::rimCatch = Colour(v.rimCatch); Cua::rimWarm = Colour(v.rimWarm); Cua::horizonDeep = Colour(v.horizonDeep);
        if (f != Cua::Finish::Sunset) { // V5 inks and accents; everything derived from them follows
            const Colour w(v.well), a(v.acc);
            Cua::well = w;
            Cua::ink = Colour(v.ink1);
            Cua::dim = Colour(v.ink2);
            Cua::faint = Colour(v.ink3);
            Cua::purple = a;
            Cua::purpleHi = Colour(v.accHi);
            Cua::purpleLo = Colour(v.accLo);
            Cua::onAccent = Colour(v.silverInk);
            Cua::alt = Colour(v.alt);
            Cua::altPale = w.interpolatedWith(Cua::alt, 0.38f);
            Cua::refTone = Colour(v.ref);
            Cua::refPale = w.interpolatedWith(Cua::refTone, 0.38f);
            Cua::grid = w.interpolatedWith(Cua::ink, 0.05f);
            Cua::gridMaj = w.interpolatedWith(Cua::ink, 0.11f);
            Cua::shade = a.interpolatedWith(Cua::ink, 0.3f);
            Cua::bass = w.interpolatedWith(Cua::purpleLo, 0.45f);
            Cua::knobRim = a.withAlpha(0.4f);
            Cua::line = Cua::chassis.overlaidWith(Cua::seam);
            Cua::lineHi = Cua::chassis.overlaidWith(Cua::edge);
        }
    }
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

const String kSans { "Helvetica Neue" }, kDisplay { "DIN Condensed" };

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

// Bolden Display (musicbydame.com) for wordmarks, Helvetica Neue for everything else. Helvetica
// Neue's figures are tabular by default, so changing values don't jitter. Every font is built once
// per (face, size, tracking) and reused, so paint() never constructs or looks one up by name.
static const Typeface::Ptr& bolden() {
    static const Typeface::Ptr t = Typeface::createSystemTypefaceFor(cua::fonts::bolden, cua::fonts::boldenSize);
    return t;
}

enum Face { kBolden, kRegular, kMedium, kBold };

static Font makeFont(Face face, float h) {
    if (face == kBolden) {
        if (auto& t = bolden()) return Font(FontOptions(t).withHeight(h));
        return Font(FontOptions(kDisplay, h, Font::bold));
    }
    return Font(FontOptions(kSans, h, Font::plain).withStyle(face == kMedium ? "Medium" : face == kBold ? "Bold" : "Regular"));
}

Font cachedFont(Face face, float h, float kern) {
    JUCE_ASSERT_MESSAGE_THREAD
    // leaked on purpose: destroying Fonts at exit, after JUCE's typeface cache is gone, aborts on a dead mutex
    static auto& cache = *new std::map<std::tuple<int, int, int>, Font>();
    const auto key = std::make_tuple((int) face, roundToInt(h * 64.0f), roundToInt(kern * 1000.0f));
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    return cache.emplace(key, makeFont(face, h).withExtraKerningFactor(kern)).first->second;
}

Font display(float h) { return cachedFont(kBolden, h, 0.01f); }
Font mono(float h) { return cachedFont(kRegular, h, 0.0f); }
Font captionFace(float h) { return cachedFont(kMedium, h, 0.0f); }
Font label(float h, float tracking) { return cachedFont(kMedium, h, tracking); }
bool isMonoFace(const Font& f) { return f.getTypefaceStyle() == "Medium"; }

// CSS px is the em size, so these use point height; 600 resolves to Helvetica Neue Bold as in Chrome.
Font css(float px, int weight, float trackingEm) {
    JUCE_ASSERT_MESSAGE_THREAD
    // leaked on purpose: destroying Fonts at exit, after JUCE's typeface cache is gone, aborts on a dead mutex
    static auto& cache = *new std::map<std::tuple<int, int, int>, Font>();
    const auto key = std::make_tuple(roundToInt(px * 64.0f), weight, roundToInt(trackingEm * 1000.0f));
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    const char* style = weight >= 600 ? "Bold" : weight >= 500 ? "Medium" : "Regular";
    return cache.emplace(key, Font(FontOptions(kSans, 10.0f, Font::plain).withStyle(style).withPointHeight(px))
                                  .withExtraKerningFactor(trackingEm)).first->second;
}

// ==================================================================================== painting

void paintChassis(Graphics& g, Rectangle<int> bounds, int sideW) {
    const auto r = bounds.toFloat();
    g.setColour(plateBottom);
    g.fillRect(r);
    // brushed sheen: a faint accent glow from the top-right corner
    g.setGradientFill(ColourGradient(purple.withAlpha(0.07f), r.getRight(), r.getY(), Colours::transparentBlack, r.getRight() - r.getWidth() * 0.6f,
                                     r.getY() + r.getHeight() * 0.7f, true));
    g.fillRect(r);

    // top bar strip above the main column
    const auto top = Rectangle<float>((float) sideW, r.getY(), r.getWidth() - (float) sideW, 52.0f);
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

void paintBrand(Graphics& g, const String& name, const String&, float y, int sideW) {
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
    g.drawText(name, Rectangle<float>(tx, ir.getY(), (float) sideW - 34.0f - tx, ir.getHeight()), Justification::centredLeft);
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
    g.setColour(raised);
    g.fillRoundedRectangle(r, rad);
    g.setColour(Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
    if (tick) {
        g.setColour(purple);
        g.fillRoundedRectangle(Rectangle<float>(r.getX() + 12.0f, r.getY(), 26.0f, 2.0f), 1.0f);
    }
}

void paintWell(Graphics& g, Rectangle<float> r) {
    constexpr float rad = 7.0f;
    g.setColour(well);
    g.fillRoundedRectangle(r, rad);
    g.setColour(Colours::white.withAlpha(0.13f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
}

void paintChip(Graphics& g, Rectangle<float> r, Colour dot, const String& text) {
    constexpr float rad = 6.0f;
    g.setColour(well);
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

// One elliptical glow, as CSS radial-gradient(rx% ry% at cx% cy%, c0 0, c1 mid, transparent end).
static void ellipseGlow(Graphics& g, Rectangle<float> r, float cx, float cy, float rx, float ry, Colour c0, Colour c1, float mid, float end) {
    Graphics::ScopedSaveState ss(g);
    const Point<float> c(r.getX() + r.getWidth() * cx, r.getY() + r.getHeight() * cy);
    const float ex = r.getWidth() * rx, sy = (r.getHeight() * ry) / ex; // squash a circle of radius ex into the ellipse
    g.addTransform(AffineTransform::scale(1.0f, sy, c.x, c.y));
    ColourGradient grad(c0, c.x, c.y, Colours::transparentBlack, c.x + ex * end, c.y, true);
    if (mid > 0.0f) grad.addColour(mid / end, c1);
    g.setGradientFill(grad);
    g.fillRect(Rectangle<float>(r.getX(), c.y - (c.y - r.getY()) / sy - 1.0f, r.getWidth(), (r.getHeight() + 2.0f) / sy + ex));
}

void paintDisplayWell(Graphics& g, Rectangle<float> r) {
    // per finish: horizon, second horizon, deep horizon, rim catch, warm rim (the V5 mock-up's tokens)
    static const uint32 kHorizon[4][5] = { { 0x47724ee0, 0x21e6aed6, 0x5c221256, 0x9ecebaff, 0x5cebb8d8 },
                                           { 0x472e86e4, 0x21a298f8, 0x660c2c5c, 0xa6a4deff, 0x57a89ef8 },
                                           { 0x3d70c21a, 0x213ac492, 0x611c3a0a, 0x94c4fa60, 0x5758d6a2 },
                                           { 0x42ff6fb5, 0x21ffa24d, 0x613c1446, 0x9effa0cf, 0x5cffa24d } };
    const auto* h = kHorizon[(int) current];
    constexpr float rad = 8.0f;
    g.setColour(well);
    g.fillRoundedRectangle(r, rad);
    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, rad);
        g.reduceClipRegion(clip);
        // a wide horizon glow across the bottom centre, a second warmer one, and a deep one top-left
        ellipseGlow(g, r, 0.46f, 1.08f, 0.76f, 0.40f, Colour(h[0]), Colour(h[2]), 0.48f, 0.80f);
        ellipseGlow(g, r, 0.60f, 1.06f, 0.62f, 0.32f, Colour(h[1]), {}, 0.0f, 0.76f);
        ellipseGlow(g, r, 0.24f, -0.02f, 0.50f, 0.24f, Colour(h[2]), {}, 0.0f, 0.68f);
    }
    g.setColour(Colours::white.withAlpha(0.145f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
    // light catching the bottom rim
    const float x0 = r.getX() + r.getWidth() * 0.14f, x1 = r.getRight() - r.getWidth() * 0.14f;
    ColourGradient rim(Colours::transparentBlack, x0, 0, Colours::transparentBlack, x1, 0, false);
    rim.addColour(0.42, Colour(h[3]).withMultipliedAlpha(0.55f));
    rim.addColour(0.62, Colour(h[4]).withMultipliedAlpha(0.55f));
    g.setGradientFill(rim);
    g.fillRect(Rectangle<float>(x0, r.getBottom() - 1.0f, x1 - x0, 1.0f));
}

// .hud-legend: 24 px pill, 8 px padding, items 12 px apart, a 10 x 2 swatch 6 px before each label.
Rectangle<float> paintLegend(Graphics& g, float x, float y, std::initializer_list<std::pair<Colour, String>> items) {
    const auto f = css(9.5f, 600, 0.07f);
    float w = 16.0f - 12.0f;
    for (auto& it : items) w += 10.0f + 6.0f + GlyphArrangement::getStringWidth(f, it.second.toUpperCase()) + 12.0f;
    const auto pill = Rectangle<float>(x, y, w, 24.0f);
    g.setColour(Colour(0xd6040407));
    g.fillRoundedRectangle(pill, 4.0f);
    g.setColour(seam);
    g.drawRoundedRectangle(pill.reduced(0.5f), 4.0f, 1.0f);
    g.setFont(f);
    float cx = pill.getX() + 9.0f;
    for (auto& it : items) {
        g.setColour(it.first);
        g.fillRoundedRectangle(Rectangle<float>(cx, pill.getCentreY() - 1.0f, 10.0f, 2.0f), 1.0f);
        cx += 16.0f;
        const auto text = it.second.toUpperCase();
        const float tw = GlyphArrangement::getStringWidth(f, text);
        g.setColour(dim);
        g.drawText(text, Rectangle<float>(cx, pill.getY(), tw + 4.0f, pill.getHeight()), Justification::centredLeft, false);
        cx += tw + 12.0f;
    }
    return pill;
}

void paintHeading(Graphics& g, const String& text, Rectangle<float> r, Justification j, float size) {
    g.setColour(ink);
    g.setFont(label(jmax(11.0f, size * 0.55f), 0.14f));
    g.drawText(text.toUpperCase(), r, j);
}


// ==================================================================================== Studio V5 chassis

namespace studio {

namespace {
// CSS drawEllipticalLight(): a radial gradient of radius rx, squashed to ry and rotated about (cx, cy).
void ellipticalLight(Graphics& g, float cx, float cy, float rx, float ry, float rot, std::initializer_list<std::pair<float, Colour>> stops) {
    Graphics::ScopedSaveState ss(g);
    g.addTransform(AffineTransform::scale(1.0f, ry / rx).rotated(rot).translated(cx, cy));
    ColourGradient grad;
    grad.isRadial = true;
    grad.point1 = { 0.0f, 0.0f };
    grad.point2 = { rx, 0.0f };
    for (auto& s : stops) grad.addColour(s.first, s.second);
    g.setGradientFill(grad);
    g.fillEllipse(-rx, -rx, rx * 2.0f, rx * 2.0f);
}

// 180 px tile of film grain as faint light/dark specks (CSS: overlay of grey noise at low alpha).
const Image& grainTile() {
    static const Image tile = [] {
        Image img(Image::ARGB, 180, 180, true);
        Image::BitmapData px(img, Image::BitmapData::writeOnly);
        uint32 seed = 1337;
        auto rnd = [&seed] { seed = (uint32) (((uint64) seed * 16807u) % 2147483647u); return (float) (seed - 1) / 2147483646.0f; };
        for (int y = 0; y < 180; ++y)
            for (int x = 0; x < 180; ++x) {
                const float n = ((rnd() + rnd() + rnd()) / 3.0f - 0.5f) * 1.45f * 2.0f; // -1..1
                px.setPixelColour(x, y, (n > 0 ? Colours::white : Colours::black).withAlpha(jmin(1.0f, std::abs(n)) * 0.11f));
            }
        return img;
    }();
    return tile;
}

struct Atmo { uint32 base; uint8 deep[3], mid[3], bright[3], fringe[3], cool[3]; };
const Atmo kAtmo[3] = {
    { 0xff060609, { 32, 16, 84 }, { 108, 72, 224 }, { 190, 164, 252 }, { 238, 172, 212 }, { 74, 108, 226 } },
    { 0xff04070c, { 10, 38, 86 }, { 36, 126, 226 }, { 152, 220, 255 }, { 176, 168, 252 }, { 98, 224, 242 } },
    { 0xff050705, { 22, 52, 10 }, { 94, 168, 22 }, { 188, 248, 74 }, { 76, 206, 152 }, { 228, 252, 156 } },
};

Colour rgba(const uint8* c, float a) { return Colour(c[0], c[1], c[2], a); }

bool rimInTitleBar = false; // the host's title bar carries the top rim (setChassisInTitleBar)

// Base, four studio light ribbons and grain over `r`, lit for a W x H chassis at the origin. The
// lights are analytic, so painting above y = 0 continues the chassis seamlessly.
void paintAtmosphere(Graphics& g, Rectangle<float> r, float W, float H) {
    const auto& s = kAtmo[current == Finish::Sunset ? 0 : (int) current];
    g.setColour(Colour(s.base));
    g.fillRect(r);
    ellipticalLight(g, W * 0.24f, -H * 0.04f, W * 0.52f, H * 0.22f, -0.14f,
                    { { 0.0f, rgba(s.bright, 0.24f) }, { 0.28f, rgba(s.mid, 0.24f) }, { 0.62f, rgba(s.deep, 0.22f) }, { 1.0f, rgba(s.deep, 0.0f) } });
    ellipticalLight(g, W * 0.48f, H * 0.02f, W * 0.42f, H * 0.14f, -0.04f,
                    { { 0.0f, rgba(s.fringe, 0.18f) }, { 0.44f, rgba(s.mid, 0.14f) }, { 1.0f, rgba(s.deep, 0.0f) } });
    ellipticalLight(g, W * 0.88f, -H * 0.02f, W * 0.30f, H * 0.15f, 0.14f,
                    { { 0.0f, rgba(s.cool, 0.15f) }, { 0.48f, rgba(s.deep, 0.18f) }, { 1.0f, rgba(s.deep, 0.0f) } });
    ellipticalLight(g, W * 0.54f, H * 0.96f, W * 0.56f, H * 0.22f, -0.06f,
                    { { 0.0f, rgba(s.mid, 0.16f) }, { 0.48f, rgba(s.deep, 0.15f) }, { 1.0f, rgba(s.deep, 0.0f) } });
    g.setTiledImageFill(grainTile(), 0, 0, 0.5f);
    g.fillRect(r);
}

// anodised top-rim catchlight, 1 px at y
void paintTopRim(Graphics& g, float y, float W) {
    ColourGradient top(Colours::transparentBlack, 0, 0, Colours::transparentBlack, W, 0, false);
    top.addColour(0.06, Colours::white.withAlpha(0.14f));
    top.addColour(0.22, rimCatch);
    top.addColour(0.34, Colours::white.withAlpha(0.42f));
    top.addColour(0.46, rimWarm);
    top.addColour(0.74, Colours::white.withAlpha(0.10f));
    g.setGradientFill(top);
    g.fillRect(0.0f, y, W, 1.0f);
}
} // namespace

void setChassisInTitleBar(bool on) {
    if (on == rimInTitleBar) return;
    rimInTitleBar = on;
    ++gen; // re-render cached chassis images without the rim
}

void paintTitleStrip(Graphics& g, Rectangle<float> strip, float W, float H) {
    paintAtmosphere(g, strip, W, H);
    g.setColour(Colours::white.withAlpha(0.025f)); // the header sheen's value at y = 0
    g.fillRect(strip);
    paintTopRim(g, strip.getY(), W);
}

void paintChassis(Graphics& g, Rectangle<int> bounds, int deckY) {
    const auto r = bounds.toFloat();
    const float W = r.getWidth(), H = r.getHeight();
    paintAtmosphere(g, r, W, H);

    // header rail: faint top sheen, dark edge with a seam under it
    const float hb = (float) kHeaderH;
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.025f), 0, 0, Colours::transparentWhite, 0, hb, false));
    g.fillRect(r.withHeight(hb));
    g.setColour(Colour(0xff020203));
    g.fillRect(0.0f, hb - 1.0f, W, 1.0f);
    g.setColour(seam);
    g.fillRect(0.0f, hb, W, 1.0f);

    // control deck
    const float fy = H - (float) kFooterH;
    if (deckY > 0 && (float) deckY < fy) {
        const auto deck = Rectangle<float>(0.0f, (float) deckY, W, fy - (float) deckY);
        g.setGradientFill(ColourGradient(deckTop, 0, deck.getY(), deckBot, 0, deck.getBottom(), false));
        g.fillRect(deck);
        {
            Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(deck.toNearestInt());
            const float dw = deck.getWidth(), dh = deck.getHeight();
            ellipticalLight(g, dw * 0.14f, deck.getY() - dh * 0.10f, dw * 0.42f, dh * 0.95f, 0.0f,
                            { { 0.0f, horizonDeep }, { 0.66f, horizonDeep.withAlpha(0.0f) }, { 1.0f, horizonDeep.withAlpha(0.0f) } });
            ellipticalLight(g, dw * 0.88f, deck.getY() + dh * 1.12f, dw * 0.36f, dh * 0.80f, 0.0f,
                            { { 0.0f, horizonDeep }, { 0.68f, horizonDeep.withAlpha(0.0f) }, { 1.0f, horizonDeep.withAlpha(0.0f) } });
        }
        g.setColour(edge);
        g.fillRect(0.0f, deck.getY(), W, 1.0f);
        g.setColour(Colours::white.withAlpha(0.08f));
        g.fillRect(0.0f, deck.getY() + 1.0f, W, 1.0f);
        // specular catchlight along the deck's upper lip (left 16 px to 58 %)
        const float x0 = (float) kPad, x1 = W * 0.58f;
        ColourGradient lip(Colours::transparentBlack, x0, 0, Colours::transparentBlack, x1, 0, false);
        lip.addColour(0.26, rimCatch.withMultipliedAlpha(0.72f));
        lip.addColour(0.52, rimWarm.withMultipliedAlpha(0.72f));
        g.setGradientFill(lip);
        g.fillRect(x0, deck.getY() - 1.0f, x1 - x0, 1.0f);
    }

    // footer
    g.setColour(chassis);
    g.fillRect(0.0f, fy, W, (float) kFooterH);
    g.setColour(Colour(0xff020203));
    g.fillRect(0.0f, fy, W, 1.0f);
    g.setColour(seam);
    g.fillRect(0.0f, fy + 1.0f, W, 1.0f);

    if (!rimInTitleBar) paintTopRim(g, 0.0f, W);
}

void paintBrand(Graphics& g, const String& name) {
    const auto tile = Rectangle<float>(16.0f, 12.0f, 24.0f, 24.0f);
    g.setColour(Colours::black.withAlpha(0.65f));
    g.fillRoundedRectangle(tile.translated(0.0f, 1.0f).expanded(0.5f), 4.0f);
    g.setColour(well);
    g.fillRoundedRectangle(tile, 4.0f);
    const auto icon = pluginIcon(name);
    if (icon.isValid()) {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(tile.reduced(1.0f), 3.0f);
        g.reduceClipRegion(clip);
        g.setOpacity(1.0f);
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(icon, tile.reduced(1.0f), RectanglePlacement::fillDestination);
    }
    g.setColour(edge);
    g.drawRoundedRectangle(tile.reduced(0.5f), 4.0f, 1.0f);

    static const Font& word = *new Font(display(21.0f).withPointHeight(21.0f).withExtraKerningFactor(0.06f)); // leaked, see css()
    g.setColour(ink);
    g.setFont(word);
    g.drawText(name.toUpperCase(), Rectangle<float>(52.0f, 14.0f, 400.0f, 23.0f), Justification::centredLeft, false);
}

void paintFooterBrand(Graphics& g, Rectangle<int> bounds) {
    static const Path star = Drawable::parseSVGPath("M12 1 L13.8 10.2 L23 12 L13.8 13.8 L12 23 L10.2 13.8 L1 12 L10.2 10.2 Z");
    const auto f = css(9.5f, 600, 0.20f);
    const String words = "CHAINED UP AUDIO";
    const float tw = GlyphArrangement::getStringWidth(f, words), w = tw + 8.0f + 11.0f;
    const float cy = (float) bounds.getBottom() - (float) kFooterH * 0.5f + 0.5f;
    const float x = (float) bounds.getCentreX() - w * 0.5f;
    const auto c = dim.withMultipliedAlpha(0.46f);
    g.setColour(c);
    g.setFont(f);
    g.drawText(words, Rectangle<float>(x, cy - 7.0f, tw + 4.0f, 14.0f), Justification::centredLeft, false);
    g.fillPath(star, star.getTransformToScaleToFit(Rectangle<float>(x + tw + 8.0f, cy - 5.5f, 11.0f, 11.0f), true));
}

float paintModuleTitle(Graphics& g, const String& text, float x, float y, float h) {
    const auto f = css(9.5f, 600, 0.13f);
    const auto t = text.toUpperCase();
    const float w = GlyphArrangement::getStringWidth(f, t);
    g.setColour(dim);
    g.setFont(f);
    g.drawText(t, Rectangle<float>(x, y, w + 4.0f, h), Justification::centredLeft, false);
    return x + w;
}

void paintTelemetry(Graphics& g, const String& text, Rectangle<float> r, Justification j, bool live) {
    g.setColour(live ? ok : faint);
    g.setFont(css(9.5f, 500));
    g.drawText(text, r, j, false);
}

void paintSeam(Graphics& g, Rectangle<float> r) {
    g.setColour(Colour(0xff020203));
    g.fillRect(r.withWidth(1.0f));
    g.setColour(seam);
    g.fillRect(r.withTrimmedLeft(1.0f).withWidth(1.0f));
}

void paintInset(Graphics& g, Rectangle<float> r, float radius) {
    // --sh-well: inset 0 1px 4px rgba(0,0,0,.86), 0 1px 0 rgba(255,255,255,.05)
    g.setColour(Colours::white.withAlpha(0.05f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.0f), radius);
    g.setColour(Colour(0xd6030305));
    g.fillRoundedRectangle(r, radius);
    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, radius);
        g.reduceClipRegion(clip);
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.86f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 5.0f, false));
        g.fillRect(r.withHeight(5.0f));
    }
    g.setColour(edge);
    g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
}

void paintMacroBay(Graphics& g, Rectangle<float> r) {
    g.setColour(Colours::white.withAlpha(0.05f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.0f), 4.0f);
    g.setGradientFill(ColourGradient(bayTop, 0, r.getY(), bayBot, 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, 4.0f);
    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, 4.0f);
        g.reduceClipRegion(clip);
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.86f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 5.0f, false));
        g.fillRect(r.withHeight(5.0f));
    }
    g.setColour(seam);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    ColourGradient rim(Colours::transparentBlack, r.getX() + 16.0f, 0, Colours::transparentBlack, r.getRight() - 16.0f, 0, false);
    rim.addColour(0.5, rimCatch.withMultipliedAlpha(0.55f));
    g.setGradientFill(rim);
    g.fillRect(r.getX() + 16.0f, r.getY(), r.getWidth() - 32.0f, 1.0f);
}

void paintBarMeter(Graphics& g, Rectangle<float> r, const String& lbl, float frac, const String& value) {
    const auto lf = css(9.5f, 400), vf = css(10.5f, 500);
    const float lw = GlyphArrangement::getStringWidth(lf, lbl);
    g.setFont(lf);
    g.setColour(faint);
    g.drawText(lbl, r.withWidth(lw + 2.0f), Justification::centredLeft, false);
    const auto rail = Rectangle<float>(r.getX() + lw + 8.0f, r.getCentreY() - 2.0f, 64.0f, 4.0f);
    g.setColour(well);
    g.fillRoundedRectangle(rail, 2.0f);
    g.setColour(seam);
    g.drawRoundedRectangle(rail.reduced(0.5f), 2.0f, 1.0f);
    const auto inner = rail.reduced(1.0f);
    if (frac > 0.0f) {
        const auto fill = inner.withWidth(inner.getWidth() * jlimit(0.0f, 1.0f, frac));
        g.setGradientFill(ColourGradient(purple, fill.getX(), 0, purpleHi, fill.getX() + inner.getWidth(), 0, false));
        g.fillRect(fill);
    }
    g.setFont(vf);
    g.setColour(ink);
    g.drawText(value, r.withLeft(rail.getRight() + 8.0f), Justification::centredRight, false);
}

void paintLedMeter(Graphics& g, float x, float y, int litL, int litR) {
    g.setColour(seam);
    g.fillRect(x, y, 1.0f, 11.0f);
    for (int row = 0; row < 2; ++row) {
        const int lit = row == 0 ? litL : litR;
        for (int i = 0; i < 12; ++i) {
            const auto cell = Rectangle<float>(x + 13.0f + (float) i * 5.0f, y + (float) row * 7.0f, 3.0f, 4.0f);
            g.setColour(i >= lit ? Colours::white.withAlpha(0.08f) : i >= 10 ? ok : i >= 8 ? purpleHi : purple);
            g.fillRoundedRectangle(cell, 1.0f);
        }
    }
}

void paintGainRail(Graphics& g, Rectangle<float> r, float frac, Colour c) {
    g.setColour(well);
    g.fillRoundedRectangle(r, 2.0f);
    g.setColour(seam);
    g.drawRoundedRectangle(r.reduced(0.5f), 2.0f, 1.0f);
    const float cy = r.getCentreY(), h = jlimit(0.0f, 1.0f, std::abs(frac)) * (r.getHeight() * 0.5f - 1.0f);
    if (h > 0.25f) {
        const auto bar = Rectangle<float>(r.getX() + 2.0f, frac < 0 ? cy : cy - h, r.getWidth() - 4.0f, h);
        g.setGradientFill(ColourGradient(c.interpolatedWith(Colours::white, 0.6f), 0, bar.getY(), c, 0, bar.getBottom(), false));
        g.fillRect(bar);
    }
    g.setColour(edge);
    g.fillRect(r.getX() + 1.0f, cy, r.getWidth() - 2.0f, 1.0f);
}

void paintIcon(Graphics& g, Icon icon, Rectangle<float> box, Colour c) {
    struct Def { const char* d; float vb, stroke; };
    static const Def defs[] = {
        { "M7.5 3L4.5 6L7.5 9", 12.0f, 1.4f },
        { "M4.5 3L7.5 6L4.5 9", 12.0f, 1.4f },
        { "M3 2.75A.75.75 0 013.75 2h6.94a.75.75 0 01.53.22l2.56 2.56a.75.75 0 01.22.53v7.94a.75.75 0 01-.75.75h-9.5a.75.75 0 01-.75-.75V2.75zM5.5 2v3.5h5V2M5.5 14V9.75h5V14", 16.0f, 1.3f },
        { "M5.5 4.25L2.75 7l2.75 2.75M3 7h6.25a3.5 3.5 0 110 7H7.5", 16.0f, 1.4f },
        { "M10.5 4.25L13.25 7l-2.75 2.75M13 7H6.75a3.5 3.5 0 100 7H8.5", 16.0f, 1.4f },
        { "M3 4.5L6 7.5L9 4.5", 12.0f, 1.6f },
    };
    static std::map<int, Path> paths;
    const int k = (int) icon;
    auto it = paths.find(k);
    if (it == paths.end()) it = paths.emplace(k, Drawable::parseSVGPath(defs[k].d)).first;
    const float sc = box.getWidth() / defs[k].vb;
    g.setColour(c);
    g.strokePath(it->second, PathStrokeType(defs[k].stroke, PathStrokeType::curved, PathStrokeType::rounded),
                 AffineTransform::scale(sc).translated(box.getX(), box.getY()));
}

} // namespace studio

} // namespace Cua

// ==================================================================================== finish picker

namespace cua {

namespace {
const char* const kFinishCodes[3] = { "CHR", "FRS", "LIM" };
const uint32 kFinishLed[3] = { 0xffa88cf2, 0xff84ccfc, 0xffaef230 };
} // namespace

FinishPicker::FinishPicker() {
    Cua::addListener(this);
    setTitle("Finish");
    lastSeen = File(String(settingsPath())).getLastModificationTime();
    startTimer(1000);
}

FinishPicker::~FinishPicker() {
    stopTimer();
    Cua::removeListener(this);
}

// .finish-opt: 7 px side padding around 9 px tracked text, 2 px rail padding and gaps
Rectangle<float> FinishPicker::option(int i) const {
    const auto f = Cua::css(9.0f, 500, 0.06f);
    float x = 3.0f;
    for (int k = 0; k < i; ++k) x += GlyphArrangement::getStringWidth(f, kFinishCodes[k]) + 14.0f + 2.0f;
    return { x, 3.0f, GlyphArrangement::getStringWidth(f, kFinishCodes[i]) + 14.0f, (float) getHeight() - 6.0f };
}

void FinishPicker::paint(Graphics& g) {
    Cua::studio::paintInset(g, getLocalBounds().toFloat());
    g.setFont(Cua::css(9.0f, 500, 0.06f));
    for (int i = 0; i < 3; ++i) {
        const auto o = option(i);
        const bool on = (int) Cua::finish() == i;
        if (on) {
            g.setColour(Colours::black.withAlpha(0.72f));
            g.fillRoundedRectangle(o.translated(0.0f, 1.0f), 2.0f);
            g.setGradientFill(ColourGradient(Cua::keyOnTop, 0, o.getY(), Cua::keyOnBot, 0, o.getBottom(), false));
            g.fillRoundedRectangle(o, 2.0f);
            g.setColour(Colours::white.withAlpha(0.08f));
            g.fillRect(o.reduced(2.0f, 0.0f).withHeight(1.0f));
        }
        // label 9 px with a 2 px gap over a 12 x 2 LED, the pair centred
        const auto text = o.withHeight(9.0f).withY(o.getCentreY() - 6.5f);
        g.setColour(on ? Cua::ink : hover == i ? Cua::dim : Cua::faint);
        g.drawText(kFinishCodes[i], text.expanded(4.0f, 2.0f), Justification::centred, false);
        const auto led = Rectangle<float>(12.0f, 2.0f).withCentre({ o.getCentreX(), text.getBottom() + 3.0f });
        const auto col = Colour(kFinishLed[i]);
        if (on) {
            g.setColour(col.withAlpha(0.35f));
            g.fillRoundedRectangle(led.expanded(2.0f, 1.5f), 2.0f);
        }
        g.setColour(col.withAlpha(on ? 1.0f : 0.45f));
        g.fillRoundedRectangle(led, 1.0f);
    }
}

String FinishPicker::getTooltip() {
    return "Finish: " + Cua::finishName(Cua::finish()) + ". Applies to every Chained Up plug-in.";
}

void FinishPicker::mouseMove(const MouseEvent& e) {
    int h = -1;
    for (int i = 0; i < 3; ++i) if (option(i).contains(e.position)) h = i;
    if (h != hover) {
        hover = h;
        setMouseCursor(h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        repaint();
    }
}

void FinishPicker::mouseExit(const MouseEvent&) {
    hover = -1;
    repaint();
}

void FinishPicker::mouseUp(const MouseEvent& e) {
    for (int i = 0; i < 3; ++i)
        if (option(i).contains(e.position)) Cua::setFinish((Cua::Finish) i, true);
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
bool isCaption(const Label& l) { return Cua::isMonoFace(l.getFont()) && l.getFont().getHeight() < 12.0f; }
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

Font ChainedUpLookAndFeel::font(float height, bool bold) { return Cua::cachedFont(bold ? Cua::kBold : Cua::kRegular, height, 0.0f); }
Font ChainedUpLookAndFeel::caption() { return Cua::label(10.0f, 0.12f); }

// ------------------------------------------------------------------------------------ knobs

// Knob: dial on top, the value under it (.knob-val: 4 px gap, 10.5 px; hero dials 11.5 px in a small
// well). Hw-fader (LinearBar): a 3 px track on the left, the value right-aligned in 44 px.
namespace {
bool isHero(const Slider& s) { return s.getProperties().contains("hero"); }
constexpr int kValH = 14, kHeroValH = 21, kFaderValW = 44;
} // namespace

Slider::SliderLayout ChainedUpLookAndFeel::getSliderLayout(Slider& s) {
    Slider::SliderLayout l;
    auto r = s.getLocalBounds();
    if (s.getSliderStyle() == Slider::LinearBar) {
        l.textBoxBounds = r.removeFromRight(kFaderValW);
        r.removeFromRight(8);
        l.sliderBounds = r;
        return l;
    }
    if (!s.isRotary()) {
        l.sliderBounds = r;
        l.textBoxBounds = r;
        return l;
    }
    const bool hero = isHero(s);
    auto val = r.removeFromBottom(hero ? kHeroValH : kValH);
    r.removeFromBottom(4);
    l.sliderBounds = r;
    const int tw = jmin(val.getWidth(), hero ? 64 : 80);
    l.textBoxBounds = val.withSizeKeepingCentre(tw, val.getHeight());
    return l;
}

Label* ChainedUpLookAndFeel::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    const bool fader = s.getSliderStyle() == Slider::LinearBar;
    l->setJustificationType(fader ? Justification::centredRight : Justification::centred);
    l->setFont(Cua::css(isHero(s) ? 11.5f : 10.5f, 500));
    l->setBorderSize({});
    l->setColour(Label::textColourId, Cua::ink);
    l->setColour(Label::backgroundColourId, Colours::transparentBlack);
    l->setColour(Label::outlineColourId, Colours::transparentBlack);
    l->setColour(TextEditor::backgroundColourId, Cua::well);
    l->setColour(TextEditor::textColourId, Cua::ink);
    l->setColour(TextEditor::highlightColourId, Cua::purple.withAlpha(0.3f));
    return l;
}

// Dark machined knobs (Studio V5): a tick scale lit up to the value, a recessed track with a glowing
// arc, a black cap with a glass highlight and a bone pointer. The body (shadow, scale, track, cap)
// never changes with the value, so it is drawn once per size and finish into an image and blitted;
// each repaint only strokes the arc, the lit ticks and the pointer.
namespace {
struct KnobGeom {
    float size, r, tIn, tOut, thick, glow, pointer, tickW;
    bool hero;
    explicit KnobGeom(float sz) : size(sz), hero(sz >= 80.0f) {
        const float k = jlimit(1.0f, 1.5f, sz / 48.0f);
        r = sz * 0.39f;
        tIn = r + (hero ? 5.6f : 4.0f);
        tOut = r + (hero ? 8.4f : 6.0f);
        thick = (hero ? 3.2f : 2.3f) * k;
        glow = (hero ? 6.8f : 4.6f) * k;
        pointer = (hero ? 2.3f : 1.75f) * k;
        tickW = hero ? 1.25f : 1.0f;
    }
    int ticks() const { return hero ? 15 : 11; }
    float pad() const { return tOut + 12.0f - size * 0.5f; } // room for the scale and the cast shadow
};

Point<float> polar(Point<float> c, float a, float rad) { return { c.x + std::sin(a) * rad, c.y - std::cos(a) * rad }; }

Image knobBody(const KnobGeom& kg, float start, float end, float scale) {
    // keyed by pixel size, angles and finish; a handful of entries per editor
    static std::map<std::tuple<int, int, int, int>, Image> cache;
    const auto key = std::make_tuple(roundToInt(kg.size * scale * 4.0f), roundToInt(start * 1000.0f), roundToInt(end * 1000.0f), Cua::generation());
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    if (cache.size() > 64) cache.clear();

    const float half = kg.size * 0.5f + kg.pad();
    Image img(Image::ARGB, jmax(1, roundToInt(half * 2.0f * scale)), jmax(1, roundToInt(half * 2.0f * scale)), true);
    Graphics g(img);
    g.addTransform(AffineTransform::scale(scale));
    const Point<float> c(half, half);
    const float capR = kg.r * 0.80f;
    const auto cap = Rectangle<float>(capR * 2.0f, capR * 2.0f).withCentre(c);

    // drop-shadow(0 5px 10px rgba(0,0,0,.72)) under the cap
    {
        const auto sc = c.translated(0.0f, 5.0f);
        const float sr = capR + 10.0f;
        ColourGradient sh(Colours::black.withAlpha(0.72f), sc.x, sc.y, Colours::transparentBlack, sc.x + sr, sc.y, true);
        sh.addColour((double) (capR / sr), Colours::black.withAlpha(0.5f));
        g.setGradientFill(sh);
        g.fillEllipse(Rectangle<float>(sr * 2.0f, sr * 2.0f).withCentre(sc));
    }
    // the scale, unlit
    g.setColour(Colours::white.withAlpha(0.14f * 0.55f));
    for (int i = 0; i < kg.ticks(); ++i) {
        const float a = start + (end - start) * (float) i / (float) (kg.ticks() - 1);
        g.drawLine(Line<float>(polar(c, a, kg.tIn), polar(c, a, kg.tOut)), kg.tickW);
    }
    // recessed track
    Path track;
    track.addCentredArc(c.x, c.y, kg.r + 1.0f, kg.r + 1.0f, 0.0f, start, end, true);
    g.setColour(Colours::white.withAlpha(0.085f));
    g.strokePath(track, PathStrokeType(kg.thick, PathStrokeType::curved, PathStrokeType::rounded));
    // black cap: lit from the top, falling into the well colour
    ColourGradient face(Colours::white.withAlpha(0.19f), cap.getX(), cap.getY(), Cua::well, cap.getX() + cap.getWidth() * 0.2f, cap.getBottom(), false);
    face.addColour(0.32, Cua::raised);
    g.setGradientFill(face);
    g.fillEllipse(cap);
    ColourGradient rim(Colours::white.withAlpha(0.42f), c.x, cap.getY(), Colours::black.withAlpha(0.78f), c.x, cap.getBottom(), false);
    rim.addColour(0.48, Colours::white.withAlpha(0.08f));
    g.setGradientFill(rim);
    g.drawEllipse(cap.reduced(0.6f), 1.2f);
    // glass highlight
    const auto glass = Rectangle<float>(kg.r, kg.r * 0.56f).withCentre(c.translated(0.0f, -kg.r * 0.30f));
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.24f), c.x, glass.getY(), Colours::transparentWhite, c.x, glass.getBottom(), false));
    g.fillEllipse(glass);

    cache.emplace(key, img);
    return img;
}
} // namespace

void ChainedUpLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    // even size on a whole-pixel centre, so rings, ticks and the cap land on the pixel grid
    const KnobGeom kg((float) (jmin(w, h) / 2 * 2));
    const auto c = Point<float>((float) (x + w / 2), (float) (y + h / 2));
    const float angle = start + pos * (end - start);
    const float a = s.isEnabled() ? 1.0f : 0.36f; // disabled knobs dim as a whole
    const auto col = s.isColourSpecified(Slider::rotarySliderFillColourId) ? s.findColour(Slider::rotarySliderFillColourId) : Cua::purple;

    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto body = knobBody(kg, start, end, scale);
    const float half = kg.size * 0.5f + kg.pad();
    g.setOpacity(a);
    g.drawImageTransformed(body, AffineTransform::scale(1.0f / scale).translated(c.x - half, c.y - half));

    // lit ticks up to the value
    g.setColour(col.withAlpha(0.78f * a));
    for (int i = 0; i < kg.ticks(); ++i) {
        const float ta = start + (end - start) * (float) i / (float) (kg.ticks() - 1);
        if (ta > angle + 0.02f) break;
        g.drawLine(Line<float>(polar(c, ta, kg.tIn), polar(c, ta, kg.tOut)), kg.tickW);
    }

    // glowing value arc (start-to-angle, or bipolar from 0)
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength(0.0) * (end - start) : start;
    if (std::abs(angle - from) > 0.01f) {
        Path arc;
        arc.addCentredArc(c.x, c.y, kg.r + 1.0f, kg.r + 1.0f, 0.0f, jmin(from, angle), jmax(from, angle), true);
        g.setColour(col.withAlpha(0.24f * a));
        g.strokePath(arc, PathStrokeType(kg.glow, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(col.withMultipliedAlpha(a));
        g.strokePath(arc, PathStrokeType(kg.thick, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // bone pointer
    g.setColour(Cua::ink.withMultipliedAlpha(a));
    g.drawLine(Line<float>(polar(c, angle, kg.r * 0.28f), polar(c, angle, kg.r * 0.72f)), kg.pointer);
}

void ChainedUpLookAndFeel::drawLabel(Graphics& g, Label& l) {
    if (auto* s = dynamic_cast<Slider*>(l.getParentComponent()); s != nullptr) {
        const float a = s->isEnabled() ? 1.0f : 0.36f;
        if (!l.isBeingEdited()) {
            const bool hero = isHero(*s) && s->isRotary();
            auto r = l.getLocalBounds().toFloat();
            const auto f = Cua::css(hero ? 11.5f : 10.5f, 500);
            if (hero) { // .knob-wrap.hero .knob-val: a 2 x 8 px padded well around the value
                const float w = jmin(r.getWidth(), GlyphArrangement::getStringWidth(f, l.getText()) + 18.0f);
                g.setOpacity(a);
                Cua::studio::paintInset(g, r.withSizeKeepingCentre(w, r.getHeight()), 2.0f);
            }
            g.setColour(Cua::ink.withMultipliedAlpha(a));
            g.setFont(f);
            g.drawFittedText(l.getText(), l.getLocalBounds(), l.getJustificationType(), 1, 0.8f);
        }
        return;
    }
    // combo box text and captions: uppercase, tracked
    if ((isCaption(l) || dynamic_cast<ComboBox*>(l.getParentComponent()) != nullptr) && !l.isBeingEdited()) {
        g.setColour(l.findColour(Label::textColourId).withMultipliedAlpha(l.isEnabled() ? 1.0f : 0.5f));
        g.setFont(l.getFont());
        g.drawFittedText(l.getText().toUpperCase(), l.getBorderSize().subtractedFrom(l.getLocalBounds()), l.getJustificationType(), 1, 0.85f);
        return;
    }
    LookAndFeel_V4::drawLabel(g, l);
}

// .hw-fader: a 3 px recessed track, accent fill up to the value and a satin-silver 5 x 13 cap.
void ChainedUpLookAndFeel::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          Slider::SliderStyle style, Slider& s) {
    if (style != Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, 0, 0, style, s); return; }
    const auto track = Rectangle<float>((float) x, (float) y + (float) h * 0.5f - 1.5f, (float) w, 3.0f);
    g.setColour(Colours::white.withAlpha(0.06f));
    g.fillRoundedRectangle(track.translated(0.0f, 1.0f), 2.0f);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(track, 2.0f);
    g.setColour(Colours::black.withAlpha(0.9f));
    g.fillRect(track.reduced(1.0f, 0.0f).withHeight(1.0f));
    const float frac = jlimit(0.0f, 1.0f, (float) s.valueToProportionOfLength(s.getValue()));
    const float cx = track.getX() + track.getWidth() * frac;
    if (frac > 0.0f) {
        ColourGradient fill(Cua::purpleLo, track.getX(), 0, Cua::purpleHi, cx, 0, false);
        fill.addColour(0.68, Cua::purple);
        g.setGradientFill(fill);
        g.fillRoundedRectangle(track.withRight(cx), 2.0f);
    }
    const auto cap = Rectangle<float>(5.0f, 13.0f).withCentre({ cx, track.getCentreY() });
    g.setColour(Colours::black.withAlpha(0.9f));
    g.fillRoundedRectangle(cap.translated(0.0f, 1.0f).expanded(0.5f), 1.5f);
    ColourGradient metal(Colour(0xfff3f4f8), 0, cap.getY(), Colour(0xff6d717d), 0, cap.getBottom(), false);
    metal.addColour(0.6, Colour(0xffaeb2be));
    g.setGradientFill(metal);
    g.fillRoundedRectangle(cap, 1.5f);
    g.setColour(Colours::white.withAlpha(0.9f));
    g.fillRect(cap.reduced(1.0f, 0.0f).withHeight(1.0f));
}

// ------------------------------------------------------------------------------------ buttons
//
// Machined hardware keys (.hw-key). Properties pick the variant:
//   "primary"  satin-silver keycap when on (ON / main mode switches)
//   (default)  dark anodised key with a 2 px glowing slit when on (buttonOnColourId)
//   "tab"      band key: well, a 2 px LED strip on top when "bandOn" (3 px when selected)
//   "ghost"    borderless icon button ("icon": Cua::studio::Icon); "step": preset arrows
//   "silent"   no background at all (text only)

namespace {
void keyShadow(Graphics& g, Rectangle<float> r, float rad, float a) {
    g.setColour(Colours::black.withAlpha(a));
    g.fillRoundedRectangle(r.translated(0.0f, 1.0f).expanded(0.5f, 0.5f), rad);
}
} // namespace

void ChainedUpLookAndFeel::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const auto& p = b.getProperties();
    const auto accent = b.findColour(TextButton::buttonOnColourId);
    constexpr float rad = 4.0f;
    if (p.contains("silent")) return;
    if (p.contains("seg")) { // .seg-btn inside a Segmented rail
        if (!on) return;
        if (p["seg"].toString() == "quiet") {
            keyShadow(g, r, 2.0f, 0.72f);
            g.setGradientFill(ColourGradient(Cua::keyOnTop, 0, r.getY(), Cua::keyOnBot, 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, 2.0f);
            g.setColour(Cua::purple);
            g.fillRect(r.withTop(r.getBottom() - 2.0f).reduced(1.0f, 0.0f));
        } else {
            keyShadow(g, r, 2.0f, 0.65f);
            ColourGradient metal(Cua::silverTop, 0, r.getY(), Cua::silverBot, 0, r.getBottom(), false);
            metal.addColour(0.52, Cua::silverMid);
            g.setGradientFill(metal);
            g.fillRoundedRectangle(r, 2.0f);
            g.setColour(Colours::white.withAlpha(0.8f));
            g.fillRect(r.reduced(2.0f, 0.0f).withHeight(1.0f));
        }
        return;
    }
    if (!b.isEnabled()) g.beginTransparencyLayer(0.36f);
    if (p.contains("ghost") || p.contains("step")) {
        if (hi && b.isEnabled()) {
            if (p.contains("step")) {
                g.setColour(Colours::white.withAlpha(0.06f));
                g.fillRoundedRectangle(r, 2.0f);
            } else {
                g.setColour(Cua::keyTop);
                g.fillRoundedRectangle(r, rad);
                g.setColour(Cua::seam);
                g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
            }
        }
    } else if (p.contains("tab")) {
        if (on) {
            keyShadow(g, r, rad, 0.72f);
            g.setGradientFill(ColourGradient(Cua::keyOnTop, 0, r.getY(), Cua::keyOnBot, 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, rad);
        } else {
            g.setColour(Cua::well);
            g.fillRoundedRectangle(r, rad);
        }
        g.setColour(on || hi ? Cua::edge : Cua::seam);
        g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
        if ((bool) p["bandOn"]) {
            Graphics::ScopedSaveState ss(g);
            Path clip;
            clip.addRoundedRectangle(r.reduced(1.0f), rad - 1.0f);
            g.reduceClipRegion(clip);
            g.setColour(accent.withAlpha(on ? 1.0f : 0.8f));
            g.fillRect(r.reduced(1.0f).withHeight(on ? 3.0f : 2.0f));
        }
    } else if (on && p.contains("primary")) {
        keyShadow(g, r, rad, 0.78f);
        ColourGradient metal(Cua::silverTop, 0, r.getY(), Cua::silverBot, 0, r.getBottom(), false);
        metal.addColour(0.52, Cua::silverMid);
        g.setGradientFill(metal);
        g.fillRoundedRectangle(r, rad);
        g.setColour(Colours::white.withAlpha(down ? 0.4f : 0.85f));
        g.fillRect(r.reduced(rad, 0.0f).withHeight(1.0f).translated(0.0f, 1.0f));
        g.setColour(Colours::black.withAlpha(0.28f));
        g.fillRect(r.reduced(rad, 0.0f).withY(r.getBottom() - 2.0f).withHeight(1.0f));
        g.setColour(Cua::silverEdge);
        g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
    } else {
        keyShadow(g, r, rad, 0.72f);
        if (on) g.setGradientFill(ColourGradient(Cua::keyOnTop, 0, r.getY(), Cua::keyOnBot, 0, r.getBottom(), false));
        else if (hi || down) g.setColour(Cua::keyHover);
        else g.setGradientFill(ColourGradient(Cua::keyTop, 0, r.getY(), Cua::keyBot, 0, r.getBottom(), false));
        g.fillRoundedRectangle(r, rad);
        g.setColour(Colours::white.withAlpha(0.08f));
        g.fillRect(r.reduced(rad, 0.0f).withHeight(1.0f).translated(0.0f, 1.0f));
        g.setColour(on || hi ? Cua::edge : Cua::seam);
        g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
        if (on) { // the luminous optical slit
            const float inset = r.getHeight() <= 24.0f ? 5.0f : 6.0f;
            const auto slit = Rectangle<float>(r.getX() + 4.0f, r.getY() + inset, 2.0f, r.getHeight() - inset * 2.0f);
            g.setColour(accent.withAlpha(0.35f));
            g.fillRoundedRectangle(slit.expanded(2.0f, 1.0f), 2.0f);
            g.setColour(accent);
            g.fillRoundedRectangle(slit, 1.0f);
        }
    }
    if (!b.isEnabled()) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::drawButtonText(Graphics& g, TextButton& b, bool hi, bool) {
    const auto& p = b.getProperties();
    const bool on = b.getToggleState();
    const float a = b.isEnabled() ? 1.0f : 0.36f;
    if (p.contains("ghost") || p.contains("step")) {
        const float s = p.contains("step") ? 12.0f : 14.0f;
        const auto col = (hi && b.isEnabled()) ? Cua::ink : p.contains("step") ? Cua::faint : Cua::dim;
        Cua::studio::paintIcon(g, (Cua::studio::Icon) (int) p["icon"],
                               Rectangle<float>(s, s).withCentre(b.getLocalBounds().toFloat().getCentre()), col.withMultipliedAlpha(a));
        return;
    }
    if (p.contains("seg")) {
        const bool quiet = p["seg"].toString() == "quiet";
        g.setFont(Cua::css(9.5f, on && quiet ? 500 : 600, 0.08f));
        g.setColour((on ? (quiet ? Cua::ink : Cua::silverInk) : hi ? Cua::dim : Cua::faint).withMultipliedAlpha(a));
        g.drawText(b.getButtonText().toUpperCase(), b.getLocalBounds(), Justification::centred, false);
        return;
    }
    if (p.contains("tab")) {
        g.setFont(Cua::css(10.5f, 500));
        g.setColour((on ? Cua::ink : hi ? Cua::dim : Cua::faint).withMultipliedAlpha(a));
        g.drawText(b.getButtonText(), b.getLocalBounds(), Justification::centred, false);
        return;
    }
    const bool caps = !p.contains("noCaps");
    const bool small = b.getHeight() <= 24 || p.contains("silent"); // .preset-name is 10.5 px too
    g.setFont(Cua::css(small ? 10.5f : 9.5f, 600, caps ? 0.08f : 0.02f));
    const bool primary = on && p.contains("primary");
    g.setColour((primary ? Cua::silverInk : (on || hi || p.contains("silent")) ? Cua::ink : Cua::dim).withMultipliedAlpha(a));
    const auto text = caps ? b.getButtonText().toUpperCase() : b.getButtonText();
    auto r = b.getLocalBounds();
    if (on && !primary && !p.contains("silent")) r.removeFromLeft(3); // the slit
    g.drawFittedText(text, r.reduced(2, 0), Justification::centred, 1, 0.8f);
}

// ------------------------------------------------------------------------------------ combo

// .hw-select: recessed, seam edge, tracked caps and a stroked chevron.
void ChainedUpLookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) {
    auto r = Rectangle<float>(0, 0, (float) w, (float) h);
    if (!box.isEnabled()) g.beginTransparencyLayer(0.42f);
    g.setColour(Colours::white.withAlpha(0.05f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.0f), 4.0f);
    g.setColour(Colour(0xdb030305));
    g.fillRoundedRectangle(r, 4.0f);
    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, 4.0f);
        g.reduceClipRegion(clip);
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.86f), 0, 0, Colours::transparentBlack, 0, 5.0f, false));
        g.fillRect(r.withHeight(5.0f));
    }
    g.setColour(box.isMouseOver(true) ? Cua::edge : Cua::seam);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    Cua::studio::paintIcon(g, Cua::studio::Icon::Chevron, Rectangle<float>((float) w - 8.0f - 10.0f, (float) h * 0.5f - 5.0f, 10.0f, 10.0f), Cua::faint);
    if (!box.isEnabled()) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::positionComboBoxText(ComboBox& box, Label& l) {
    const int left = box.getHeight() <= 24 ? 8 : 12;
    l.setBounds(left, 0, box.getWidth() - left - 22, box.getHeight());
    l.setBorderSize({});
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
