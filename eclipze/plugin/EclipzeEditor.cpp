#include "EclipzeEditor.h"
#include <limits>
#include "ChainedUpWindow.h"

using namespace juce;

namespace {
String fmtLufs(float v) { return v > -100.0f ? String(v, 1) : String("--"); }
String fmtDb(float v) {
    if (std::abs(v) < 0.05f) return "0.0 dB";
    return (v > 0 ? "+" : "") + String(v, 1) + " dB";
}
String fmtTime(double s) {
    if (s < 0) s = 0;
    const int m = (int) (s / 60.0), sec = (int) std::fmod(s, 60.0);
    return String(m) + ":" + String(sec).paddedLeft('0', 2);
}
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };
} // namespace

// ------------------------------------------------------------------------------------ widgets

EzKnob::EzKnob(const String& caption, EzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment(state, id, slider) {
    slider.setRotaryParameters(MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Cua::well);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setJustificationType(Justification::centred);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void EzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

EzField::EzField(const String& caption, EzAPVTS& state, const char* id, const String& tip, int captionWidth)
    : captionW(captionWidth), slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredRight);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void EzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    r.removeFromLeft(8);
    slider.setBounds(r);
}

EzToggle::EzToggle(const String& text, EzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

// ------------------------------------------------------------------------------------ A/B switch

AbSwitch::AbSwitch(EclipzeAudioProcessor& p)
    : attachment(*p.apvts.getParameter(EzIds::ab), [this](float v) { onRef = v > 0.5f; repaint(); }) {
    attachment.sendInitialUpdate();
    setMouseCursor(MouseCursor::PointingHandCursor);
    setTooltip("Switch between your mix and the reference. Both play at the same loudness");
}

void AbSwitch::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(Cua::well);
    g.fillRoundedRectangle(r, Cua::kR);
    const auto inner = r.reduced(5.0f);
    const float half = inner.getWidth() * 0.5f;
    for (int side = 0; side < 2; ++side) {
        auto h = inner.withWidth(half).translated((float) side * half, 0.0f);
        const bool sel = (side == 1) == onRef;
        const auto accent = side == 0 ? EzColours::mix : EzColours::ref;
        if (sel) {
            DropShadow(accent.withAlpha(0.35f), 10, { 0, 3 }).drawForRectangle(g, h.reduced(2.0f).toNearestInt());
            ColourGradient grad(accent.brighter(0.25f), h.getX(), h.getY(), accent.darker(0.15f), h.getRight(), h.getBottom(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(h, Cua::kR);
        }
        g.setColour(sel ? Cua::onAccent : Cua::dim);
        g.setFont(Cua::display(42.0f));
        g.drawText(side == 0 ? "MIX" : "REF", h.withTrimmedBottom(26.0f).withTrimmedTop(8.0f), Justification::centred);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.setColour(sel ? Cua::onAccent.withAlpha(0.85f) : Cua::faint);
        const String sub = side == 0 ? String("your track") : refName.isNotEmpty() ? refName : String("no reference");
        g.drawFittedText(sub, h.removeFromBottom(30.0f).reduced(8.0f, 0.0f).toNearestInt(), Justification::centredTop, 1, 0.85f);
    }
}

void AbSwitch::mouseDown(const MouseEvent& e) {
    // click a side to pick it; click the lit side to flip
    const bool clickedRef = e.position.x > (float) getWidth() * 0.5f;
    const bool target = clickedRef == onRef ? !onRef : clickedRef;
    attachment.setValueAsCompleteGesture(target ? 1.0f : 0.0f);
}

// ------------------------------------------------------------------------------------ the card

EclipzeView::EclipzeView(EclipzeAudioProcessor& p) : proc(p) {}

Rectangle<float> EclipzeView::overviewArea() const {
    auto r = getLocalBounds().toFloat().reduced(18.0f, 0.0f);
    r.removeFromTop(52.0f);
    return r.withHeight(jmax(70.0f, (float) getHeight() * 0.2f));
}

Rectangle<float> EclipzeView::spectrumArea() const {
    auto r = getLocalBounds().toFloat().reduced(18.0f, 0.0f);
    r.setTop(overviewArea().getBottom() + 30.0f);
    return r.withHeight(jmax(90.0f, (float) getHeight() * 0.38f)).withTrimmedRight(40.0f);
}

Rectangle<float> EclipzeView::historyArea() const {
    auto r = getLocalBounds().toFloat().reduced(18.0f, 0.0f);
    r.setTop(spectrumArea().getBottom() + 54.0f);
    r.removeFromBottom(30.0f);
    return r.withTrimmedRight(40.0f);
}

bool EclipzeView::tickSpectrum(double now) {
    using Tap = EclipzeAudioProcessor::SpectrumTap;
    constexpr int fftN = cua::RingSpectrum::kFft, hop = cua::RingSpectrum::kHop;
    const auto& tap = proc.spectrumTap();
    const long long w = tap.written.load(std::memory_order_acquire);
    const float dt = lastSpecTime > 0.0 && now > 0.0 ? (float) jlimit(0.0, 0.1, now - lastSpecTime) : 0.0f;
    lastSpecTime = now;
    if (w < fftN) return false;
    const bool fresh = w != lastWritten;
    lastWritten = w;
    if (!fresh && specReady) return false; // the host is stopped: hold the picture
    const double fs = proc.sampleRateNow();
    const bool onRef = proc.apvts.getRawParameterValue(EzIds::ab)->load() > 0.5f;
    // spectrogram rows of the side you hear, one per hop; a screenful back the first time
    const long long oldest = w - Tap::kSize + fftN + hop;
    if (specPos < 0 || specPos < oldest || specPos > w) specPos = jmax(oldest, w - (long long) kSpecRows * hop);
    float row[kSpecPts];
    for (int added = 0; specPos + hop <= w && added < kSpecRows; ++added) {
        specPos += hop;
        analyzer.analyse(onRef ? tap.ref.data() : tap.mix.data(), Tap::kMask, specPos, fs, row);
        spectro.push(row, kSpecPts);
    }
    analyzer.analyse(tap.mix.data(), Tap::kMask, w, fs, tMix);
    analyzer.analyse(tap.ref.data(), Tap::kMask, w, fs, tRef);
    cua::easeSpectrum(sMix, tMix, kSpecPts, dt, !specReady || now <= 0.0);
    cua::easeSpectrum(sRef, tRef, kSpecPts, dt, !specReady || now <= 0.0);
    specReady = true;
    return true;
}

void EclipzeView::pushHistory() {
    const auto& o = proc.readout;
    Point2 pt;
    if (o.playing.load()) {
        const float m = o.mixShort.load(), r = o.refShort.load();
        pt.mix = m > -70.0f ? m + o.mixGainDb.load() : -200.0f;
        pt.ref = r > -70.0f && o.refPos.load() >= 0.0f ? r + o.refGainDb.load() : -200.0f;
    }
    hist[(size_t) histPos] = pt;
    histPos = (histPos + 1) % kHist;
}

void EclipzeView::paint(Graphics& g) {
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), Cua::kR);
    const int si = proc.currentSlot();
    const auto* t = proc.track(si);

    // header: which reference, how long, how loud as mastered
    auto head = getLocalBounds().toFloat().reduced(18.0f, 0.0f).withHeight(48.0f).withTrimmedTop(10.0f);
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText(String("reference " + String(si + 1)).toUpperCase(), head.removeFromTop(16.0f), Justification::centredLeft);
    g.setColour(Cua::ink);
    g.setFont(Cua::display(24.0f));
    const String title = proc.isLoading(si) ? String("loading...") : t != nullptr ? t->name : String("empty");
    g.drawText(title.toUpperCase(), head.withTrimmedRight(260.0f), Justification::centredLeft);
    if (t != nullptr) {
        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(12.5f));
        g.drawText(fmtTime(t->audio.seconds()) + "   " + fmtLufs((float) t->wholeLufs) + " LUFS as mastered", head,
                   Justification::centredRight);
    }

    paintOverview(g, t);
    paintSpectrum(g);
    paintHistory(g);
}

void EclipzeView::paintSpectrum(Graphics& g) {
    const auto p = spectrumArea().withTrimmedTop(14.0f).withTrimmedBottom(14.0f);
    if (p.getHeight() < 40.0f) return;
    constexpr float kTop = 0.0f, kBottom = -96.0f;
    const float lmin = std::log(cua::RingSpectrum::kMinHz), lspan = std::log(cua::RingSpectrum::kMaxHz) - lmin;
    auto xOf = [&](float hz) { return p.getX() + (std::log(jmax(hz, 1.0f)) - lmin) / lspan * p.getWidth(); };
    auto yOf = [&](float db) { return p.getY() + (kTop - jlimit(kBottom, kTop, db)) / (kTop - kBottom) * p.getHeight(); };
    auto xPt = [&](int i) { return p.getX() + (float) i / (float) (kSpecPts - 1) * p.getWidth(); };
    const bool haveRef = proc.track(proc.currentSlot()) != nullptr;
    const bool onRef = proc.apvts.getRawParameterValue(EzIds::ab)->load() > 0.5f;

    // the mix's level against the reference's, per region (where both play)
    auto region = [&](float lo, float hi) {
        double d = 0.0;
        int cnt = 0;
        for (int i = 0; i < kSpecPts; ++i) {
            const float f = cua::RingSpectrum::pointHz(i);
            if (f >= lo && f < hi && sRef[i] > -90.0f && sMix[i] > -90.0f) { d += sMix[i] - sRef[i]; ++cnt; }
        }
        return cnt > 0 ? (float) (d / cnt) : std::numeric_limits<float>::quiet_NaN(); // NaN: neither side plays there
    };
    // caption, region readout, legend
    auto cap = Rectangle<float>(p.getX(), p.getY() - 18.0f, p.getWidth() + 40.0f, 14.0f);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    g.drawText("SPECTRUM  " + String(CharPointer_UTF8("\xc2\xb7")) + "  MIX VS REFERENCE", cap, Justification::centredLeft);
    if (haveRef && specReady) {
        auto fmt = [](float v) { return std::isnan(v) ? String("--") : (v >= 0.0f ? "+" : "") + String(v, 1); };
        const String t = "MIX VS REF   SUB " + fmt(region(20.0f, 90.0f)) + "   MID " + fmt(region(400.0f, 2500.0f)) + "   AIR " + fmt(region(6000.0f, 20000.0f)) + " dB";
        g.setColour(Cua::ink.withAlpha(0.85f));
        g.setFont(Cua::mono(10.0f));
        g.drawText(t, cap.withTrimmedLeft(250.0f).withTrimmedRight(150.0f), Justification::centredLeft);
    }
    {
        auto lg = cap;
        auto item = [&](const String& t, Colour c) {
            auto r = lg.removeFromRight(56.0f);
            g.setColour(c);
            g.fillRoundedRectangle(r.getX(), r.getCentreY() - 2, 12, 4, 2);
            g.setFont(ChainedUpLookAndFeel::caption());
            g.setColour(Cua::dim);
            g.drawText(t, r.withTrimmedLeft(17), Justification::centredLeft);
        };
        item("REF", EzColours::ref);
        item("MIX", EzColours::mix);
    }

    // well and the heard side's spectrogram behind
    g.setGradientFill(ColourGradient(Cua::well.interpolatedWith(Cua::raised, 0.3f), 0, p.getY(), Cua::well, 0, p.getBottom(), false));
    g.fillRect(p);
    g.setColour(Cua::line);
    g.drawRect(p.expanded(1.0f), 1.0f);
    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(0.4f);
    g.drawImage(spectro.image(), p);
    g.setOpacity(1.0f);

    // grid
    for (float d : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int m = 2; m < 10; ++m) {
            const float f = d * (float) m;
            if (f < 20.0f || f > 20000.0f) continue;
            g.setColour(Cua::ink.withAlpha(0.03f));
            g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
        }
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        g.setColour(Cua::ink.withAlpha(0.07f));
        g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
    }
    for (float db : { -24.0f, -48.0f, -72.0f }) {
        g.setColour(Cua::ink.withAlpha(0.05f));
        g.fillRect(Rectangle<float>(p.getX(), yOf(db), p.getWidth(), 1.0f));
    }
    cua::spec::freqTicks(g, xOf, p.getBottom());
    cua::spec::atmosGrid(g, p);

    if (specReady) {
        Point<float> mp[kSpecPts], rp[kSpecPts];
        for (int i = 0; i < kSpecPts; ++i) { mp[i] = { xPt(i), yOf(sMix[i]) }; rp[i] = { xPt(i), yOf(sRef[i]) }; }
        Path mixL, refL;
        cua::spec::addSmooth(mixL, mp, kSpecPts);
        cua::spec::addSmooth(refL, rp, kSpecPts);
        auto fillOf = [&](const Path& l) {
            Path f = l;
            f.lineTo(p.getRight(), p.getBottom());
            f.lineTo(p.getX(), p.getBottom());
            f.closeSubPath();
            return f;
        };
        if (haveRef) {
            // the gap between the two: where the mix is short of (or over) the reference
            Path gap = mixL;
            for (int i = kSpecPts - 1; i >= 0; --i) gap.lineTo(rp[i]);
            gap.closeSubPath();
            g.setColour(Cua::ink.withAlpha(0.07f));
            g.fillPath(gap);
            const Path rf = fillOf(refL);
            g.setColour(EzColours::ref.withAlpha(cua::spec::fillAlpha(onRef ? 0.22f : 0.1f)));
            g.fillPath(rf);
            cua::spec::fadeDown(g, rf, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.45f);
        }
        const Path mf = fillOf(mixL);
        g.setColour(EzColours::mix.withAlpha(cua::spec::fillAlpha(onRef ? 0.1f : 0.24f)));
        g.fillPath(mf);
        cua::spec::fadeDown(g, mf, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.45f);
        // the side you hear on top, brighter
        if (haveRef && !onRef) cua::spec::trace(g, refL, EzColours::ref.withAlpha(0.7f), 1.1f, 0.08f);
        cua::spec::trace(g, mixL, onRef ? EzColours::mix.withAlpha(0.7f) : EzColours::mix, onRef ? 1.1f : 1.5f, onRef ? 0.08f : 0.14f);
        if (haveRef && onRef) cua::spec::trace(g, refL, EzColours::ref, 1.5f);
    } else {
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        g.drawText("press play: your mix and the reference show here, side by side", p, Justification::centred);
    }
    g.restoreState();

    // axis labels
    g.setFont(Cua::mono(9.5f));
    g.setColour(Cua::dim);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.drawText(f >= 1000.0f ? String((int) (f / 1000.0f)) + "k" : String((int) f), Rectangle<float>(xOf(f) - 20, p.getBottom() + 2, 40, 12), Justification::centred);
    for (float db : { -24.0f, -48.0f, -72.0f })
        g.drawText(String((int) db), Rectangle<float>(p.getRight() + 6, yOf(db) - 6, 32, 12), Justification::centredLeft);
}

void EclipzeView::paintOverview(Graphics& g, const RefTrack* t) {
    const auto a = overviewArea();
    if (t == nullptr) {
        // drop zone
        g.setColour(dragHover ? Cua::purple.withAlpha(0.08f) : Cua::side);
        g.fillRoundedRectangle(a, Cua::kR);
        Path border;
        border.addRoundedRectangle(a.reduced(0.5f), 10.0f);
        const float dash[] = { 6.0f, 5.0f };
        Path dashed;
        PathStrokeType(1.2f).createDashedStroke(dashed, border, dash, 2);
        g.setColour(dragHover ? Cua::purple : Cua::faint);
        g.fillPath(dashed);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(15.0f, true));
        g.drawText(proc.isLoading(proc.currentSlot()) ? "Loading..." : "Drop a reference track here", a.withTrimmedBottom(22.0f), Justification::centred);
        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(12.5f));
        const auto err = proc.lastError();
        g.drawText(err.isNotEmpty() ? err : String("or click to browse   WAV, AIFF, FLAC, MP3, M4A"), a.withTrimmedTop(26.0f), Justification::centred);
        return;
    }

    g.setColour(Cua::side);
    g.fillRoundedRectangle(a, Cua::kR);
    const float mid = a.getCentreY(), half = a.getHeight() * 0.46f;
    const int cols = RefTrack::kOverview;
    const float pos = proc.readout.refPos.load();
    const float playedTo = pos >= 0.0f ? (float) (pos / t->audio.seconds()) : 0.0f;
    if (overview.track != t || overview.name != t->name || !exactlyEqual(overview.lufs, t->wholeLufs) || overview.area != a) {
        overview.track = t;
        overview.name = t->name;
        overview.lufs = t->wholeLufs;
        overview.area = a;
        overview.peaks.clear();
        overview.rms.clear();
        // peak normaliser so quiet masters still fill the lane
        float top = 1e-3f;
        for (int c = 0; c < cols; ++c) top = jmax(top, -t->peakLo[(size_t) c], t->peakHi[(size_t) c]);
        const int w = jmax(1, (int) a.getWidth());
        for (int x = 0; x < w; ++x) {
            const int c0 = x * cols / w, c1 = jmax(c0 + 1, (x + 1) * cols / w);
            float lo = 0, hi = 0, rms = 0;
            for (int c = c0; c < c1; ++c) {
                lo = jmin(lo, t->peakLo[(size_t) c]);
                hi = jmax(hi, t->peakHi[(size_t) c]);
                rms = jmax(rms, t->rms[(size_t) c]);
            }
            overview.peaks.addWithoutMerging({ a.getX() + (float) x, mid - hi / top * half, 1.0f, jmax(1.0f, (hi - lo) / top * half) });
            overview.rms.addWithoutMerging({ a.getX() + (float) x, mid - rms / top * half, 1.0f, jmax(1.0f, 2.0f * rms / top * half) });
        }
    }
    // peaks light, the average level (RMS) deeper inside them; the played part stronger
    const float split = a.getX() + std::floor(playedTo * a.getWidth());
    for (int played = 0; played < 2; ++played) {
        Graphics::ScopedSaveState save(g);
        const auto clip = played ? a.withRight(split) : a.withLeft(split);
        if (clip.getWidth() <= 0.0f) continue;
        g.reduceClipRegion(clip.expanded(0.0f, 2.0f).getSmallestIntegerContainer());
        g.setColour(played ? EzColours::ref.withAlpha(0.55f) : EzColours::ref.withAlpha(0.22f));
        g.fillRectList(overview.peaks);
        g.setColour(played ? EzColours::ref : EzColours::ref.withAlpha(0.45f));
        g.fillRectList(overview.rms);
    }
    g.setColour(Cua::line);
    g.drawHorizontalLine((int) mid, a.getX(), a.getRight());

    // time ticks every 30 s
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    for (double s = 30.0; s < t->audio.seconds(); s += 30.0) {
        const float x = a.getX() + (float) (s / t->audio.seconds()) * a.getWidth();
        g.setColour(Cua::faint);
        g.drawText(fmtTime(s), Rectangle<float>(x - 20.0f, a.getBottom() + 4.0f, 40.0f, 14.0f), Justification::centred);
    }

    if (hoverX >= a.getX() && hoverX <= a.getRight()) {
        g.setColour(Cua::ink.withAlpha(0.25f));
        g.drawVerticalLine((int) hoverX, a.getY(), a.getBottom());
        const double s = (hoverX - a.getX()) / a.getWidth() * t->audio.seconds();
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(11.5f, true));
        g.drawText("cue " + fmtTime(s), Rectangle<float>(hoverX + 6.0f, a.getY() + 4.0f, 70.0f, 14.0f), Justification::centredLeft);
    }
    if (pos >= 0.0f) {
        const float x = a.getX() + playedTo * a.getWidth();
        g.setColour(Cua::purpleLo);
        g.fillRect(x - 1.0f, a.getY() - 3.0f, 2.0f, a.getHeight() + 6.0f);
        Path tri;
        tri.addTriangle(x - 5.0f, a.getY() - 6.0f, x + 5.0f, a.getY() - 6.0f, x, a.getY());
        g.fillPath(tri);
    }
}

void EclipzeView::paintHistory(Graphics& g) {
    const auto a = historyArea();
    if (a.getHeight() < 30.0f) return;
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText("LOUDNESS AS YOU HEAR IT, LAST 30 S (LUFS SHORT-TERM)", Rectangle<float>(a.getX(), a.getY() - 26.0f, 400.0f, 16.0f),
               Justification::centredLeft);
    // legend
    auto legend = Rectangle<float>(a.getRight() - 150.0f, a.getY() - 26.0f, 190.0f, 16.0f);
    for (int k = 0; k < 2; ++k) {
        g.setColour(k == 0 ? EzColours::mix : EzColours::ref);
        g.fillRoundedRectangle(legend.getX(), legend.getCentreY() - 2.0f, 14.0f, 4.0f, 2.0f);
        g.setColour(Cua::dim);
        g.drawText(String(k == 0 ? "mix" : "reference").toUpperCase(), legend.withTrimmedLeft(20.0f), Justification::centredLeft);
        legend.removeFromLeft(k == 0 ? 60.0f : 0.0f);
    }

    constexpr float lo = -36.0f, hi = -3.0f;
    auto y = [&](float v) { return a.getBottom() - (jlimit(lo, hi, v) - lo) / (hi - lo) * a.getHeight(); };
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    for (float v = -33.0f; v <= -6.0f; v += 3.0f) {
        const bool major = std::fmod(-v, 6.0f) < 0.01f;
        const bool labelled = std::fmod(-v - 6.0f, a.getHeight() < 120.0f ? 12.0f : 6.0f) < 0.01f; // fewer labels when short
        g.setColour(major ? Cua::gridMaj : Cua::grid);
        g.drawHorizontalLine((int) y(v), a.getX(), a.getRight());
        if (labelled) {
            g.setColour(Cua::faint);
            g.drawText(String((int) v), Rectangle<float>(a.getRight() + 6.0f, y(v) - 7.0f, 34.0f, 14.0f), Justification::centredLeft);
        }
    }

    for (int k = 0; k < 2; ++k) {
        Path p;
        bool open = false;
        for (int i = 0; i < kHist; ++i) {
            const auto& pt = hist[(size_t) ((histPos + i) % kHist)];
            const float v = k == 0 ? pt.mix : pt.ref;
            const float x = a.getX() + a.getWidth() * (float) i / (float) (kHist - 1);
            if (v < -70.0f) { open = false; continue; }
            if (!open) { p.startNewSubPath(x, y(v)); open = true; }
            else p.lineTo(x, y(v));
        }
        const auto c = k == 0 ? EzColours::mix : EzColours::ref;
        g.setColour(c);
        g.strokePath(p, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour(Cua::faint);
    g.drawText("-30 s", Rectangle<float>(a.getX(), a.getBottom() + 6.0f, 40.0f, 14.0f), Justification::centredLeft);
    g.drawText("now", Rectangle<float>(a.getRight() - 40.0f, a.getBottom() + 6.0f, 40.0f, 14.0f), Justification::centredRight);
}

void EclipzeView::cueAt(float x) {
    const int si = proc.currentSlot();
    if (const auto* t = proc.track(si)) {
        const auto a = overviewArea();
        proc.cueReference(si, jlimit(0.0, 1.0, (double) ((x - a.getX()) / a.getWidth())) * t->audio.seconds());
        repaint();
    }
}

void EclipzeView::mouseDown(const MouseEvent& e) {
    if (!overviewArea().contains(e.position)) return;
    if (proc.track(proc.currentSlot()) == nullptr) { if (onBrowse) onBrowse(); return; }
    cueAt(e.position.x);
}

void EclipzeView::mouseDrag(const MouseEvent& e) {
    if (proc.track(proc.currentSlot()) != nullptr) { hoverX = e.position.x; cueAt(e.position.x); }
}

void EclipzeView::mouseMove(const MouseEvent& e) {
    const bool over = overviewArea().contains(e.position);
    hoverX = over && proc.track(proc.currentSlot()) != nullptr ? e.position.x : -1.0f;
    setMouseCursor(over ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    repaint();
}

void EclipzeView::mouseExit(const MouseEvent&) { hoverX = -1.0f; repaint(); }

// ------------------------------------------------------------------------------------ panel

EclipzePanel::EclipzePanel(EclipzeAudioProcessor& p)
    : proc(p),
      abSwitch(p),
      demaster("de-master", p.apvts, EzIds::demaster, "Takes some of the reference's mastering back out: rebuilds the punch its limiter "
                                                      "flattened and the movement its bus compression evened out. An approximation"),
      amount("amount", p.apvts, EzIds::amount, "How much de-mastering"),
      view(p),
      matchToggle("match", p.apvts, EzIds::match, "On: the louder of mix and reference is turned down so both play at the same "
                                                "loudness. Off: the reference plays at its own released level"),
      bypass("bypass", p.apvts, EzIds::bypass, "Pass your mix through untouched"),
      mono("mono", p.apvts, EzIds::mono, "Check both in mono"),
      trim("ref trim", p.apvts, EzIds::trim, "Nudge the reference after matching, if your ears disagree with the meter", 56) {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);
    for (auto* c : std::initializer_list<Component*> { &abSwitch, &matchToggle, &demaster, &amount, &view, &load, &clear, &bypass, &mono, &trim })
        addAndMakeVisible(c);

    for (int i = 0; i < EclipzeAudioProcessor::kSlots; ++i) {
        auto& b = slotTabs[i];
        b.setButtonText(String(i + 1));
        b.getProperties().set("tab", true);
        b.setColour(TextButton::buttonOnColourId, Cua::purple);
        b.onClick = [this, i] {
            auto* prm = proc.apvts.getParameter(EzIds::slot);
            prm->setValueNotifyingHost(prm->convertTo0to1((float) i));
            updateSlots();
        };
        addAndMakeVisible(b);
    }
    load.setTooltip("Load a reference track into this slot (or drop a file anywhere on the plug-in)");
    load.onClick = [this] { browse(); };
    clear.setTooltip("Empty this slot");
    clear.onClick = [this] { proc.clearReference(proc.currentSlot()); };
    view.onBrowse = [this] { browse(); };

    window.addItemList(p.apvts.getParameter(EzIds::window)->getAllValueStrings(), 1);
    window.setTooltip("How much of the recent past the level match listens to. Longer is steadier, shorter follows sections");
    windowAttachment = std::make_unique<EzAPVTS::ComboBoxAttachment>(p.apvts, EzIds::window, window);
    addAndMakeVisible(window);
    windowLabel.setText("match over", dontSendNotification);
    windowLabel.setFont(ChainedUpLookAndFeel::caption());
    windowLabel.setColour(Label::textColourId, Cua::dim);
    windowLabel.setJustificationType(Justification::centredRight);
    addAndMakeVisible(windowLabel);

    proc.tracksChanged.addChangeListener(this);
    setSize(kWidth, kHeight);
    updateSlots();
    startTimerHz(10);
}

EclipzePanel::~EclipzePanel() {
    proc.tracksChanged.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void EclipzePanel::changeListenerCallback(ChangeBroadcaster*) { updateSlots(); repaint(); }

void EclipzePanel::updateSlots() {
    const int cur = proc.currentSlot();
    for (int i = 0; i < EclipzeAudioProcessor::kSlots; ++i) {
        const auto* t = proc.track(i);
        slotTabs[i].setToggleState(i == cur, dontSendNotification);
        slotTabs[i].getProperties().set("bandOn", t != nullptr);
        slotTabs[i].setTooltip(t != nullptr ? "Reference " + String(i + 1) + ": " + t->name : "Reference " + String(i + 1) + ": empty");
        slotTabs[i].repaint();
    }
    const auto* t = proc.track(cur);
    abSwitch.setRefName(t != nullptr ? t->name : String());
    clear.setEnabled(t != nullptr);
    amount.setEnabled(proc.apvts.getRawParameterValue(EzIds::demaster)->load() > 0.5f);
}

void EclipzePanel::refresh() {
    updateSlots();
    view.tickSpectrum(0.0); // 0: jump straight to the current spectrum
    repaint();
}

void EclipzePanel::timerCallback() {
    // the slot can change from automation too
    const int cur = proc.currentSlot();
    if (!slotTabs[cur].getToggleState()) updateSlots();
    amount.setEnabled(proc.apvts.getRawParameterValue(EzIds::demaster)->load() > 0.5f);
    repaint(268, 16, 168, 28); // status pill
}

// Once per screen refresh (60, 120, 180 Hz...): the play head, the meters and the match box
// move every frame; the loudness history still takes a point every 100 ms of real time.
void EclipzePanel::frame(double now) {
    if (lastHistory <= 0.0 || now - lastHistory > 1.0) lastHistory = now; // first frame, or back from a long pause
    bool pushed = false;
    while (now - lastHistory >= 0.1) {
        view.pushHistory();
        lastHistory += 0.1;
        pushed = true;
    }
    // While the host plays everything moves, so draw every frame. Stopped, only the history
    // scrolls (10 Hz) and readouts change now and then, so skip frames where nothing changed.
    const auto& o = proc.readout;
    const float sig = o.mixShort.load() + 3.1f * o.refShort.load() + 7.3f * o.mixGainDb.load() + 11.7f * o.refGainDb.load()
                      + 13.1f * o.refOverMixDb.load() + 17.9f * o.refPos.load() + (o.matched.load() ? 19.0f : 0.0f) + (o.matchOn.load() ? 23.0f : 0.0f);
    const bool specMoved = view.tickSpectrum(now);
    const bool changed = o.playing.load() || pushed || specMoved || std::abs(sig - lastSignature) > 1e-4f;
    lastSignature = sig;
    if (!changed) return;
    view.repaint();
    repaint(matchArea().expanded(2.0f).getSmallestIntegerContainer());
    repaint(metersArea().expanded(2.0f).getSmallestIntegerContainer());
}

void EclipzePanel::browse() {
    chooser = std::make_unique<FileChooser>("Load a reference track", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg;*.caf");
    const int slot = proc.currentSlot();
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, slot](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f.existsAsFile()) proc.loadReference(slot, f);
    });
}

bool EclipzePanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) return true;
    return false;
}

void EclipzePanel::filesDropped(const StringArray& files, int, int) {
    view.setDragHover(false);
    // several files fill this slot and the empty ones after it
    int slot = proc.currentSlot();
    for (const auto& path : files) {
        if (slot >= EclipzeAudioProcessor::kSlots) break;
        bool audio = false;
        for (const auto& ext : kAudioExts) audio = audio || path.endsWithIgnoreCase(ext);
        if (!audio) continue;
        proc.loadReference(slot, File(path));
        do { ++slot; } while (slot < EclipzeAudioProcessor::kSlots && proc.track(slot) != nullptr);
    }
}

void EclipzePanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "ECLIPZE", "reference A/B checker", 20.0f, 250);
    // maker mark at the bottom of the sidebar
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, 250.0f - 32.0f, 30.0f));

    paintMatch(g, matchArea());
    paintMeters(g, metersArea()); // pinned to the bottom, like the bottom bar

    // status pill
    const auto& o = proc.readout;
    const bool hasRef = proc.track(proc.currentSlot()) != nullptr, playing = o.playing.load(), matched = o.matched.load();
    const bool own = !o.matchOn.load();
    const auto pill = Rectangle<float>(268, 16, 168, 28);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(pill, Cua::kR);
    g.setColour(!hasRef ? Cua::warn : !playing ? Cua::faint : own || matched ? Cua::ok : Cua::warn);
    g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
    g.setColour(Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(12.5f));
    g.drawText(!hasRef ? "no reference" : !playing ? "press play in Live" : own ? "reference at own level" : matched ? "level matched" : "measuring...", pill.withTrimmedLeft(28),
               Justification::centredLeft);

    // card
    g.setColour(Cua::line);
    g.drawRoundedRectangle(view.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);
}

void EclipzePanel::paintMatch(Graphics& g, Rectangle<float> r) {
    const auto& o = proc.readout;
    Cua::paintCard(g, r);
    auto in = r.reduced(14.0f, 8.0f);
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText("LEVEL MATCH", in.removeFromTop(16.0f), Justification::centredLeft);
    const float mg = o.mixGainDb.load(), rg = o.refGainDb.load();
    const bool hasRef = proc.track(proc.currentSlot()) != nullptr;
    if (!o.matchOn.load()) {
        // matching off: say how much louder the reference is than the mix
        const float d = o.refOverMixDb.load();
        const bool known = hasRef && o.matched.load();
        g.setColour(known ? EzColours::ref : Cua::faint);
        g.setFont(Cua::display(27.0f));
        g.drawText(!known ? String("off") : "ref " + fmtDb(d), in.removeFromTop(24.0f), Justification::centredLeft);
        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.drawText(known ? (d >= 0 ? String("louder than your mix, as released") : String("quieter than your mix, as released"))
                         : String("reference plays at its own level"),
                   in, Justification::centredLeft);
        return;
    }
    const bool refSide = std::abs(rg) >= std::abs(mg);
    g.setColour(!hasRef ? Cua::faint : refSide ? EzColours::ref : EzColours::mix);
    g.setFont(Cua::display(27.0f));
    g.drawText(!hasRef ? String("--") : (refSide ? "ref " : "mix ") + fmtDb(refSide ? rg : mg), in.removeFromTop(24.0f), Justification::centredLeft);
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.drawText("mix " + fmtLufs(o.mixLufs.load()) + "   ref " + fmtLufs(o.refLufs.load()) + " LUFS", in, Justification::centredLeft);
}

void EclipzePanel::paintMeters(Graphics& g, Rectangle<float> r) {
    const auto& o = proc.readout;
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText("HEARD LOUDNESS (SHORT-TERM)", r.removeFromTop(18.0f), Justification::centredLeft);
    const float m = o.mixShort.load(), rf = o.refShort.load();
    const float vals[2] = { m > -70.0f ? m + o.mixGainDb.load() : -200.0f,
                            rf > -70.0f && o.refPos.load() >= 0.0f ? rf + o.refGainDb.load() : -200.0f };
    for (int k = 0; k < 2; ++k) {
        r.removeFromTop(8.0f);
        auto row = r.removeFromTop(30.0f);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(12.5f, true));
        g.drawText(k == 0 ? "mix" : "ref", row.removeFromLeft(34.0f), Justification::centredLeft);
        auto num = row.removeFromRight(44.0f);
        g.setFont(ChainedUpLookAndFeel::font(12.5f));
        g.drawText(fmtLufs(vals[k]), num, Justification::centredRight);
        auto bar = row.reduced(4.0f, 9.0f);
        g.setColour(Cua::track);
        g.fillRoundedRectangle(bar, Cua::kR);
        const float frac = jlimit(0.0f, 1.0f, (vals[k] + 40.0f) / 37.0f);
        if (frac > 0.0f) {
            g.setColour(k == 0 ? EzColours::mix : EzColours::ref);
            g.fillRoundedRectangle(bar.withWidth(jmax(bar.getHeight(), bar.getWidth() * frac)), Cua::kR);
        }
    }
}

void EclipzePanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    const int W = getWidth(), H = getHeight();
    abSwitch.setBounds(20, 76, 210, 92);
    matchToggle.setBounds(20 + 210 - 12 - 64, 176 + 7, 64, 24);
    demaster.setBounds(20, 250, 210, 28);
    amount.setBounds(55, 288, 140, 160);

    int x = 448;
    for (auto& b : slotTabs) { b.setBounds(x, 16, 30, 28); x += 36; }
    load.setBounds(x + 4, 16, 76, 28);
    clear.setBounds(load.getRight() + 8, 16, 64, 28);
    window.setBounds(W - 16 - 84, 16, 84, 28);
    windowLabel.setBounds(window.getX() - 94, 16, 90, 28);

    const int by = H - 16 - 30;
    view.setBounds(268, 58, W - 268 - 16, by - 14 - 58);
    bypass.setBounds(268, by, 86, 30);
    mono.setBounds(362, by, 76, 30);
    trim.setBounds(W - 16 - 190, by, 190, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800; // the height follows the design proportions
} // namespace

// Same resizing rules as UMBRA and TRANZIT.
EclipzeEditor::EclipzeEditor(EclipzeAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = EclipzePanel::kWidth, h = EclipzePanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, EclipzePanel::kWidth, EclipzePanel::kHeight); }
    cua::lockAspect(*this, EclipzePanel::kWidth, EclipzePanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void EclipzeEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) EclipzePanel::kWidth, (float) getHeight() / (float) EclipzePanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
