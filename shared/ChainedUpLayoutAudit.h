#pragma once

#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <map>
#include <vector>

// Layout audit for the snapshot tools (CUA_AUDIT=1). Walks the editor's real component tree and
// prints what makes a panel look uneven: knob dials of different sizes, value boxes that don't
// match, rows whose knobs are spaced unevenly, knob groups off-centre in their card, controls of
// odd heights, overlapping siblings and text that doesn't fit. Measurement only; changes nothing.
namespace cua::audit {

struct Knob {
    juce::Slider* s;
    juce::Rectangle<int> bounds, dial, box; // editor coordinates
    juce::Component* card;                  // the nearest ancestor that holds several knobs
};

inline juce::Rectangle<int> inEditor(juce::Component& ed, juce::Component& c, juce::Rectangle<int> local) {
    return ed.getLocalArea(&c, local);
}

inline juce::String nameOf(juce::Component* c) {
    if (c == nullptr) return "?";
    if (auto* k = dynamic_cast<cua::v6::Knob*>(c))
        return "knob at (" + juce::String(k->getX()) + ", " + juce::String(k->getY()) + ")";
    if (auto* b = dynamic_cast<juce::Button*>(c)) if (b->getButtonText().isNotEmpty()) return "button \"" + b->getButtonText() + "\"";
    if (auto* l = dynamic_cast<juce::Label*>(c)) return "label \"" + l->getText() + "\"";
    if (auto* s = dynamic_cast<juce::Slider*>(c)) {
        if (s->getTooltip().isNotEmpty()) return "slider (" + s->getTooltip().upToFirstOccurrenceOf(".", false, false).substring(0, 40) + ")";
        return "slider";
    }
    if (auto* cb = dynamic_cast<juce::ComboBox*>(c)) return "combo \"" + cb->getText() + "\"";
    return c->getName().isNotEmpty() ? c->getName() : juce::String(typeid(*c).name()).fromLastOccurrenceOf("::", false, false);
}

// The caption above a knob: a Label sibling sharing the knob's parent.
inline juce::Label* captionOf(juce::Slider& s) {
    if (auto* p = s.getParentComponent())
        for (auto* c : p->getChildren())
            if (auto* l = dynamic_cast<juce::Label*>(c); l != nullptr && l->isVisible() && l->getBottom() <= s.getY() + 2) return l;
    return nullptr;
}

inline void collect(juce::Component& ed, juce::Component& c, std::vector<Knob>& knobs, std::vector<juce::Component*>& all) {
    for (auto* ch : c.getChildren()) {
        if (!ch->isVisible() || ch->getWidth() <= 0) continue;
        all.push_back(ch);
        if (auto* s = dynamic_cast<juce::Slider*>(ch); s != nullptr && s->isRotary()) {
            const auto l = s->getLookAndFeel().getSliderLayout(*s);
            const int d = juce::jmin(l.sliderBounds.getWidth(), l.sliderBounds.getHeight()) / 2 * 2;
            Knob k { s, inEditor(ed, *s, s->getLocalBounds()), inEditor(ed, *s, l.sliderBounds.withSizeKeepingCentre(d, d)),
                     inEditor(ed, *s, l.textBoxBounds), nullptr };
            knobs.push_back(k);
        }
        collect(ed, *ch, knobs, all);
    }
}

inline void run(juce::Component& ed, const char* plugin) {
    std::vector<Knob> knobs;
    std::vector<juce::Component*> all;
    collect(ed, ed, knobs, all);
    int issues = 0;
    auto issue = [&](const juce::String& s) { ++issues; std::printf("  ! %s\n", s.toRawUTF8()); };
    // V6 knobs paint their own face and text. Their design height includes
    // both rows of text, so test available space in unscaled coordinates.
    int customKnobs = 0;
    for (auto* c : all) if (dynamic_cast<cua::v6::Knob*>(c)) ++customKnobs;
    std::printf("== layout audit: %s (%dx%d), %d knobs (%d V6)\n", plugin, ed.getWidth(), ed.getHeight(), (int) knobs.size() + customKnobs, customKnobs);
    for (auto* c : all)
        if (auto* k = dynamic_cast<cua::v6::Knob*>(c); k && k->getHeight() + 1 < k->preferredHeight())
            issue(nameOf(k) + ": requires " + juce::String(k->preferredHeight(), 0) + "px height");

    // 1. dial and value-box sizes
    std::map<int, int> dials, boxes;
    for (auto& k : knobs) { ++dials[k.dial.getWidth()]; ++boxes[k.box.getWidth()]; }
    juce::String ds, bs;
    for (auto& [d, n] : dials) ds << d << "px x" << n << "  ";
    for (auto& [b, n] : boxes) bs << b << "px x" << n << "  ";
    std::printf("  dial sizes: %s\n  value boxes: %s\n", ds.toRawUTF8(), bs.toRawUTF8());
    for (auto& k : knobs) {
        const bool hero = k.dial.getWidth() >= 100; // the big main knobs carry a standard-size box on purpose
        if (!hero && (k.box.getWidth() < k.dial.getWidth() * 0.8f || k.box.getWidth() > k.dial.getWidth() * 1.6f))
            issue(nameOf(k.s) + ": value box " + juce::String(k.box.getWidth()) + "px vs dial " + juce::String(k.dial.getWidth()) + "px");
        const int gapBelow = k.box.getY() - k.dial.getBottom();
        if (gapBelow > 14) issue(nameOf(k.s) + ": " + juce::String(gapBelow) + "px gap between dial and value box");
        if (auto* cap = captionOf(*k.s)) {
            const auto cr = inEditor(ed, *cap->getParentComponent(), cap->getBounds());
            const int gapAbove = k.dial.getY() - cr.getBottom();
            if (gapAbove > 14) issue(nameOf(k.s) + ": " + juce::String(gapAbove) + "px gap between caption and dial");
            if (std::abs(cr.getCentreX() - k.dial.getCentreX()) > 2) issue(nameOf(k.s) + ": caption off-centre by " + juce::String(cr.getCentreX() - k.dial.getCentreX()) + "px");
        }
    }

    // 2. rows: knobs whose dials share a centre line
    std::vector<std::vector<Knob*>> rows;
    for (auto& k : knobs) {
        bool placed = false;
        for (auto& r : rows)
            if (std::abs(r.front()->dial.getCentreY() - k.dial.getCentreY()) <= 3
                && r.front()->s->getParentComponent()->getParentComponent() == k.s->getParentComponent()->getParentComponent()) {
                r.push_back(&k);
                placed = true;
                break;
            }
        if (!placed) rows.push_back({ &k });
    }
    for (auto& r : rows) {
        std::sort(r.begin(), r.end(), [](Knob* a, Knob* b) { return a->dial.getX() < b->dial.getX(); });
        for (auto* k : r)
            if (k->dial.getWidth() != r.front()->dial.getWidth())
                issue("row at y " + juce::String(r.front()->dial.getCentreY()) + ": dials differ (" + juce::String(r.front()->dial.getWidth()) + " vs "
                      + juce::String(k->dial.getWidth()) + "px)");
        if (r.size() >= 3) {
            const int step = r[1]->dial.getCentreX() - r[0]->dial.getCentreX();
            for (size_t i = 2; i < r.size(); ++i)
                if (std::abs((r[i]->dial.getCentreX() - r[i - 1]->dial.getCentreX()) - step) > 2)
                    issue("row at y " + juce::String(r.front()->dial.getCentreY()) + ": uneven knob spacing");
        }
        // centred in the card (the knob's grandparent: the card that holds the knob components)
        auto* knobComp = r.front()->s->getParentComponent();
        auto* card = knobComp != nullptr ? knobComp->getParentComponent() : nullptr;
        // the editor and its scaled panel are not cards (sidebar knobs would read as off-centre)
        if (card != nullptr && card != &ed && card->getParentComponent() != &ed && r.size() >= 1) {
            const auto cb = inEditor(ed, *card, card->getLocalBounds());
            const int left = r.front()->dial.getX() - cb.getX(), right = cb.getRight() - r.back()->dial.getRight();
            if (std::abs(left - right) > 4)
                issue("row at y " + juce::String(r.front()->dial.getCentreY()) + " in " + nameOf(card) + ": off-centre (" + juce::String(left) + "px left, "
                      + juce::String(right) + "px right)");
            if (r.size() == 2 && r[1]->dial.getX() - r[0]->dial.getRight() > 2 * r[0]->dial.getWidth())
                issue("row at y " + juce::String(r.front()->dial.getCentreY()) + " in " + nameOf(card) + ": two knobs "
                      + juce::String(r[1]->dial.getX() - r[0]->dial.getRight()) + "px apart");
        }
    }

    // 3. control heights and clipped text
    std::map<int, int> heights;
    for (auto* c : all) {
        const bool control = dynamic_cast<juce::Button*>(c) != nullptr || dynamic_cast<juce::ComboBox*>(c) != nullptr;
        if (control && c->getHeight() < 60) ++heights[c->getHeight()];
        // text measured in the font the theme actually draws it with; anything wider gets squashed
        if (auto* b = dynamic_cast<juce::TextButton*>(c); b != nullptr && b->getButtonText().isNotEmpty()) {
            const bool tab = b->getProperties().contains("tab"), caps = !b->getProperties().contains("noCaps");
            const auto f = tab ? Cua::mono(12.0f) : Cua::mono(10.5f).withExtraKerningFactor(caps ? 0.12f : 0.02f);
            const float tw = juce::GlyphArrangement::getStringWidth(f, caps ? b->getButtonText().toUpperCase() : b->getButtonText());
            if (tw > (float) b->getWidth() - 8.0f) issue(nameOf(b) + ": text " + juce::String(tw, 0) + "px in a " + juce::String(b->getWidth()) + "px button (squashed)");
        }
        if (auto* l = dynamic_cast<juce::Label*>(c); l != nullptr && l->getText().isNotEmpty() && !l->isBeingEdited()) {
            const bool value = dynamic_cast<juce::Slider*>(l->getParentComponent()) != nullptr;
            const auto f = value ? Cua::mono(12.0f) : l->getFont();
            const auto text = (!value && Cua::isMonoFace(f)) ? l->getText().toUpperCase() : l->getText();
            const float tw = juce::GlyphArrangement::getStringWidth(f, text);
            const int room = value ? l->getWidth() - 6 : l->getWidth() - l->getBorderSize().getLeftAndRight();
            if (tw > (float) room + 1.0f)
                issue(nameOf(l) + ": text " + juce::String(tw, 0) + "px in " + juce::String(room) + "px (squashed)");
        }
    }
    juce::String hs;
    for (auto& [h, n] : heights) hs << h << "px x" << n << "  ";
    std::printf("  button/combo heights: %s\n", hs.toRawUTF8());

    // 4. overlapping siblings
    for (auto* c : all) {
        auto* p = c->getParentComponent();
        for (auto* o : p->getChildren()) {
            if (o == c || !o->isVisible() || o->getWidth() <= 0 || o < c) continue;
            const auto x = c->getBounds().getIntersection(o->getBounds());
            if (x.getWidth() > 1 && x.getHeight() > 1 && !c->getBounds().contains(o->getBounds()) && !o->getBounds().contains(c->getBounds()))
                issue(nameOf(c) + " overlaps " + nameOf(o) + " by " + juce::String(x.getWidth()) + "x" + juce::String(x.getHeight()));
        }
    }
    std::printf("  %d issue(s)\n", issues);
}

} // namespace cua::audit
