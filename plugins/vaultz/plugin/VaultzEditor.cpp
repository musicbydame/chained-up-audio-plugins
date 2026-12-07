#include "VaultzEditor.h"
#include "ChainedUpWindow.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

using namespace juce;
using namespace vaultz::ui;

namespace {

const String kDot = String::fromUTF8(" \xc2\xb7 ");
const String kChevron = String::fromUTF8(" \xe2\x80\xba ");
const String kStarFilled = String::fromUTF8("\xe2\x98\x85");
const String kStarEmpty = String::fromUTF8("\xe2\x98\x86");

String formatDuration(double sec) {
    if (sec <= 0.0) return "--";
    if (sec < 10.0) return String(sec, 2) + "s";
    if (sec < 60.0) return String(sec, 1) + "s";
    int mins = static_cast<int>(sec) / 60;
    int rem = static_cast<int>(sec) % 60;
    return String(mins) + ":" + String(rem).paddedLeft('0', 2);
}

Colour categoryAccentColour(vaultz::SampleCategory c, const RefreshPalette& pal) {
    switch (c) {
        case vaultz::SampleCategory::Kicks:
        case vaultz::SampleCategory::Sub808:     return pal.acc;
        case vaultz::SampleCategory::Snares:
        case vaultz::SampleCategory::Claps:      return pal.alt;
        case vaultz::SampleCategory::Hats:
        case vaultz::SampleCategory::Tops:
        case vaultz::SampleCategory::Cymbals:    return pal.ref;
        case vaultz::SampleCategory::Bass:
        case vaultz::SampleCategory::FullDrums:  return pal.ok;
        case vaultz::SampleCategory::Vocals:     return pal.accHi;
        case vaultz::SampleCategory::Percussion:
        case vaultz::SampleCategory::Toms:
        case vaultz::SampleCategory::Synths:
        case vaultz::SampleCategory::FxRisers:
        case vaultz::SampleCategory::Instruments:
        case vaultz::SampleCategory::Other:
        case vaultz::SampleCategory::Count:
        default:                                 return pal.steel;
    }
}

} // namespace

// ============================================================================
// Basic Widgets
// ============================================================================

VzKnob::VzKnob(const String& caption, VzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment(state, id, slider) {
    slider.setRotaryParameters(MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setTooltip(tip);
    if (auto* prm = state.getParameter(id))
        slider.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Cua::well);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setJustificationType(Justification::centred);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setBorderSize({});
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void VzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(16));
    slider.setBounds(r);
}

VzField::VzField(const String& caption, VzAPVTS& state, const char* id, const String& tip, int captionWidth)
    : captionW(captionWidth), slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    if (auto* prm = state.getParameter(id))
        slider.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredLeft);
    label.setBorderSize({});
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void VzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

VzToggle::VzToggle(const String& text, VzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

VzSegmentedTabs::VzSegmentedTabs(VzAPVTS& state, const char* id, const StringArray& labels, const String& tip)
    : attachment(*state.getParameter(id), [this](float v) {
          const int sel = roundToInt(v);
          for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == sel, dontSendNotification);
      }, nullptr) {
    for (int i = 0; i < labels.size(); ++i) {
        auto* b = tabs.add(new TextButton(labels[i]));
        b->getProperties().set("seg", true);
        b->setTooltip(tip);
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture(static_cast<float>(i)); };
        addAndMakeVisible(b);
    }
    attachment.sendInitialUpdate();
}

void VzSegmentedTabs::paint(Graphics& g) {
    const auto pal = palette();
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(pal.well);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(pal.edge);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
}

void VzSegmentedTabs::resized() {
    auto inner = getLocalBounds().reduced(2);
    const int n = tabs.size();
    const int gap = 2;
    const int w = (inner.getWidth() - gap * (n - 1)) / jmax(1, n);
    for (int i = 0; i < n; ++i) {
        const int x = inner.getX() + i * (w + gap);
        const int bw = (i == n - 1) ? (inner.getRight() - x) : w;
        tabs[i]->setBounds(x, inner.getY(), bw, inner.getHeight());
    }
}

// ============================================================================
// SourcesListComponent
// ============================================================================

void SourcesListComponent::setSources(std::vector<vaultz::SourceFolder> srcs, const std::vector<int>& counts) {
    sources_ = std::move(srcs);
    counts_ = counts;
    repaint();
}

Rectangle<float> SourcesListComponent::rowRect(int i) const {
    return { 4.0f, 4.0f + static_cast<float>(i) * 24.0f, static_cast<float>(getWidth()) - 8.0f, 22.0f };
}

Rectangle<float> SourcesListComponent::removeRect(int i) const {
    auto rr = rowRect(i);
    return { rr.getRight() - 20.0f, rr.getY() + 2.0f, 18.0f, 18.0f };
}

void SourcesListComponent::paint(Graphics& g) {
    const auto pal = palette();
    paintOpticalWell(g, getLocalBounds().toFloat(), false);

    if (sources_.empty()) {
        g.setColour(pal.dim);
        g.setFont(ChainedUpLookAndFeel::font(11.0f));
        g.drawFittedText("Click + ADD, SPLICE, or iCLOUD\nto link your sample folders",
                         getLocalBounds().reduced(8), Justification::centred, 2, 0.9f);
        return;
    }

    const int maxRows = jmin(static_cast<int>(sources_.size()), (getHeight() - 6) / 24);
    for (int i = 0; i < maxRows; ++i) {
        const auto rr = rowRect(i);
        const bool hot = hoverRow_ == i;
        if (hot) {
            g.setColour(Colours::white.withAlpha(0.055f));
            g.fillRoundedRectangle(rr, 4.0f);
        }

        const auto dot = Rectangle<float>(0.0f, 0.0f, 5.0f, 5.0f).withCentre({ rr.getX() + 9.0f, rr.getCentreY() });
        g.setColour(sources_[static_cast<std::size_t>(i)].enabled ? pal.ok : pal.dim);
        g.fillEllipse(dot);

        const int cnt = (i < static_cast<int>(counts_.size())) ? counts_[static_cast<std::size_t>(i)] : 0;
        const String lbl = String(sources_[static_cast<std::size_t>(i)].label);
        const String cntStr = cnt > 0 ? String(cnt) : String("0");

        g.setColour(pal.bone);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.drawFittedText(lbl, rr.withTrimmedLeft(18.0f).withTrimmedRight(56.0f).toNearestInt(),
                         Justification::centredLeft, 1, 0.8f);

        g.setColour(cnt > 0 ? pal.steel : pal.dim);
        g.setFont(Cua::mono(10.0f));
        g.drawText(cntStr, rr.withTrimmedRight(23.0f).withWidth(32.0f).withRightX(rr.getRight() - 23.0f),
                   Justification::centredRight, false);

        const auto xr = removeRect(i);
        g.setColour(hoverRemove_ == i ? pal.alt : pal.dim);
        g.drawLine(xr.getX() + 5.0f, xr.getY() + 5.0f, xr.getRight() - 5.0f, xr.getBottom() - 5.0f, 1.3f);
        g.drawLine(xr.getRight() - 5.0f, xr.getY() + 5.0f, xr.getX() + 5.0f, xr.getBottom() - 5.0f, 1.3f);
    }
}

void SourcesListComponent::mouseMove(const MouseEvent& e) {
    int hr = -1, hx = -1;
    const int maxRows = jmin(static_cast<int>(sources_.size()), (getHeight() - 6) / 24);
    for (int i = 0; i < maxRows; ++i) {
        if (rowRect(i).contains(e.position)) {
            hr = i;
            if (removeRect(i).contains(e.position)) hx = i;
            break;
        }
    }
    if (hr != hoverRow_ || hx != hoverRemove_) {
        hoverRow_ = hr;
        hoverRemove_ = hx;
        setMouseCursor(hx >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        repaint();
    }
}

void SourcesListComponent::mouseExit(const MouseEvent&) {
    hoverRow_ = -1;
    hoverRemove_ = -1;
    repaint();
}

void SourcesListComponent::mouseUp(const MouseEvent& e) {
    if (sources_.empty()) {
        if (onAddRequested) onAddRequested();
        return;
    }
    const int maxRows = jmin(static_cast<int>(sources_.size()), (getHeight() - 6) / 24);
    for (int i = 0; i < maxRows; ++i) {
        if (removeRect(i).contains(e.position)) {
            if (onRemove) onRemove(static_cast<std::size_t>(i));
            return;
        }
    }
}

// ============================================================================
// FacetListComponent
// ============================================================================

FacetListComponent::FacetListComponent(const String& headerTitle, bool showDetailPill)
    : title_(headerTitle), showDetail_(showDetailPill) {
    list_.setModel(this);
    list_.setRowHeight(22);
    list_.setColour(ListBox::backgroundColourId, Colours::transparentBlack);
    list_.setColour(ListBox::outlineColourId, Colours::transparentBlack);
    list_.getViewport()->setScrollBarsShown(true, false);
    addAndMakeVisible(list_);
}

void FacetListComponent::setItems(std::vector<vaultz::FacetItem> items, const String& selectedName, int selectedEnumId) {
    items_ = std::move(items);
    selectedName_ = selectedName;
    selectedEnum_ = selectedEnumId;
    list_.updateContent();
    repaint();
}

void FacetListComponent::paint(Graphics& g) {
    const auto pal = palette();
    const auto hdr = getLocalBounds().toFloat().removeFromTop(24.0f);
    g.setColour(Colours::white.withAlpha(0.032f));
    g.fillRect(hdr);
    g.setColour(pal.edge);
    g.fillRect(hdr.withTop(hdr.getBottom() - 1.0f));

    g.setColour(pal.dim);
    g.setFont(Cua::mono(9.5f).withExtraKerningFactor(0.14f));
    g.drawText(title_.toUpperCase(), hdr.withTrimmedLeft(10.0f).withTrimmedRight(8.0f), Justification::centredLeft, false);
}

void FacetListComponent::resized() {
    auto r = getLocalBounds();
    r.removeFromTop(25);
    list_.setBounds(r.reduced(2, 2));
}

void FacetListComponent::paintListBoxItem(int rowNumber, Graphics& g, int width, int height, bool) {
    if (!isPositiveAndBelow(rowNumber, static_cast<int>(items_.size()))) return;
    const auto& item = items_[static_cast<std::size_t>(rowNumber)];
    const auto pal = palette();
    const auto r = Rectangle<float>(1.0f, 1.0f, static_cast<float>(width) - 2.0f, static_cast<float>(height) - 2.0f);

    bool isSel = false;
    if (selectedEnum_ >= -1 && item.enumId >= -1 && (title_ == "LOOPS / ONE-SHOTS" || title_ == "TYPE")) {
        isSel = (item.enumId == selectedEnum_);
    } else {
        isSel = (rowNumber == 0 && selectedName_.isEmpty()) || (selectedName_ == String(item.name));
    }

    if (isSel) {
        g.setColour(pal.acc.withAlpha(0.16f));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(pal.acc);
        g.fillRoundedRectangle(r.getX(), r.getY() + 2.0f, 2.5f, r.getHeight() - 4.0f, 1.0f);
    }

    const float countW = 34.0f;
    float rightReserve = countW + 4.0f;

    if (showDetail_ && !item.detail.empty()) {
        const String det(item.detail);
        const auto pf = Cua::mono(8.5f);
        const float pw = jmin(86.0f, GlyphArrangement::getStringWidth(pf, det) + 10.0f);
        const auto pill = Rectangle<float>(r.getRight() - countW - pw - 4.0f, r.getY() + 3.0f, pw, r.getHeight() - 6.0f);
        g.setColour(pal.panelHi);
        g.fillRoundedRectangle(pill, 3.0f);
        g.setColour(pal.edge);
        g.drawRoundedRectangle(pill, 3.0f, 0.8f);
        g.setColour(pal.steel);
        g.setFont(pf);
        g.drawFittedText(det, pill.reduced(3, 0).toNearestInt(), Justification::centred, 1, 0.75f);
        rightReserve += pw + 8.0f;
    }

    g.setColour(isSel ? pal.bone : (rowNumber == 0 ? pal.steel : pal.bone.withAlpha(0.86f)));
    g.setFont(ChainedUpLookAndFeel::font(11.5f, isSel));
    g.drawFittedText(String(item.name), r.withTrimmedLeft(8.0f).withTrimmedRight(rightReserve).toNearestInt(),
                     Justification::centredLeft, 1, 0.8f);

    g.setColour(isSel ? pal.accHi : pal.dim);
    g.setFont(Cua::mono(10.0f));
    g.drawText(String(item.count), r.withTrimmedRight(6.0f).withWidth(countW).withRightX(r.getRight() - 6.0f),
               Justification::centredRight, false);
}

void FacetListComponent::listBoxItemClicked(int row, const MouseEvent&) {
    if (!isPositiveAndBelow(row, static_cast<int>(items_.size()))) return;
    if (onSelect) onSelect(row, items_[static_cast<std::size_t>(row)]);
}

// ============================================================================
// SampleTableComponent
// ============================================================================

SampleTableComponent::RowComp::RowComp(SampleTableComponent& owner) : owner_(owner) {}

void SampleTableComponent::RowComp::update(int row, const vaultz::SampleRecord& rec, bool selected) {
    row_ = row;
    rec_ = rec;
    selected_ = selected;
    setMouseCursor(rec_.cloudOnly ? MouseCursor::NormalCursor : MouseCursor::PointingHandCursor);
    repaint();
}

void SampleTableComponent::RowComp::paint(Graphics& g) {
    const auto pal = palette();
    const auto r = getLocalBounds().toFloat();

    if (selected_) {
        g.setColour(pal.acc.withAlpha(0.18f));
        g.fillRect(r);
        g.setColour(pal.acc);
        g.fillRect(0.0f, 1.0f, 3.0f, r.getHeight() - 2.0f);
    } else if (hover_) {
        g.setColour(Colours::white.withAlpha(0.045f));
        g.fillRect(r);
    } else if ((row_ & 1) == 1) {
        g.setColour(Colours::white.withAlpha(0.015f));
        g.fillRect(r);
    }

    g.setColour(pal.edge.withAlpha(0.55f));
    g.fillRect(0.0f, r.getBottom() - 1.0f, r.getWidth(), 1.0f);

    // Columns (total width ~866px inside scrollbar margin):
    // 0..28: Fav star | 28..300: Sample Name | 300..520: Author · Pack | 520..592: Form |
    // 592..694: Type | 694..748: BPM | 748..796: Key | 796..850: Len | 850..W: Drag grip
    const float h = r.getHeight();
    const float w = r.getWidth();

    // Star
    g.setColour(rec_.favorite ? pal.ref : (hover_ ? pal.steel : pal.dim.withAlpha(0.55f)));
    g.setFont(Font(FontOptions(12.5f)));
    g.drawText(rec_.favorite ? kStarFilled : kStarEmpty, Rectangle<float>(4.0f, 0.0f, 22.0f, h), Justification::centred, false);

    // Name (+ iCloud badge if cloudOnly)
    const float nameW = rec_.cloudOnly ? 206.0f : 264.0f;
    g.setColour(selected_ ? pal.bone : pal.bone.withAlpha(rec_.cloudOnly ? 0.56f : 0.90f));
    g.setFont(ChainedUpLookAndFeel::font(11.8f, selected_));
    g.drawFittedText(String(rec_.displayName), Rectangle<int>(28, 0, roundToInt(nameW), roundToInt(h)),
                     Justification::centredLeft, 1, 0.8f);
    if (rec_.cloudOnly) {
        const Rectangle<float> cb(238.0f, 4.0f, 52.0f, h - 8.0f);
        g.setColour(pal.warn.withAlpha(0.16f));
        g.fillRoundedRectangle(cb, 3.0f);
        g.setColour(pal.warn);
        g.setFont(Cua::mono(8.5f));
        g.drawText("iCLOUD", cb, Justification::centred, false);
    }

    // Author · Pack
    const String ap = String(rec_.author) + kDot + String(rec_.packName);
    g.setColour(selected_ ? pal.steel : pal.dim);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.drawFittedText(ap, Rectangle<int>(300, 0, 212, roundToInt(h)), Justification::centredLeft, 1, 0.8f);

    // Form badge (LOOP / 1-SHOT)
    const bool isLoop = rec_.form == vaultz::SampleForm::Loop;
    const Rectangle<float> fb(522.0f, 4.0f, 60.0f, h - 8.0f);
    g.setColour((isLoop ? pal.acc : pal.steel).withAlpha(isLoop ? 0.16f : 0.08f));
    g.fillRoundedRectangle(fb, 3.5f);
    g.setColour((isLoop ? pal.accHi : pal.steel));
    g.setFont(Cua::mono(9.0f));
    g.drawText(vaultz::formShortName(rec_.form), fb, Justification::centred, false);

    // Type pill
    const Colour catCol = categoryAccentColour(rec_.category, pal);
    const Rectangle<float> tb(594.0f, 4.0f, 94.0f, h - 8.0f);
    g.setColour(catCol.withAlpha(0.12f));
    g.fillRoundedRectangle(tb, 3.5f);
    g.setColour(catCol);
    g.setFont(ChainedUpLookAndFeel::font(10.5f, true));
    g.drawFittedText(String(vaultz::categoryName(rec_.category)), tb.reduced(4.0f, 0.0f).toNearestInt(),
                     Justification::centred, 1, 0.8f);

    // BPM
    g.setColour(rec_.bpm > 0.0 ? pal.bone.withAlpha(0.85f) : pal.dim);
    g.setFont(Cua::mono(10.5f));
    g.drawText(rec_.bpm > 0.0 ? String(roundToInt(rec_.bpm)) : "--",
               Rectangle<float>(694.0f, 0.0f, 48.0f, h), Justification::centred, false);

    // Key
    g.setColour(rec_.musicalKey.empty() ? pal.dim : pal.accHi);
    g.drawText(rec_.musicalKey.empty() ? "--" : String(rec_.musicalKey),
               Rectangle<float>(746.0f, 0.0f, 44.0f, h), Justification::centred, false);

    // Length
    g.setColour(pal.dim);
    g.drawText(formatDuration(rec_.durationSec),
               Rectangle<float>(792.0f, 0.0f, 52.0f, h), Justification::centredRight, false);

    // Drag grip dots on right
    if (!rec_.cloudOnly && w > 856.0f) {
        g.setColour(hover_ || selected_ ? pal.acc : pal.dim.withAlpha(0.45f));
        const float gx = w - 16.0f, gy = h * 0.5f - 4.0f;
        for (int ry = 0; ry < 3; ++ry)
            for (int cx = 0; cx < 2; ++cx)
                g.fillEllipse(gx + static_cast<float>(cx) * 3.5f, gy + static_cast<float>(ry) * 3.5f, 1.8f, 1.8f);
    }
}

void SampleTableComponent::RowComp::mouseMove(const MouseEvent&) {
    if (!hover_) { hover_ = true; repaint(); }
}

void SampleTableComponent::RowComp::mouseExit(const MouseEvent&) {
    if (hover_) { hover_ = false; repaint(); }
}

void SampleTableComponent::RowComp::mouseDown(const MouseEvent& e) {
    dragging_ = false;
    if (e.mods.isPopupMenu()) {
        if (owner_.onSelectRow) owner_.onSelectRow(rec_);
        owner_.showContextMenu(rec_);
        return;
    }
    if (e.x < 28) {
        if (owner_.onToggleFavorite) owner_.onToggleFavorite(rec_);
        return;
    }
    if (owner_.onSelectRow) owner_.onSelectRow(rec_);
}

void SampleTableComponent::RowComp::mouseDrag(const MouseEvent& e) {
    if (dragging_ || rec_.cloudOnly || e.getDistanceFromDragStart() < 6) return;
    const File f(rec_.filePath);
    if (!f.existsAsFile()) return;
    dragging_ = true;
    DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
    dragging_ = false;
}

void SampleTableComponent::RowComp::mouseDoubleClick(const MouseEvent& e) {
    if (e.x >= 28 && owner_.onDoubleClickRow) owner_.onDoubleClickRow(rec_);
}

SampleTableComponent::SampleTableComponent(VaultzAudioProcessor& proc) : proc_(proc) {
    list_.setModel(this);
    list_.setRowHeight(26);
    list_.setColour(ListBox::backgroundColourId, Colours::transparentBlack);
    list_.setColour(ListBox::outlineColourId, Colours::transparentBlack);
    list_.getViewport()->setScrollBarsShown(true, false);
    addAndMakeVisible(list_);
}

void SampleTableComponent::setRows(std::vector<vaultz::SampleRecord> rows, const std::string& selectedId) {
    rows_ = std::move(rows);
    selectedId_ = selectedId;
    list_.updateContent();
    repaint();
}

void SampleTableComponent::setSelectedId(const std::string& id) {
    selectedId_ = id;
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        if (rows_[static_cast<std::size_t>(i)].id == id) {
            list_.scrollToEnsureRowIsOnscreen(i);
            break;
        }
    }
    list_.updateContent();
    repaint();
}

void SampleTableComponent::selectRelative(int delta, bool /*triggerPlay*/) {
    if (rows_.empty()) return;
    int cur = -1;
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        if (rows_[static_cast<std::size_t>(i)].id == selectedId_) { cur = i; break; }
    }
    int next = (cur < 0) ? 0 : jlimit(0, static_cast<int>(rows_.size()) - 1, cur + delta);
    const auto& rec = rows_[static_cast<std::size_t>(next)];
    selectedId_ = rec.id;
    list_.scrollToEnsureRowIsOnscreen(next);
    list_.updateContent();
    if (onSelectRow) onSelectRow(rec);
}

void SampleTableComponent::paint(Graphics& g) {
    const auto pal = palette();
    paintOpticalWell(g, getLocalBounds().toFloat(), false);

    const auto hdr = getLocalBounds().toFloat().removeFromTop(26.0f);
    g.setColour(Colours::white.withAlpha(0.036f));
    g.fillRect(hdr);
    g.setColour(pal.edge);
    g.fillRect(hdr.withTop(hdr.getBottom() - 1.0f));

    g.setColour(pal.dim);
    g.setFont(Cua::mono(9.5f).withExtraKerningFactor(0.12f));
    g.drawText(kStarEmpty, Rectangle<float>(6.0f, 0.0f, 22.0f, 26.0f), Justification::centred, false);
    g.drawText("SAMPLE", Rectangle<float>(30.0f, 0.0f, 260.0f, 26.0f), Justification::centredLeft, false);
    g.drawText("AUTHOR / PACK", Rectangle<float>(302.0f, 0.0f, 210.0f, 26.0f), Justification::centredLeft, false);
    g.drawText("FOLDER", Rectangle<float>(524.0f, 0.0f, 60.0f, 26.0f), Justification::centred, false);
    g.drawText("TYPE", Rectangle<float>(596.0f, 0.0f, 94.0f, 26.0f), Justification::centred, false);
    g.drawText("BPM", Rectangle<float>(696.0f, 0.0f, 48.0f, 26.0f), Justification::centred, false);
    g.drawText("KEY", Rectangle<float>(748.0f, 0.0f, 44.0f, 26.0f), Justification::centred, false);
    g.drawText("LEN", Rectangle<float>(794.0f, 0.0f, 52.0f, 26.0f), Justification::centredRight, false);

    if (rows_.empty()) {
        g.setColour(pal.dim);
        g.setFont(ChainedUpLookAndFeel::font(13.0f));
        g.drawFittedText("No matching samples. Add Splice or iCloud Drive folders and click SCAN LIBRARY.",
                         getLocalBounds().withTrimmedTop(26).reduced(24), Justification::centred, 2, 0.9f);
    }
}

void SampleTableComponent::resized() {
    auto r = getLocalBounds();
    r.removeFromTop(26);
    list_.setBounds(r.reduced(2, 2));
}

Component* SampleTableComponent::refreshComponentForRow(int rowNumber, bool, Component* existing) {
    auto* rc = dynamic_cast<RowComp*>(existing);
    if (!isPositiveAndBelow(rowNumber, static_cast<int>(rows_.size()))) {
        delete rc;
        return nullptr;
    }
    if (rc == nullptr) rc = new RowComp(*this);
    const auto& rec = rows_[static_cast<std::size_t>(rowNumber)];
    rc->update(rowNumber, rec, rec.id == selectedId_);
    return rc;
}

void SampleTableComponent::showContextMenu(const vaultz::SampleRecord& rec) {
    PopupMenu m;
    m.addItem(1, proc_.isPreviewPlaying() ? "Stop Preview" : "Play Preview");
    m.addItem(2, rec.favorite ? "Remove Favorite" : "Add to Favorites");
    m.addSeparator();
    m.addItem(3, "Edit Tags (Author / Pack / Type)...");
    m.addItem(4, "Reveal in Finder");
    m.addItem(5, "Export Organized Pack...");
    m.showMenuAsync(PopupMenu::Options(), [this, rec](int res) {
        if (res == 1 && onDoubleClickRow) onDoubleClickRow(rec);
        else if (res == 2 && onToggleFavorite) onToggleFavorite(rec);
        else if (res == 3 && onEditTags) onEditTags(rec);
        else if (res == 4 && onRevealInFinder) onRevealInFinder(rec);
        else if (res == 5 && onExportPack) onExportPack(rec);
    });
}

// ============================================================================
// WaveformWellComponent & SampleDragHandle
// ============================================================================

WaveformWellComponent::WaveformWellComponent(VaultzAudioProcessor& proc) : proc_(proc) {}

Rectangle<float> WaveformWellComponent::waveRect() const {
    return { 12.0f, 40.0f, static_cast<float>(getWidth()) - 24.0f, jmax(20.0f, static_cast<float>(getHeight()) - 50.0f) };
}

void WaveformWellComponent::tick() {
    const auto w = proc_.waveformSnapshot();
    const std::string id = proc_.selectedSampleId();
    const float ph = proc_.uiState().playheadNorm.load(std::memory_order_relaxed);
    const bool pl = proc_.uiState().playing.load(std::memory_order_relaxed);
    if (w.serial != lastSerial_ || id != lastSampleId_ || pl != lastPlaying_ || (pl && std::abs(ph - lastPlayhead_) > 0.002f)) {
        lastSerial_ = w.serial;
        lastSampleId_ = id;
        lastPlayhead_ = ph;
        lastPlaying_ = pl;
        repaint();
    }
}

void WaveformWellComponent::paint(Graphics& g) {
    const auto pal = palette();
    const auto bounds = getLocalBounds().toFloat();
    paintOpticalWell(g, bounds, true);

    if (dropHover_) {
        g.setColour(pal.acc.withAlpha(0.16f));
        g.fillRoundedRectangle(bounds.reduced(2.0f), 6.0f);
        g.setColour(pal.acc);
        g.drawRoundedRectangle(bounds.reduced(2.0f), 6.0f, 1.5f);
    }

    vaultz::SampleRecord rec;
    const bool hasSel = proc_.selectedSampleRecord(rec);
    const auto wave = proc_.waveformSnapshot();
    const String statusMsg = proc_.auditionStatus();

    const float ph = proc_.uiState().playheadNorm.load(std::memory_order_relaxed);
    const bool playing = proc_.uiState().playing.load(std::memory_order_relaxed);

    if (!wave.waveHi.empty()) {
        paintStudioWaveform(g, waveRect(), wave.waveLo, wave.waveHi, wave.waveRms, ph, playing);
    } else {
        g.setColour(pal.dim);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        const String emptyTxt = statusMsg.isNotEmpty()
            ? statusMsg
            : (hasSel ? String("Loading sample waveform...") : (String("Select a sample to preview waveform") + kDot + "Drop folders anywhere to scan"));
        g.drawFittedText(emptyTxt, waveRect().toNearestInt(), Justification::centred, 2, 0.9f);
    }

    // Top HUD Pills inside optical well
    if (hasSel) {
        const String leftText = String(rec.displayName) + kDot + String(rec.author) + kDot + String(rec.packName);
        const auto leftPill = Rectangle<float>(12.0f, 9.0f, jmin(370.0f, bounds.getWidth() - 230.0f), 24.0f);
        paintStatusPill(g, leftPill, rec.cloudOnly ? pal.warn : (playing ? pal.ok : pal.acc), leftText);

        String meta;
        if (rec.bpm > 0.0) meta += String(roundToInt(rec.bpm)) + " BPM";
        if (!rec.musicalKey.empty()) {
            if (meta.isNotEmpty()) meta += kDot;
            meta += String(rec.musicalKey);
        }
        if (rec.durationSec > 0.0) {
            if (meta.isNotEmpty()) meta += kDot;
            meta += formatDuration(rec.durationSec);
        }
        if (rec.sampleRate > 0) {
            if (meta.isNotEmpty()) meta += kDot;
            meta += String(rec.sampleRate / 1000.0, 1) + "kHz";
        }
        if (meta.isEmpty()) meta = String(vaultz::formName(rec.form));

        const float rw = jlimit(140.0f, 224.0f, GlyphArrangement::getStringWidth(ChainedUpLookAndFeel::font(11.5f), meta) + 34.0f);
        const auto rightPill = Rectangle<float>(bounds.getRight() - rw - 12.0f, 9.0f, rw, 24.0f);
        paintStatusPill(g, rightPill, pal.ref, meta);
    }
}

void WaveformWellComponent::mouseDown(const MouseEvent& e) {
    const auto wr = waveRect();
    if (!wr.contains(e.position)) return;
    const double norm = jlimit(0.0, 0.999, static_cast<double>(e.position.x - wr.getX()) / jmax(1.0f, wr.getWidth()));
    proc_.seekNormalized(norm);
}

void WaveformWellComponent::mouseDrag(const MouseEvent& e) {
    const auto wr = waveRect();
    if (e.position.y < wr.getY() - 10.0f) return;
    const double norm = jlimit(0.0, 0.999, static_cast<double>(e.position.x - wr.getX()) / jmax(1.0f, wr.getWidth()));
    proc_.seekNormalized(norm);
}

void SampleDragHandle::paint(Graphics& g) {
    const auto pal = palette();
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    vaultz::SampleRecord rec;
    const bool hasSel = proc_.selectedSampleRecord(rec) && !rec.cloudOnly;

    g.setColour(dragging_ ? pal.accLo : pal.well);
    g.fillRoundedRectangle(r, 7.0f);

    // Subtle dashed outline matching .btn dashed drag target
    const float dashes[2] = { 4.0f, 3.0f };
    Path border;
    border.addRoundedRectangle(r, 7.0f);
    PathStrokeType pst(1.1f);
    Path dashed;
    pst.createDashedStroke(dashed, border, dashes, 2);
    g.setColour(hasSel ? (dragging_ ? pal.accHi : pal.edgeAccent) : pal.edge);
    g.fillPath(dashed);

    g.setColour(hasSel ? pal.acc : pal.dim);
    const float gx = 16.0f, gy = r.getCentreY() - 5.0f;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(gx + static_cast<float>(col) * 4.5f, gy + static_cast<float>(row) * 4.5f, 2.3f, 2.3f);

    g.setColour(hasSel ? pal.bone : pal.dim);
    g.setFont(ChainedUpLookAndFeel::font(12.0f));
    const String txt = !hasSel ? (rec.cloudOnly ? "download from iCloud first" : "select a sample to drag")
                               : "drag sample into DAW";
    g.drawText(txt, r.withTrimmedLeft(28.0f).withTrimmedRight(10.0f), Justification::centred, true);
}

void SampleDragHandle::mouseDrag(const MouseEvent& e) {
    if (dragging_ || e.getDistanceFromDragStart() < 5) return;
    vaultz::SampleRecord rec;
    if (!proc_.selectedSampleRecord(rec) || rec.cloudOnly) return;
    const File f(rec.filePath);
    if (!f.existsAsFile()) return;
    dragging_ = true;
    repaint();
    DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
    dragging_ = false;
    repaint();
}

// ============================================================================
// EditTagsOverlay
// ============================================================================

EditTagsOverlay::EditTagsOverlay() {
    setWantsKeyboardFocus(true);

    auto setupLbl = [this](Label& l, const String& t) {
        l.setText(t, dontSendNotification);
        l.setFont(ChainedUpLookAndFeel::caption());
        l.setColour(Label::textColourId, Cua::dim);
        l.setJustificationType(Justification::centredLeft);
        l.setBorderSize({});
        addAndMakeVisible(l);
    };

    setupLbl(authorLbl_, "AUTHOR");
    setupLbl(packLbl_, "PACK");
    setupLbl(packTypeLbl_, "PACK TYPE");
    setupLbl(formLbl_, "FOLDER");
    setupLbl(catLbl_, "SAMPLE TYPE");
    setupLbl(bpmLbl_, "BPM");
    setupLbl(keyLbl_, "KEY");

    for (auto* ed : { &authorEdit_, &packEdit_, &bpmEdit_, &keyEdit_ }) {
        ed->setFont(ChainedUpLookAndFeel::font(12.5f));
        ed->setJustification(Justification::centredLeft);
        addAndMakeVisible(ed);
    }

    int ptIdx = 1;
    for (const auto& pt : vaultz::allPackTypesList())
        packTypeBox_.addItem(String(pt), ptIdx++);
    addAndMakeVisible(packTypeBox_);

    formBox_.addItem("One-Shots", 1);
    formBox_.addItem("Loops", 2);
    addAndMakeVisible(formBox_);

    for (int i = 0; i < static_cast<int>(vaultz::SampleCategory::Count); ++i)
        catBox_.addItem(String(vaultz::categoryName(static_cast<vaultz::SampleCategory>(i))), i + 1);
    addAndMakeVisible(catBox_);

    saveSampleBtn_.setToggleState(true, dontSendNotification);
    saveSampleBtn_.onClick = [this] {
        vaultz::SampleOverride ov;
        ov.hasAuthor = true;
        ov.author = authorEdit_.getText().trim().toStdString();
        ov.hasPackName = true;
        ov.packName = packEdit_.getText().trim().toStdString();
        ov.hasPackType = true;
        ov.packType = packTypeBox_.getText().toStdString();
        ov.hasForm = true;
        ov.form = (formBox_.getSelectedId() == 2) ? vaultz::SampleForm::Loop : vaultz::SampleForm::OneShot;
        ov.hasCategory = true;
        ov.category = static_cast<vaultz::SampleCategory>(jmax(0, catBox_.getSelectedId() - 1));
        ov.hasBpm = true;
        ov.bpm = bpmEdit_.getText().getDoubleValue();
        ov.hasMusicalKey = true;
        ov.musicalKey = keyEdit_.getText().trim().toStdString();
        if (onSaveSample) onSaveSample(target_.id, ov);
        if (onClose) onClose();
    };
    applyPackBtn_.onClick = [this] {
        if (onApplyToPack) {
            onApplyToPack(target_.author, target_.packName,
                          authorEdit_.getText().trim().toStdString(),
                          packEdit_.getText().trim().toStdString(),
                          packTypeBox_.getText().toStdString());
        }
        if (onClose) onClose();
    };
    cancelBtn_.onClick = [this] { if (onClose) onClose(); };

    addAndMakeVisible(saveSampleBtn_);
    addAndMakeVisible(applyPackBtn_);
    addAndMakeVisible(cancelBtn_);
}

Rectangle<int> EditTagsOverlay::dialogRect() const {
    return Rectangle<int>(0, 0, 500, 344).withCentre(getLocalBounds().getCentre());
}

void EditTagsOverlay::openFor(const vaultz::SampleRecord& rec) {
    target_ = rec;
    authorEdit_.setText(String(rec.author), dontSendNotification);
    packEdit_.setText(String(rec.packName), dontSendNotification);

    int ptFound = 0;
    for (int i = 0; i < packTypeBox_.getNumItems(); ++i) {
        if (packTypeBox_.getItemText(i) == String(rec.packType)) { ptFound = i + 1; break; }
    }
    if (ptFound == 0) {
        packTypeBox_.addItem(String(rec.packType), packTypeBox_.getNumItems() + 1);
        ptFound = packTypeBox_.getNumItems();
    }
    packTypeBox_.setSelectedId(ptFound, dontSendNotification);
    formBox_.setSelectedId(rec.form == vaultz::SampleForm::Loop ? 2 : 1, dontSendNotification);
    catBox_.setSelectedId(static_cast<int>(rec.category) + 1, dontSendNotification);
    bpmEdit_.setText(rec.bpm > 0.0 ? String(rec.bpm, 1) : "", dontSendNotification);
    keyEdit_.setText(String(rec.musicalKey), dontSendNotification);

    setVisible(true);
    toFront(true);
    grabKeyboardFocus();
    repaint();
}

void EditTagsOverlay::paint(Graphics& g) {
    const auto pal = palette();
    g.setColour(Colours::black.withAlpha(0.62f));
    g.fillRect(getLocalBounds());

    const auto d = dialogRect().toFloat();
    paintGlassCard(g, d, true);
    g.setColour(pal.panel2.withAlpha(0.92f));
    g.fillRoundedRectangle(d.reduced(1.0f), 8.0f);
    g.setColour(pal.edgeHi);
    g.drawRoundedRectangle(d, 9.0f, 1.0f);

    paintSectionTitle(g, "RE-TAG SAMPLE / PACK", d.withTrimmedTop(14.0f).withHeight(22.0f).reduced(18.0f, 0.0f), 20.0f);
    g.setColour(pal.dim);
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.drawFittedText(String(target_.displayName + target_.extension),
                     Rectangle<int>(roundToInt(d.getX() + 18), roundToInt(d.getY() + 38), roundToInt(d.getWidth() - 36), 18),
                     Justification::centredLeft, 1, 0.85f);
}

void EditTagsOverlay::resized() {
    const auto d = dialogRect();
    const int lx = d.getX() + 20, fx = d.getX() + 124, fw = d.getWidth() - 144;
    int y = d.getY() + 68;

    auto row = [&](Label& l, Component& c) {
        l.setBounds(lx, y, 96, 26);
        c.setBounds(fx, y, fw, 26);
        y += 32;
    };
    row(authorLbl_, authorEdit_);
    row(packLbl_, packEdit_);
    row(packTypeLbl_, packTypeBox_);
    row(formLbl_, formBox_);
    row(catLbl_, catBox_);

    bpmLbl_.setBounds(lx, y, 96, 26);
    bpmEdit_.setBounds(fx, y, 120, 26);
    keyLbl_.setBounds(fx + 134, y, 42, 26);
    keyEdit_.setBounds(fx + 180, y, fw - 180, 26);

    const int by = d.getBottom() - 44;
    cancelBtn_.setBounds(d.getX() + 20, by, 90, 28);
    applyPackBtn_.setBounds(d.getRight() - 20 - 126 - 8 - 126, by, 126, 28);
    saveSampleBtn_.setBounds(d.getRight() - 20 - 126, by, 126, 28);
}

void EditTagsOverlay::mouseUp(const MouseEvent& e) {
    if (!dialogRect().contains(e.getPosition()) && onClose) onClose();
}

bool EditTagsOverlay::keyPressed(const KeyPress& k) {
    if (k == KeyPress::escapeKey) {
        if (onClose) onClose();
        return true;
    }
    return false;
}

// ============================================================================
// ExportOverlay
// ============================================================================

ExportOverlay::ExportOverlay(VaultzAudioProcessor& proc) : proc_(proc) {
    setWantsKeyboardFocus(true);

    auto setupLbl = [this](Label& l, const String& t) {
        l.setText(t, dontSendNotification);
        l.setFont(ChainedUpLookAndFeel::caption());
        l.setColour(Label::textColourId, Cua::dim);
        l.setJustificationType(Justification::centredLeft);
        l.setBorderSize({});
        addAndMakeVisible(l);
    };

    setupLbl(destLbl_, "DESTINATION");
    setupLbl(scopeLbl_, "SCOPE");
    setupLbl(layoutLbl_, "LAYOUT");
    setupLbl(modeLbl_, "METHOD");

    const auto defDest = File::getSpecialLocation(File::userMusicDirectory).getChildFile("VAULTZ Organized Library");
    destEdit_.setText(defDest.getFullPathName(), dontSendNotification);
    destEdit_.setFont(ChainedUpLookAndFeel::font(11.5f));
    destEdit_.onTextChange = [this] { updatePreview(); };
    addAndMakeVisible(destEdit_);

    browseBtn_.onClick = [this] { chooseFolder(); };
    addAndMakeVisible(browseBtn_);

    scopeBox_.addItem("All Library", 1);
    scopeBox_.addItem("Current Filtered View", 2);
    scopeBox_.addItem("Selected Pack", 3);
    scopeBox_.setSelectedId(2, dontSendNotification);
    scopeBox_.onChange = [this] { updatePreview(); };
    addAndMakeVisible(scopeBox_);

    layoutBox_.addItem("Author / Pack [Type] / Loops|One-Shots / Type", 1);
    layoutBox_.addItem("Author / Pack Type / Pack / Loops|One-Shots / Type", 2);
    layoutBox_.setSelectedId(1, dontSendNotification);
    layoutBox_.onChange = [this] { updatePreview(); };
    addAndMakeVisible(layoutBox_);

    modeBox_.addItem("Instant Hardlink (fallback Copy, zero extra disk space)", 1);
    modeBox_.addItem("Full File Copy (portable across drives)", 2);
    modeBox_.setSelectedId(1, dontSendNotification);
    addAndMakeVisible(modeBox_);

    previewLbl_.setFont(Cua::mono(10.5f));
    previewLbl_.setColour(Label::textColourId, Cua::dim);
    addAndMakeVisible(previewLbl_);

    statusLbl_.setFont(ChainedUpLookAndFeel::font(11.5f));
    statusLbl_.setColour(Label::textColourId, Cua::ink);
    addAndMakeVisible(statusLbl_);

    exportBtn_.setToggleState(true, dontSendNotification);
    exportBtn_.onClick = [this] { runExport(); };
    openFinderBtn_.onClick = [this] {
        File d(destEdit_.getText());
        if (d.isDirectory()) d.revealToUser();
    };
    closeBtn_.onClick = [this] { if (onClose) onClose(); };

    addAndMakeVisible(exportBtn_);
    addAndMakeVisible(openFinderBtn_);
    addAndMakeVisible(closeBtn_);
}

Rectangle<int> ExportOverlay::dialogRect() const {
    return Rectangle<int>(0, 0, 560, 344).withCentre(getLocalBounds().getCentre());
}

void ExportOverlay::open(const vaultz::FilterState& filter, int allCount, int filteredCount,
                         const std::string& selectedAuthor, const std::string& selectedPack, int packCount,
                         int defaultScope) {
    filter_ = filter;
    allCount_ = allCount;
    filteredCount_ = filteredCount;
    selAuthor_ = selectedAuthor;
    selPack_ = selectedPack;
    packCount_ = packCount;

    scopeBox_.changeItemText(1, "All Library (" + String(allCount) + " samples)");
    scopeBox_.changeItemText(2, "Current Filtered View (" + String(filteredCount) + " samples)");
    scopeBox_.changeItemText(3, selectedPack.empty()
                                    ? "Selected Pack (select a pack first)"
                                    : "Selected Pack: " + String(selectedPack) + " (" + String(packCount) + ")");
    scopeBox_.setItemEnabled(3, !selectedPack.empty());
    if (defaultScope == 2 && !selectedPack.empty()) {
        scopeBox_.setSelectedId(3, dontSendNotification);
    } else if (defaultScope == 0) {
        scopeBox_.setSelectedId(1, dontSendNotification);
    } else {
        scopeBox_.setSelectedId(2, dontSendNotification);
    }

    statusLbl_.setText("Non-destructive: original Splice & iCloud files are never moved or deleted.", dontSendNotification);
    updatePreview();
    setVisible(true);
    toFront(true);
    grabKeyboardFocus();
    repaint();
}

void ExportOverlay::updatePreview() {
    const bool t2 = layoutBox_.getSelectedId() == 2;
    const String ex = t2
        ? "Preview: <Dest>/Toolroom/Tech House/Mark Knight/Loops/Tops/TR_MK_126_Top_01.wav"
        : "Preview: <Dest>/Toolroom/Mark Knight [Tech House]/Loops/Tops/TR_MK_126_Top_01.wav";
    previewLbl_.setText(ex, dontSendNotification);
}

void ExportOverlay::chooseFolder() {
    chooser_ = std::make_unique<FileChooser>("Choose destination folder for organized samples", File(destEdit_.getText()));
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this](const FileChooser& fc) {
        auto r = fc.getResult();
        if (r != File()) {
            destEdit_.setText(r.getFullPathName(), dontSendNotification);
            updatePreview();
        }
    });
}

void ExportOverlay::runExport() {
    if (proc_.isExporting()) {
        proc_.cancelExport();
        return;
    }
    const int scopeIdx = scopeBox_.getSelectedId() - 1; // 0=All, 1=Filtered, 2=Pack
    auto recs = proc_.collectExportRecords(filter_, scopeIdx, selAuthor_, selPack_);
    if (recs.empty()) {
        statusLbl_.setText("No samples match this export scope.", dontSendNotification);
        return;
    }
    const File dest(destEdit_.getText().trim());
    const auto layout = layoutBox_.getSelectedId() == 2
        ? vaultz::ExportLayout::AuthorTypePack
        : vaultz::ExportLayout::AuthorPackBracketType;
    const auto mode = modeBox_.getSelectedId() == 2
        ? vaultz::ExportMode::CopyOnly
        : vaultz::ExportMode::HardlinkOrCopy;
    proc_.startExport(dest, std::move(recs), layout, mode);
    refreshProgress();
}

void ExportOverlay::refreshProgress() {
    if (!isVisible()) return;
    if (proc_.isExporting()) {
        const auto p = proc_.exportProgress();
        exportBtn_.setButtonText("CANCEL");
        statusLbl_.setText("Exporting " + String(p.processed) + " / " + String(p.total) + ": " + String(p.currentFile), dontSendNotification);
        repaint();
        return;
    }
    exportBtn_.setButtonText("EXPORT NOW");
    const auto st = proc_.lastExportStats();
    if (st.total > 0) {
        if (st.cancelled) {
            statusLbl_.setText("Export cancelled.", dontSendNotification);
        } else {
            String msg = "Done: " + String(st.hardlinked) + " linked, " + String(st.copied) + " copied";
            if (st.skippedExisting > 0) msg += ", " + String(st.skippedExisting) + " existing";
            if (st.skippedCloudOnly > 0) msg += ", " + String(st.skippedCloudOnly) + " iCloud skipped";
            statusLbl_.setText(msg, dontSendNotification);
        }
        repaint();
    }
}

void ExportOverlay::paint(Graphics& g) {
    const auto pal = palette();
    g.setColour(Colours::black.withAlpha(0.62f));
    g.fillRect(getLocalBounds());

    const auto d = dialogRect().toFloat();
    paintGlassCard(g, d, true);
    g.setColour(pal.panel2.withAlpha(0.94f));
    g.fillRoundedRectangle(d.reduced(1.0f), 8.0f);
    g.setColour(pal.edgeHi);
    g.drawRoundedRectangle(d, 9.0f, 1.0f);

    paintSectionTitle(g, "EXPORT ORGANIZED SAMPLE FOLDERS",
                      d.withTrimmedTop(14.0f).withHeight(22.0f).reduced(18.0f, 0.0f), 20.0f);
}

void ExportOverlay::resized() {
    const auto d = dialogRect();
    const int lx = d.getX() + 20, fx = d.getX() + 124, fw = d.getWidth() - 144;
    int y = d.getY() + 54;

    destLbl_.setBounds(lx, y, 96, 26);
    destEdit_.setBounds(fx, y, fw - 96, 26);
    browseBtn_.setBounds(d.getRight() - 20 - 88, y, 88, 26);
    y += 36;

    scopeLbl_.setBounds(lx, y, 96, 26);
    scopeBox_.setBounds(fx, y, fw, 26);
    y += 36;

    layoutLbl_.setBounds(lx, y, 96, 26);
    layoutBox_.setBounds(fx, y, fw, 26);
    y += 36;

    modeLbl_.setBounds(lx, y, 96, 26);
    modeBox_.setBounds(fx, y, fw, 26);
    y += 36;

    previewLbl_.setBounds(lx, y, d.getWidth() - 40, 20);
    y += 24;
    statusLbl_.setBounds(lx, y, d.getWidth() - 40, 22);

    const int by = d.getBottom() - 44;
    closeBtn_.setBounds(d.getX() + 20, by, 90, 28);
    openFinderBtn_.setBounds(d.getRight() - 20 - 118 - 8 - 112, by, 112, 28);
    exportBtn_.setBounds(d.getRight() - 20 - 118, by, 118, 28);
}

void ExportOverlay::mouseUp(const MouseEvent& e) {
    if (!dialogRect().contains(e.getPosition()) && !proc_.isExporting() && onClose) onClose();
}

bool ExportOverlay::keyPressed(const KeyPress& k) {
    if (k == KeyPress::escapeKey && !proc_.isExporting()) {
        if (onClose) onClose();
        return true;
    }
    return false;
}

// ============================================================================
// VaultzPanel
// ============================================================================

VaultzPanel::VaultzPanel(VaultzAudioProcessor& p)
    : proc_(p),
      dawSyncBtn_("SYNC", p.apvts, VzIds::dawSync, "Sync loop audition speed to DAW BPM."),
      loopTabs_(p.apvts, VzIds::loopMode, StringArray { "AUTO", "LOOP", "1-SHOT" }, "Loop playback mode."),
      pitchKnob_("PITCH", p.apvts, VzIds::pitch, "Transpose auditioned samples (-12 to +12 semitones)."),
      gainKnob_("LEVEL", p.apvts, VzIds::auditionGain, "Sample audition preview level."),
      authorList_("AUTHOR", false),
      packList_("PACK / PACK TYPE", true),
      formList_("LOOPS / ONE-SHOTS", false),
      categoryList_("SAMPLE TYPE", false),
      sampleTable_(p),
      waveformView_(p),
      autoPlayBtn_("AUTO", p.apvts, VzIds::autoPlay, "Automatically audition samples when clicked."),
      dragHandle_(p),
      bypassBtn_("BYPASS", p.apvts, VzIds::bypass, "Bypass VAULTZ sample audition output."),
      targetBpmField_("BPM", p.apvts, VzIds::targetBpm, "Manual audition BPM when DAW Sync is off.", 34),
      outputField_("OUT", p.apvts, VzIds::output, "Master audition output trim.", 32),
      exportOverlay_(p) {
    setLookAndFeel(&laf_);
    setWantsKeyboardFocus(true);
    Cua::addListener(this);
    proc_.libraryChanged.addChangeListener(this);
    proc_.waveformChanged.addChangeListener(this);

    addAndMakeVisible(finishPicker_);

    // ---- Sidebar: SOURCES ----
    addSourceBtn_.setTooltip("Add a custom sample folder to VAULTZ.");
    addSourceBtn_.onClick = [this] { addFolderChooser(); };
    addAndMakeVisible(addSourceBtn_);

    spliceBtn_.getProperties().set("subtleActive", true);
    spliceBtn_.setTooltip("Link or inspect your Splice Sounds folder (~/Splice/Sounds).");
    spliceBtn_.onClick = [this] { handleSpliceShortcut(); };
    addAndMakeVisible(spliceBtn_);

    icloudBtn_.getProperties().set("subtleActive", true);
    icloudBtn_.getProperties().set("noCaps", true);
    icloudBtn_.setTooltip("Link or pick a folder inside iCloud Drive.");
    icloudBtn_.onClick = [this] { handleICloudShortcut(); };
    addAndMakeVisible(icloudBtn_);

    sourcesList_.onAddRequested = [this] { addFolderChooser(); };
    sourcesList_.onRemove = [this](std::size_t idx) { proc_.removeSourceFolder(idx); };
    addAndMakeVisible(sourcesList_);

    scanBtn_.setToggleState(true, dontSendNotification);
    scanBtn_.setTooltip("Scan configured Splice, iCloud Drive, and custom folders.");
    scanBtn_.onClick = [this] {
        if (proc_.isScanning()) proc_.cancelScan();
        else proc_.startScan();
    };
    addAndMakeVisible(scanBtn_);

    // ---- Sidebar: FILTERS ----
    resetFiltersBtn_.setTooltip("Clear all hierarchy and tag filters.");
    resetFiltersBtn_.onClick = [this] {
        filter_ = {};
        searchEditor_.clear();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    addAndMakeVisible(resetFiltersBtn_);

    auto setupFilterLbl = [this](Label& l, const String& txt) {
        l.setText(txt, dontSendNotification);
        l.setFont(ChainedUpLookAndFeel::caption());
        l.setColour(Label::textColourId, Cua::dim);
        l.setJustificationType(Justification::centredLeft);
        l.setBorderSize({});
        addAndMakeVisible(l);
    };
    setupFilterLbl(packTypeLbl_, "PACK TYPE");
    setupFilterLbl(keyLbl_, "KEY");
    setupFilterLbl(bpmLbl_, "BPM");
    setupFilterLbl(sortLbl_, "SORT");

    packTypeBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.selectedPackType = packTypeBox_.getSelectedId() <= 1 ? "" : packTypeBox_.getText().toStdString();
        filter_.selectedPack.clear();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    keyBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.keyFilter = keyBox_.getSelectedId() <= 1 ? "" : keyBox_.getText().toStdString();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    bpmBox_.addItemList({ "All BPM", "< 100", "100 - 120", "120 - 132", "132 - 150", "150+" }, 1);
    bpmBox_.setSelectedId(1, dontSendNotification);
    bpmBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.bpmRangeIdx = jmax(0, bpmBox_.getSelectedId() - 1);
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    sortBox_.addItemList({ "Name", "Author", "Pack", "Sample Type", "BPM", "Length", "Favorites" }, 1);
    sortBox_.setSelectedId(1, dontSendNotification);
    sortBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.sortBy = static_cast<vaultz::SortBy>(jmax(0, sortBox_.getSelectedId() - 1));
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };

    addAndMakeVisible(packTypeBox_);
    addAndMakeVisible(keyBox_);
    addAndMakeVisible(bpmBox_);
    addAndMakeVisible(sortBox_);

    // ---- Sidebar: AUDITION ----
    addAndMakeVisible(dawSyncBtn_);
    addAndMakeVisible(loopTabs_);
    addAndMakeVisible(pitchKnob_);
    addAndMakeVisible(gainKnob_);

    // ---- Top Utility Bar ----
    searchEditor_.setFont(ChainedUpLookAndFeel::font(12.0f));
    searchEditor_.setTextToShowWhenEmpty("Search samples, authors, packs, BPM, key...", Cua::faint);
    searchEditor_.setIndents(10, 6);
    searchEditor_.onTextChange = [this] {
        filter_.searchQuery = searchEditor_.getText().toStdString();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    addAndMakeVisible(searchEditor_);

    clearSearchBtn_.setTooltip("Clear search query.");
    clearSearchBtn_.onClick = [this] {
        searchEditor_.clear();
        filter_.searchQuery.clear();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    addAndMakeVisible(clearSearchBtn_);

    favFilterBtn_.setClickingTogglesState(true);
    favFilterBtn_.setTooltip("Show favorite samples only.");
    favFilterBtn_.onClick = [this] {
        filter_.favoritesOnly = favFilterBtn_.getToggleState();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    addAndMakeVisible(favFilterBtn_);

    editTagsBtn_.setTooltip("Re-tag the selected sample or pack (Author, Pack, Type, Loops/One-Shots).");
    editTagsBtn_.onClick = [this] {
        vaultz::SampleRecord rec;
        if (proc_.selectedSampleRecord(rec)) openTagsFor(rec);
    };
    addAndMakeVisible(editTagsBtn_);

    exportBtn_.setTooltip("Export an organized copy or hardlink folder hierarchy to disk.");
    exportBtn_.onClick = [this] { openExportDialog(1); };
    addAndMakeVisible(exportBtn_);

    // ---- 4-Level Hierarchy Columns ----
    authorList_.onSelect = [this](int row, const vaultz::FacetItem& item) {
        filter_.selectedAuthor = (row == 0) ? "" : item.name;
        filter_.selectedPack.clear();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    packList_.onSelect = [this](int row, const vaultz::FacetItem& item) {
        filter_.selectedPack = (row == 0) ? "" : item.name;
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    formList_.onSelect = [this](int, const vaultz::FacetItem& item) {
        filter_.formFilter = item.enumId;
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    categoryList_.onSelect = [this](int, const vaultz::FacetItem& item) {
        filter_.categoryFilter = item.enumId;
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };

    addAndMakeVisible(authorList_);
    addAndMakeVisible(packList_);
    addAndMakeVisible(formList_);
    addAndMakeVisible(categoryList_);

    // ---- Samples Table ----
    sampleTable_.onSelectRow = [this](const vaultz::SampleRecord& rec) {
        const bool autoPlay = proc_.apvts.getRawParameterValue(VzIds::autoPlay)->load() > 0.5f;
        proc_.selectSample(rec.id, autoPlay);
        sampleTable_.setSelectedId(rec.id);
        repaint();
    };
    sampleTable_.onDoubleClickRow = [this](const vaultz::SampleRecord& rec) {
        if (rec.id == proc_.selectedSampleId() && proc_.isPreviewPlaying()) {
            proc_.stopPreview();
        } else {
            proc_.selectSample(rec.id, true);
            sampleTable_.setSelectedId(rec.id);
        }
    };
    sampleTable_.onToggleFavorite = [this](const vaultz::SampleRecord& rec) {
        proc_.toggleFavorite(rec.id);
    };
    sampleTable_.onEditTags = [this](const vaultz::SampleRecord& rec) { openTagsFor(rec); };
    sampleTable_.onRevealInFinder = [this](const vaultz::SampleRecord& rec) { revealInFinder(rec); };
    sampleTable_.onExportPack = [this](const vaultz::SampleRecord& rec) {
        filter_.selectedAuthor = rec.author;
        filter_.selectedPack = rec.packName;
        proc_.setFilterState(filter_);
        refreshLibraryView();
        openExportDialog(2);
    };
    addAndMakeVisible(sampleTable_);

    // ---- Waveform & Right Export/Audition Deck ----
    addAndMakeVisible(waveformView_);

    playBtn_.setTooltip("Play or stop previewing the selected sample (Space).");
    playBtn_.onClick = [this] { proc_.togglePlay(); };
    addAndMakeVisible(playBtn_);

    addAndMakeVisible(autoPlayBtn_);

    revealBtn_.setTooltip("Reveal the selected sample in Finder (also downloads iCloud placeholders).");
    revealBtn_.onClick = [this] {
        vaultz::SampleRecord rec;
        if (proc_.selectedSampleRecord(rec)) revealInFinder(rec);
    };
    addAndMakeVisible(revealBtn_);

    addAndMakeVisible(dragHandle_);

    // ---- Bottom Bar ----
    addAndMakeVisible(bypassBtn_);
    addAndMakeVisible(targetBpmField_);
    addAndMakeVisible(outputField_);

    // ---- Modal Overlays (hidden by default) ----
    editTagsOverlay_.onSaveSample = [this](const std::string& id, const vaultz::SampleOverride& ov) {
        proc_.applySampleOverride(id, ov);
    };
    editTagsOverlay_.onApplyToPack = [this](const std::string& oldA, const std::string& oldP,
                                            const std::string& newA, const std::string& newP,
                                            const std::string& newT) {
        proc_.applyPackOverride(oldA, oldP, newA, newP, newT);
    };
    editTagsOverlay_.onClose = [this] {
        editTagsOverlay_.setVisible(false);
        grabKeyboardFocus();
    };
    addChildComponent(editTagsOverlay_);

    exportOverlay_.onClose = [this] {
        exportOverlay_.setVisible(false);
        grabKeyboardFocus();
    };
    addChildComponent(exportOverlay_);

    filter_ = proc_.currentFilterState();
    refreshLibraryView();
    startTimerHz(15);
}

VaultzPanel::~VaultzPanel() {
    stopTimer();
    proc_.libraryChanged.removeChangeListener(this);
    proc_.waveformChanged.removeChangeListener(this);
    Cua::removeListener(this);
    setLookAndFeel(nullptr);
}

void VaultzPanel::finishChanged() {
    laf_.applyVaultzColours();
    Cua::refreshTree(*this);
}

void VaultzPanel::changeListenerCallback(ChangeBroadcaster* src) {
    if (src == &proc_.libraryChanged) {
        filter_ = proc_.currentFilterState();
        refreshLibraryView();
    } else if (src == &proc_.waveformChanged) {
        repaint();
    }
}

void VaultzPanel::timerCallback() {
    const bool playing = proc_.isPreviewPlaying();
    playBtn_.setButtonText(playing ? "STOP" : "PLAY");
    playBtn_.setToggleState(playing, dontSendNotification);

    const bool dawSync = proc_.apvts.getRawParameterValue(VzIds::dawSync)->load() > 0.5f;
    targetBpmField_.setEnabled(!dawSync);

    const bool scanning = proc_.isScanning();
    scanBtn_.setButtonText(scanning ? "CANCEL SCAN" : "SCAN LIBRARY");
    scanBtn_.setToggleState(!scanning, dontSendNotification);

    vaultz::SampleRecord selRec;
    const bool hasSel = proc_.selectedSampleRecord(selRec);
    editTagsBtn_.setEnabled(hasSel);
    revealBtn_.setEnabled(hasSel);

    if (exportOverlay_.isVisible()) exportOverlay_.refreshProgress();
    if (scanning) repaint();
}

void VaultzPanel::refreshLibraryView() {
    std::vector<vaultz::FacetItem> authors, packs, forms, cats;
    std::vector<std::string> packTypes, keys;
    proc_.queryLibrary(filter_, authors, packs, forms, cats, visibleRows_, packTypes, keys,
                       totalLibraryCount_, totalAuthors_, totalPacks_);

    authorList_.setItems(std::move(authors), String(filter_.selectedAuthor));
    packList_.setItems(std::move(packs), String(filter_.selectedPack));
    formList_.setItems(std::move(forms), {}, filter_.formFilter);
    categoryList_.setItems(std::move(cats), {}, filter_.categoryFilter);

    // Keep source list & quick toggle badges synced
    const auto srcs = proc_.getSources();
    sourcesList_.setSources(srcs, proc_.getSourceCounts());

    const auto spDir = VaultzAudioProcessor::defaultSpliceDir();
    const auto icDir = VaultzAudioProcessor::defaultICloudDir();
    bool hasSp = false, hasIc = false;
    for (const auto& s : srcs) {
        if (s.label == "Splice" || s.path == spDir.getFullPathName().toStdString()) hasSp = true;
        if (s.label.find("iCloud") != std::string::npos || s.path.find("CloudDocs") != std::string::npos ||
            s.path == icDir.getFullPathName().toStdString()) hasIc = true;
    }
    spliceBtn_.setToggleState(hasSp, dontSendNotification);
    icloudBtn_.setToggleState(hasIc, dontSendNotification);

    syncingCombos_ = true;
    packTypeBox_.clear(dontSendNotification);
    packTypeBox_.addItem("All Types", 1);
    int ptId = 2, selPt = 1;
    for (const auto& pt : packTypes) {
        packTypeBox_.addItem(String(pt), ptId);
        if (pt == filter_.selectedPackType) selPt = ptId;
        ++ptId;
    }
    packTypeBox_.setSelectedId(selPt, dontSendNotification);

    keyBox_.clear(dontSendNotification);
    keyBox_.addItem("All Keys", 1);
    int kId = 2, selK = 1;
    for (const auto& k : keys) {
        keyBox_.addItem(String(k), kId);
        if (k == filter_.keyFilter) selK = kId;
        ++kId;
    }
    keyBox_.setSelectedId(selK, dontSendNotification);

    bpmBox_.setSelectedId(filter_.bpmRangeIdx + 1, dontSendNotification);
    sortBox_.setSelectedId(static_cast<int>(filter_.sortBy) + 1, dontSendNotification);
    favFilterBtn_.setToggleState(filter_.favoritesOnly, dontSendNotification);
    syncingCombos_ = false;

    sampleTable_.setRows(visibleRows_, proc_.selectedSampleId());
    dragHandle_.repaint();
    waveformView_.repaint();
    repaint();
}

void VaultzPanel::addFolderChooser() {
    chooser_ = std::make_unique<FileChooser>("Add sample folder to VAULTZ", File::getSpecialLocation(File::userHomeDirectory));
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this](const FileChooser& fc) {
        const auto dir = fc.getResult();
        if (dir.isDirectory()) {
            proc_.addSourceFolder(dir);
            proc_.startScan();
        }
    });
}

void VaultzPanel::handleSpliceShortcut() {
    const auto sp = VaultzAudioProcessor::defaultSpliceDir();
    if (sp.isDirectory()) {
        if (!proc_.hasSourcePath(sp)) {
            proc_.addSourceFolder(sp, "Splice");
            proc_.startScan();
        } else {
            sp.revealToUser();
        }
    } else {
        chooser_ = std::make_unique<FileChooser>("Locate your Splice Sounds folder", File::getSpecialLocation(File::userHomeDirectory));
        chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this](const FileChooser& fc) {
            const auto dir = fc.getResult();
            if (dir.isDirectory()) {
                proc_.addSourceFolder(dir, "Splice");
                proc_.startScan();
            }
        });
    }
}

void VaultzPanel::handleICloudShortcut() {
    const auto ic = VaultzAudioProcessor::defaultICloudDir();
    const File startDir = ic.isDirectory() ? ic : File::getSpecialLocation(File::userHomeDirectory);
    chooser_ = std::make_unique<FileChooser>("Choose your iCloud Drive sample folder", startDir);
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this, ic](const FileChooser& fc) {
        const auto dir = fc.getResult();
        if (dir.isDirectory()) {
            String lbl = dir.getFileName();
            if (dir == ic) lbl = "iCloud Drive";
            else if (dir.getFullPathName().contains("CloudDocs")) lbl = "iCloud: " + dir.getFileName();
            proc_.addSourceFolder(dir, lbl);
            proc_.startScan();
        }
    });
}

void VaultzPanel::openTagsFor(const vaultz::SampleRecord& rec) {
    editTagsOverlay_.openFor(rec);
}

void VaultzPanel::openExportDialog(int defaultScope) {
    int packCnt = 0;
    if (!filter_.selectedPack.empty()) {
        for (const auto& r : visibleRows_) {
            if (r.packName == filter_.selectedPack) ++packCnt;
        }
        if (packCnt == 0) {
            packCnt = static_cast<int>(proc_.collectExportRecords(filter_, 2, filter_.selectedAuthor, filter_.selectedPack).size());
        }
    }
    exportOverlay_.open(filter_, totalLibraryCount_, static_cast<int>(visibleRows_.size()),
                        filter_.selectedAuthor, filter_.selectedPack, packCnt, defaultScope);
}

void VaultzPanel::revealInFinder(const vaultz::SampleRecord& rec) {
    const File f(rec.filePath);
    if (f.existsAsFile()) {
        f.revealToUser();
    } else if (f.getParentDirectory().isDirectory()) {
        f.getParentDirectory().revealToUser();
    }
}

bool VaultzPanel::keyPressed(const KeyPress& k) {
    if (editTagsOverlay_.isVisible() || exportOverlay_.isVisible()) return false;
    if (k == KeyPress::spaceKey) {
        proc_.togglePlay();
        return true;
    }
    if (k == KeyPress::upKey) {
        sampleTable_.selectRelative(-1, true);
        return true;
    }
    if (k == KeyPress::downKey) {
        sampleTable_.selectRelative(1, true);
        return true;
    }
    if (k.getTextCharacter() == 'f' || k.getTextCharacter() == 'F') {
        if (!searchEditor_.hasKeyboardFocus(true)) {
            vaultz::SampleRecord rec;
            if (proc_.selectedSampleRecord(rec)) proc_.toggleFavorite(rec.id);
            return true;
        }
    }
    return false;
}

bool VaultzPanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files) {
        if (File(f).isDirectory()) return true;
    }
    return false;
}

void VaultzPanel::filesDropped(const StringArray& files, int, int) {
    waveformView_.setDropHover(false);
    bool added = false;
    for (const auto& f : files) {
        const File dir(f);
        if (dir.isDirectory()) {
            added |= proc_.addSourceFolder(dir);
        }
    }
    if (added) proc_.startScan();
}

void VaultzPanel::paint(Graphics& g) {
    const auto pal = palette();
    paintVaultzChassis(g, getLocalBounds(), kSide);
    paintVaultzBrand(g, kSide);

    // ---- Sidebar sections ----
    paintSectionTitle(g, "SOURCES", Rectangle<float>(16.0f, 78.0f, 130.0f, 20.0f));

    // Scan progress bar under scanBtn_
    const auto progRect = Rectangle<float>(16.0f, 256.0f, 212.0f, 4.0f);
    g.setColour(Colours::white.withAlpha(0.07f));
    g.fillRoundedRectangle(progRect, 2.0f);
    if (proc_.isScanning()) {
        const auto sp = proc_.scanProgress();
        const float frac = sp.filesDiscovered > 0
            ? jlimit(0.08f, 1.0f, static_cast<float>(sp.filesProcessed) / static_cast<float>(sp.filesDiscovered))
            : 0.25f;
        g.setColour(pal.acc);
        g.fillRoundedRectangle(progRect.withWidth(progRect.getWidth() * frac), 2.0f);
    }

    g.setColour(pal.edge);
    g.fillRect(16.0f, 268.0f, 212.0f, 1.0f);

    paintSectionTitle(g, "FILTERS", Rectangle<float>(16.0f, 276.0f, 130.0f, 20.0f));

    g.setColour(pal.edge);
    g.fillRect(16.0f, 424.0f, 212.0f, 1.0f);

    paintSectionTitle(g, "AUDITION", Rectangle<float>(16.0f, 432.0f, 130.0f, 20.0f));

    // Tempo status pill in sidebar bottom
    const bool syncOn = proc_.apvts.getRawParameterValue(VzIds::dawSync)->load() > 0.5f;
    const String tempoStr = (syncOn ? "DAW " : "Manual ") + String(proc_.activeTargetBpm(), 1) + " BPM"
                          + (syncOn ? " (Locked)" : "");
    paintStatusPill(g, Rectangle<float>(16.0f, 598.0f, 212.0f, 26.0f), syncOn ? pal.ok : pal.acc, tempoStr);

    // Sidebar footer
    paintVaultzMakerFooter(g, Rectangle<float>(16.0f, 688.0f, 212.0f, 38.0f));

    // ---- Main Top Status Pill ----
    String statusTxt;
    Colour statusDot = pal.ok;
    if (proc_.isScanning()) {
        const auto sp = proc_.scanProgress();
        statusTxt = "Scanning " + String(sp.filesDiscovered) + " files...";
        statusDot = pal.warn;
    } else if (totalLibraryCount_ == 0) {
        statusTxt = String("Vault empty") + kDot + "Add & Scan";
        statusDot = pal.dim;
    } else {
        statusTxt = String(visibleRows_.size()) + " / " + String(totalLibraryCount_) + " samples" + kDot + String(totalAuthors_) + " authors";
    }
    paintStatusPill(g, Rectangle<float>(260.0f, 15.0f, 226.0f, 28.0f), statusDot, statusTxt);

    // ---- 4-Level Hierarchy Browser Frame & Dividers ----
    const auto hierRect = Rectangle<float>(260.0f, 52.0f, 884.0f, 210.0f);
    paintOpticalWell(g, hierRect, false);
    g.setColour(pal.edge);
    g.fillRect(473.0f, 53.0f, 1.0f, 208.0f);
    g.fillRect(766.0f, 53.0f, 1.0f, 208.0f);
    g.fillRect(911.0f, 53.0f, 1.0f, 208.0f);

    // ---- Right Export / Audition Glass Card ----
    const auto deckRect = Rectangle<float>(884.0f, 530.0f, 260.0f, 156.0f);
    paintGlassCard(g, deckRect, true);
    paintSectionTitle(g, "AUDITION & EXPORT", Rectangle<float>(896.0f, 540.0f, 220.0f, 20.0f), 15.5f);

    // Breadcrumb trail inside deck card
    vaultz::SampleRecord selRec;
    String crumb = "Select a sample to inspect its vault path";
    if (proc_.selectedSampleRecord(selRec)) {
        crumb = String(selRec.author) + kChevron + String(selRec.packName) + kChevron
              + String(vaultz::formName(selRec.form)) + kChevron + String(vaultz::categoryName(selRec.category));
    }
    g.setColour(pal.dim);
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    g.drawFittedText(crumb, Rectangle<int>(896, 656, 236, 20), Justification::centredLeft, 1, 0.8f);

    // ---- Bottom Bar Hint ----
    const String hint = proc_.lastScanSummary().isNotEmpty()
        ? proc_.lastScanSummary() + kDot + "Drag any row to DAW"
        : String("Click or Up/Down to audition") + kDot + "Drag any row to DAW" + kDot + "Drop folders to scan";
    g.setColour(pal.dim);
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.drawFittedText(hint, Rectangle<int>(348, 697, 504, 28), Justification::centredLeft, 1, 0.85f);
}

void VaultzPanel::resized() {
    finishPicker_.setBounds(cua::FinishPicker::boundsFor(kSide, 15));

    // ---- Sidebar: SOURCES ----
    addSourceBtn_.setBounds(166, 77, 62, 22);
    spliceBtn_.setBounds(16, 104, 102, 24);
    icloudBtn_.setBounds(126, 104, 102, 24);
    sourcesList_.setBounds(16, 134, 212, 82);
    scanBtn_.setBounds(16, 222, 212, 28);

    // ---- Sidebar: FILTERS ----
    resetFiltersBtn_.setBounds(168, 275, 60, 22);
    auto placeFilter = [](Label& l, ComboBox& cb, int y) {
        l.setBounds(16, y, 74, 24);
        cb.setBounds(94, y, 134, 24);
    };
    placeFilter(packTypeLbl_, packTypeBox_, 304);
    placeFilter(keyLbl_, keyBox_, 332);
    placeFilter(bpmLbl_, bpmBox_, 360);
    placeFilter(sortLbl_, sortBox_, 388);

    // ---- Sidebar: AUDITION ----
    dawSyncBtn_.setBounds(166, 431, 62, 22);
    loopTabs_.setBounds(16, 458, 212, 28);
    pitchKnob_.setBounds(20, 496, 96, 92);
    gainKnob_.setBounds(128, 496, 96, 92);

    // ---- Main Top Bar ----
    searchEditor_.setBounds(496, 15, 358, 28);
    clearSearchBtn_.setBounds(858, 15, 28, 28);
    favFilterBtn_.setBounds(894, 15, 58, 28);
    editTagsBtn_.setBounds(960, 15, 82, 28);
    exportBtn_.setBounds(1050, 15, 94, 28);

    // ---- 4-Level Hierarchy Columns ----
    authorList_.setBounds(261, 53, 212, 208);
    packList_.setBounds(474, 53, 292, 208);
    formList_.setBounds(767, 53, 144, 208);
    categoryList_.setBounds(912, 53, 231, 208);

    // ---- Samples Table ----
    sampleTable_.setBounds(260, 272, 884, 248);

    // ---- Waveform & Deck Card ----
    waveformView_.setBounds(260, 530, 614, 156);
    playBtn_.setBounds(896, 568, 74, 28);
    autoPlayBtn_.setBounds(976, 568, 70, 28);
    revealBtn_.setBounds(1052, 568, 80, 28);
    dragHandle_.setBounds(896, 604, 236, 46);

    // ---- Bottom Bar ----
    bypassBtn_.setBounds(260, 697, 78, 28);
    targetBpmField_.setBounds(862, 697, 142, 28);
    outputField_.setBounds(1012, 697, 132, 28);

    // ---- Overlays ----
    editTagsOverlay_.setBounds(getLocalBounds());
    exportOverlay_.setBounds(getLocalBounds());
}

// ============================================================================
// VaultzEditor
// ============================================================================

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 860;
} // namespace

VaultzEditor::VaultzEditor(VaultzAudioProcessor& p)
    : AudioProcessorEditor(p), proc_(p), panel_(p), licenseOverlay_("vaultz", "VAULTZ") {
    addAndMakeVisible(panel_);
#if !defined(VAULTZ_SNAPSHOT_BUILD)
    addChildComponent(licenseOverlay_);
    licenseOverlay_.refresh(true);
#endif

    int w = VaultzPanel::kWidth, h = VaultzPanel::kHeight;
    const int savedW = static_cast<int>(proc_.apvts.state.getProperty(kUiWidth, 0));
    const int savedH = static_cast<int>(proc_.apvts.state.getProperty(kUiHeight, 0));
    if (savedW >= kMinW && savedH > 0) {
        w = savedW;
        h = cua::heightFor(savedW, VaultzPanel::kWidth, VaultzPanel::kHeight);
    }
    cua::lockAspect(*this, VaultzPanel::kWidth, VaultzPanel::kHeight, kMinW);
    setSize(w, h);
    constructed_ = true;
}

void VaultzEditor::resized() {
    const float scale = jmin(static_cast<float>(getWidth()) / static_cast<float>(VaultzPanel::kWidth),
                             static_cast<float>(getHeight()) / static_cast<float>(VaultzPanel::kHeight));
    panel_.setTransform({});
    panel_.setBounds(0, 0, roundToInt(static_cast<float>(getWidth()) / scale),
                     roundToInt(static_cast<float>(getHeight()) / scale));
    panel_.setTransform(AffineTransform::scale(scale));
    licenseOverlay_.setBounds(getLocalBounds());
    if (constructed_) {
        proc_.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc_.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
