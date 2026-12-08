#include "VaultzEditor.h"
#include "ChainedUpWindow.h"

#include <algorithm>
#include <cmath>

using namespace juce;
using namespace vaultz::ui;

namespace {

constexpr int kDeckY = 522;
const String kDot = String::fromUTF8(" \xc2\xb7 ");
const String kDash = String::fromUTF8("\xe2\x80\x94");
const String kStarFilled = String::fromUTF8("\xe2\x98\x85");
const String kStarEmpty = String::fromUTF8("\xe2\x98\x86");

bool canDragSample(const vaultz::SampleRecord& rec) {
    return !rec.cloudOnly || !File(rec.filePath).hasFileExtension("icloud");
}

String formatWithCommas(int n) {
    const String s = String(n);
    if (s.length() <= 3) return s;
    String out;
    const int len = s.length();
    for (int i = 0; i < len; ++i) {
        if (i > 0 && ((len - i) % 3) == 0) out += ",";
        out += s[i];
    }
    return out;
}

String formatCompactCount(int n) {
    if (n >= 1000) return String(static_cast<double>(n) / 1000.0, 1) + "k";
    return String(n);
}

String formatDuration(double sec) {
    if (sec <= 0.0) return kDash;
    if (sec < 60.0) return String(sec, 1) + " s";
    const int mins = static_cast<int>(sec) / 60;
    const int rem = static_cast<int>(sec) % 60;
    return String(mins) + ":" + String(rem).paddedLeft('0', 2);
}

} // namespace

// ============================================================================
// FacetListComponent
// ============================================================================

FacetListComponent::FacetListComponent(const String& headerTitle, bool useEnumSelection)
    : title_(headerTitle), useEnum_(useEnumSelection) {
    list_.setModel(this);
    list_.setRowHeight(26);
    list_.setColour(ListBox::backgroundColourId, Colours::transparentBlack);
    list_.setColour(ListBox::outlineColourId, Colours::transparentBlack);
    list_.getViewport()->setScrollBarsShown(true, false);
    addAndMakeVisible(list_);
}

void FacetListComponent::setItems(std::vector<vaultz::FacetItem> items,
                                  const String& selectedName,
                                  int selectedEnumId,
                                  const String& headerCountOverride) {
    items_ = std::move(items);
    selectedName_ = selectedName;
    selectedEnum_ = selectedEnumId;
    if (headerCountOverride.isNotEmpty()) {
        headerCount_ = headerCountOverride;
    } else {
        const int nonAll = jmax(0, static_cast<int>(items_.size()) - 1);
        headerCount_ = formatWithCommas(nonAll);
    }
    list_.updateContent();
    repaint();
}

void FacetListComponent::paint(Graphics& g) {
    const auto hdr = getLocalBounds().toFloat().removeFromTop(26.0f);
    g.setColour(Colours::white.withAlpha(0.024f));
    g.fillRect(hdr);
    g.setColour(Cua::seam);
    g.fillRect(hdr.withTop(hdr.getBottom() - 1.0f));

    g.setColour(Cua::faint);
    g.setFont(Cua::css(9.5f, 600, 0.10f));
    g.drawText(title_.toUpperCase(), hdr.withTrimmedLeft(12.0f).withTrimmedRight(56.0f),
               Justification::centredLeft, false);
    g.drawText(headerCount_, hdr.withTrimmedRight(12.0f), Justification::centredRight, false);
}

void FacetListComponent::resized() {
    auto r = getLocalBounds();
    r.removeFromTop(26);
    list_.setBounds(r.reduced(4, 4));
}

void FacetListComponent::paintListBoxItem(int rowNumber, Graphics& g, int width, int height, bool) {
    if (!isPositiveAndBelow(rowNumber, static_cast<int>(items_.size()))) return;
    const auto& item = items_[static_cast<std::size_t>(rowNumber)];
    const auto r = Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height) - 2.0f);

    bool isSel = false;
    if (useEnum_) {
        isSel = (item.enumId == selectedEnum_);
    } else {
        isSel = (rowNumber == 0 && selectedName_.isEmpty()) || (selectedName_ == String(item.name));
    }

    if (isSel) {
        g.setColour(Cua::purple.withAlpha(0.14f));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(Cua::purple);
        g.fillRoundedRectangle(r.getX(), r.getY() + 3.0f, 2.0f, r.getHeight() - 6.0f, 1.0f);
    }

    const String cntText = formatWithCommas(item.count);
    const float countW = 48.0f;

    g.setColour(isSel ? Cua::ink : Cua::dim);
    g.setFont(Cua::css(10.5f, isSel ? 500 : 400));
    g.drawFittedText(String(item.name),
                     r.withTrimmedLeft(isSel ? 10.0f : 8.0f).withTrimmedRight(countW + 10.0f).toNearestInt(),
                     Justification::centredLeft, 1, 0.85f);

    g.setColour(Cua::faint);
    g.setFont(Cua::css(9.5f, isSel ? 500 : 400));
    g.drawText(cntText, r.withTrimmedRight(8.0f), Justification::centredRight, false);
}

void FacetListComponent::listBoxItemClicked(int row, const MouseEvent&) {
    if (!isPositiveAndBelow(row, static_cast<int>(items_.size()))) return;
    if (onSelect) onSelect(row, items_[static_cast<std::size_t>(row)]);
}

// ============================================================================
// SampleTableComponent
// ============================================================================

namespace {
// Exact column geometry from docs/mockups/studio-v5 (relative to table inner x=17)
constexpr float kColStarX   = 12.0f,   kColStarW   = 24.0f;
constexpr float kColNameX   = 44.0f,   kColNameW   = 297.0f;
constexpr float kColPackX   = 349.0f,  kColPackW   = 223.0f;
constexpr float kColFolderX = 580.0f,  kColFolderW = 130.0f;
constexpr float kColTypeX   = 718.0f,  kColTypeW   = 121.0f;
constexpr float kColBpmX    = 847.0f,  kColBpmW    = 84.0f;
constexpr float kColKeyX    = 939.0f,  kColKeyW    = 84.0f;
constexpr float kColLenX    = 1030.0f, kColLenW    = 84.0f;
} // namespace

SampleTableComponent::RowComp::RowComp(SampleTableComponent& owner) : owner_(owner) {}

void SampleTableComponent::RowComp::update(int row, const vaultz::SampleRecord& rec, bool selected) {
    row_ = row;
    rec_ = rec;
    selected_ = selected;
    setMouseCursor(canDragSample(rec_) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    repaint();
}

void SampleTableComponent::RowComp::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    const float h = r.getHeight();

    if (selected_) {
        g.setColour(Cua::purple.withAlpha(0.14f));
        g.fillRect(r);
        g.setColour(Cua::purple);
        g.fillRect(0.0f, 1.0f, 2.0f, h - 2.0f);
    } else if (hover_) {
        g.setColour(Colours::white.withAlpha(0.035f));
        g.fillRect(r);
    }

    g.setColour(Colours::white.withAlpha(0.035f));
    g.fillRect(0.0f, r.getBottom() - 1.0f, r.getWidth(), 1.0f);

    const int weight = selected_ ? 500 : 400;

    // Star
    g.setColour(rec_.favorite ? Cua::purple : (hover_ ? Cua::dim : Cua::faint));
    g.setFont(Cua::css(10.5f, weight));
    g.drawText(rec_.favorite ? kStarFilled : kStarEmpty,
               Rectangle<float>(kColStarX, 0.0f, kColStarW, h), Justification::centredLeft, false);

    // Sample filename
    const String fileName = String(rec_.displayName) + String(rec_.extension);
    g.setColour(selected_ ? Cua::ink : (rec_.cloudOnly ? Cua::faint : Cua::dim));
    g.setFont(Cua::css(10.5f, weight));
    g.drawFittedText(fileName, Rectangle<int>(roundToInt(kColNameX), 0, roundToInt(kColNameW), roundToInt(h)),
                     Justification::centredLeft, 1, 0.85f);

    // Author / Pack
    const String ap = String(rec_.author) + " / " + String(rec_.packName);
    g.setColour(Cua::faint);
    g.setFont(Cua::css(10.5f, weight));
    g.drawFittedText(ap, Rectangle<int>(roundToInt(kColPackX), 0, roundToInt(kColPackW), roundToInt(h)),
                     Justification::centredLeft, 1, 0.85f);

    // Folder (Loops / One-Shots)
    g.setColour(Cua::dim);
    g.setFont(Cua::css(9.5f, weight));
    g.drawText(String(vaultz::formName(rec_.form)),
               Rectangle<float>(kColFolderX, 0.0f, kColFolderW, h), Justification::centredLeft, false);

    // Type
    g.drawFittedText(String(vaultz::categoryName(rec_.category)),
                     Rectangle<int>(roundToInt(kColTypeX), 0, roundToInt(kColTypeW), roundToInt(h)),
                     Justification::centredLeft, 1, 0.85f);

    // BPM
    g.drawText(rec_.bpm > 0.0 ? String(roundToInt(rec_.bpm)) : kDash,
               Rectangle<float>(kColBpmX, 0.0f, kColBpmW, h), Justification::centredLeft, false);

    // Key
    const bool hasKey = !rec_.musicalKey.empty();
    g.setColour((selected_ && hasKey) ? Cua::purpleHi : Cua::dim);
    g.drawText(hasKey ? String(rec_.musicalKey) : kDash,
               Rectangle<float>(kColKeyX, 0.0f, kColKeyW, h), Justification::centredLeft, false);

    // Length
    g.setColour(Cua::dim);
    g.drawText(formatDuration(rec_.durationSec),
               Rectangle<float>(kColLenX, 0.0f, kColLenW, h), Justification::centredLeft, false);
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
    if (e.x < 40) {
        if (owner_.onToggleFavorite) owner_.onToggleFavorite(rec_);
        return;
    }
    if (owner_.onSelectRow) owner_.onSelectRow(rec_);
}

void SampleTableComponent::RowComp::mouseDrag(const MouseEvent& e) {
    if (dragging_ || !canDragSample(rec_) || e.getDistanceFromDragStart() < 6) return;
    const File f(rec_.filePath);
    if (!f.existsAsFile()) return;
    dragging_ = true;
    DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
    dragging_ = false;
}

void SampleTableComponent::RowComp::mouseDoubleClick(const MouseEvent& e) {
    if (e.x >= 40 && owner_.onDoubleClickRow) owner_.onDoubleClickRow(rec_);
}

SampleTableComponent::SampleTableComponent(VaultzAudioProcessor& proc) : proc_(proc) {
    list_.setModel(this);
    list_.setRowHeight(28);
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
    const int next = (cur < 0) ? 0 : jlimit(0, static_cast<int>(rows_.size()) - 1, cur + delta);
    const auto& rec = rows_[static_cast<std::size_t>(next)];
    selectedId_ = rec.id;
    list_.scrollToEnsureRowIsOnscreen(next);
    list_.updateContent();
    if (onSelectRow) onSelectRow(rec);
}

void SampleTableComponent::paint(Graphics& g) {
    const auto hdr = getLocalBounds().toFloat().removeFromTop(26.0f);
    g.setColour(Colours::white.withAlpha(0.024f));
    g.fillRect(hdr);
    g.setColour(Cua::seam);
    g.fillRect(hdr.withTop(hdr.getBottom() - 1.0f));

    g.setColour(Cua::faint);
    g.setFont(Cua::css(9.5f, 600, 0.10f));
    g.drawText(kStarFilled, Rectangle<float>(kColStarX, 0.0f, kColStarW, 26.0f), Justification::centredLeft, false);
    g.drawText("SAMPLE", Rectangle<float>(kColNameX, 0.0f, kColNameW, 26.0f), Justification::centredLeft, false);
    g.drawText("AUTHOR / PACK", Rectangle<float>(kColPackX, 0.0f, kColPackW, 26.0f), Justification::centredLeft, false);
    g.drawText("FOLDER", Rectangle<float>(kColFolderX, 0.0f, kColFolderW, 26.0f), Justification::centredLeft, false);
    g.drawText("TYPE", Rectangle<float>(kColTypeX, 0.0f, kColTypeW, 26.0f), Justification::centredLeft, false);
    g.drawText("BPM", Rectangle<float>(kColBpmX, 0.0f, kColBpmW, 26.0f), Justification::centredLeft, false);
    g.drawText("KEY", Rectangle<float>(kColKeyX, 0.0f, kColKeyW, 26.0f), Justification::centredLeft, false);
    g.drawText("LEN", Rectangle<float>(kColLenX, 0.0f, kColLenW, 26.0f), Justification::centredLeft, false);

    if (rows_.empty()) {
        g.setColour(Cua::faint);
        g.setFont(Cua::css(11.5f, 400));
        g.drawFittedText("No matching samples. Link Splice or iCloud folders and click SCAN LIBRARY.",
                         getLocalBounds().withTrimmedTop(26).reduced(24), Justification::centred, 2, 0.9f);
    }
}

void SampleTableComponent::resized() {
    auto r = getLocalBounds();
    r.removeFromTop(26);
    list_.setBounds(r.withTrimmedTop(4));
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
    return getLocalBounds().toFloat().reduced(8.0f, 6.0f);
}

void WaveformWellComponent::tick() {
    const bool pl = proc_.uiState().playing.load(std::memory_order_relaxed);
    const float ph = proc_.uiState().playheadNorm.load(std::memory_order_relaxed);
    const auto w = proc_.waveformSnapshot();
    const std::string id = proc_.selectedSampleId();
    if (w.serial != lastSerial_ || id != lastSampleId_ || pl != lastPlaying_ || (pl && std::abs(ph - lastPlayhead_) > 0.002f)) {
        lastSerial_ = w.serial;
        lastSampleId_ = id;
        lastPlayhead_ = ph;
        lastPlaying_ = pl;
        repaint();
    }
}

void WaveformWellComponent::paint(Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    if (dropHover_) {
        g.setColour(Cua::purple.withAlpha(0.16f));
        g.fillRoundedRectangle(bounds.reduced(1.0f), 6.0f);
        g.setColour(Cua::purple);
        g.drawRoundedRectangle(bounds.reduced(1.0f), 6.0f, 1.5f);
    }

    const auto wave = proc_.waveformSnapshot();
    const float ph = proc_.uiState().playheadNorm.load(std::memory_order_relaxed);
    const bool playing = proc_.uiState().playing.load(std::memory_order_relaxed);

    if (!wave.waveHi.empty()) {
        paintStudioWaveform(g, waveRect(), wave.waveLo, wave.waveHi, wave.waveRms, ph, playing);
    } else {
        vaultz::SampleRecord rec;
        const bool hasSel = proc_.selectedSampleRecord(rec);
        const String statusMsg = proc_.auditionStatus();
        const String emptyTxt = statusMsg.isNotEmpty()
            ? statusMsg
            : (hasSel ? String("Loading waveform...") : String("Select a sample to audition · Drop folders to scan"));
        g.setColour(Cua::faint);
        g.setFont(Cua::css(10.5f, 400));
        g.drawFittedText(emptyTxt, waveRect().toNearestInt(), Justification::centred, 2, 0.9f);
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
    const double norm = jlimit(0.0, 0.999, static_cast<double>(e.position.x - wr.getX()) / jmax(1.0f, wr.getWidth()));
    proc_.seekNormalized(norm);
}

void SampleDragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    vaultz::SampleRecord rec;
    const bool hasSel = proc_.selectedSampleRecord(rec) && canDragSample(rec);

    g.setColour(dragging_ ? Cua::purpleLo : Cua::well);
    g.fillRoundedRectangle(r, 4.0f);

    // Dashed V5 border matching .drag-pad
    const float dashes[2] = { 4.0f, 3.0f };
    Path border;
    border.addRoundedRectangle(r, 4.0f);
    PathStrokeType pst(1.0f);
    Path dashed;
    pst.createDashedStroke(dashed, border, dashes, 2);
    g.setColour(hasSel ? (dragging_ ? Cua::purpleHi : Cua::edge) : Cua::seam);
    g.fillPath(dashed);

    const String txt = !hasSel ? (rec.cloudOnly ? "ICLOUD ONLY" : "DRAG SAMPLE") : "DRAG SAMPLE";
    const auto f = Cua::css(9.5f, 600, 0.08f);
    const float tw = GlyphArrangement::getStringWidth(f, txt);
    const float iconW = 8.0f;
    const float gap = 8.0f;
    const float totalW = iconW + gap + tw;
    const float startX = r.getCentreX() - totalW * 0.5f;

    // 2x3 drag grip dots
    g.setColour(hasSel ? Cua::dim : Cua::faint);
    const float gy = r.getCentreY() - 4.0f;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(startX + static_cast<float>(col) * 4.0f, gy + static_cast<float>(row) * 3.5f, 1.8f, 1.8f);

    g.setColour(hasSel ? Cua::dim : Cua::faint);
    g.setFont(f);
    g.drawText(txt, Rectangle<float>(startX + iconW + gap, r.getY(), tw + 6.0f, r.getHeight()),
               Justification::centredLeft, false);
}

void SampleDragHandle::mouseDrag(const MouseEvent& e) {
    if (dragging_ || e.getDistanceFromDragStart() < 5) return;
    vaultz::SampleRecord rec;
    if (!proc_.selectedSampleRecord(rec) || !canDragSample(rec)) return;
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
        l.setFont(Cua::css(9.5f, 600, 0.10f));
        l.setColour(Label::textColourId, Cua::faint);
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
        ed->setFont(Cua::css(11.0f, 400));
        ed->setJustification(Justification::centredLeft);
        ed->setIndents(8, 5);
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

    saveSampleBtn_.getProperties().set("primary", true);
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
    g.setColour(Colours::black.withAlpha(0.68f));
    g.fillRect(getLocalBounds());

    const auto d = dialogRect().toFloat();
    g.setGradientFill(ColourGradient(Cua::deckTop, 0.0f, d.getY(), Cua::deckBot, 0.0f, d.getBottom(), false));
    g.fillRoundedRectangle(d, 8.0f);
    g.setColour(Cua::edge);
    g.drawRoundedRectangle(d.reduced(0.5f), 8.0f, 1.0f);

    Cua::studio::paintModuleTitle(g, "Re-Tag Sample / Pack", d.getX() + 18.0f, d.getY() + 14.0f, 20.0f);
    g.setColour(Cua::faint);
    g.setFont(Cua::css(10.5f, 400));
    g.drawFittedText(String(target_.displayName + target_.extension),
                     Rectangle<int>(roundToInt(d.getX() + 18), roundToInt(d.getY() + 36), roundToInt(d.getWidth() - 36), 18),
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
        l.setFont(Cua::css(9.5f, 600, 0.10f));
        l.setColour(Label::textColourId, Cua::faint);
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
    destEdit_.setFont(Cua::css(10.5f, 400));
    destEdit_.setIndents(8, 5);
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

    previewLbl_.setFont(Cua::css(9.5f, 400));
    previewLbl_.setColour(Label::textColourId, Cua::faint);
    addAndMakeVisible(previewLbl_);

    statusLbl_.setFont(Cua::css(10.5f, 500));
    statusLbl_.setColour(Label::textColourId, Cua::ink);
    addAndMakeVisible(statusLbl_);

    exportBtn_.getProperties().set("primary", true);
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
    if (defaultScope == 2 && !selectedPack.empty()) scopeBox_.setSelectedId(3, dontSendNotification);
    else if (defaultScope == 0) scopeBox_.setSelectedId(1, dontSendNotification);
    else scopeBox_.setSelectedId(2, dontSendNotification);

    statusLbl_.setText({}, dontSendNotification);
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
    const int scopeIdx = scopeBox_.getSelectedId() - 1;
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
    g.setColour(Colours::black.withAlpha(0.68f));
    g.fillRect(getLocalBounds());

    const auto d = dialogRect().toFloat();
    g.setGradientFill(ColourGradient(Cua::deckTop, 0.0f, d.getY(), Cua::deckBot, 0.0f, d.getBottom(), false));
    g.fillRoundedRectangle(d, 8.0f);
    g.setColour(Cua::edge);
    g.drawRoundedRectangle(d.reduced(0.5f), 8.0f, 1.0f);

    Cua::studio::paintModuleTitle(g, "Export Organized Sample Folders", d.getX() + 18.0f, d.getY() + 14.0f, 20.0f);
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
      authorList_("Author", false),
      packList_("Pack / Pack Type", false),
      formList_("Loops / One-Shots", true),
      categoryList_("Sample Type", true),
      sampleTable_(p),
      keyChoice_("key", { "Key: All" }),
      bpmChoice_("bpm", { "All BPM", "< 100", String::fromUTF8("100\xe2\x80\x93" "120"),
                          String::fromUTF8("120\xe2\x80\x93" "132"), String::fromUTF8("132\xe2\x80\x93" "150"), "150+" }),
      sortChoice_("sort", { "Name", "Author", "Pack", "Type", "BPM", "Length", "Favorites" }),
      waveformView_(p),
      loopTabs_(p.apvts, VzIds::loopMode, StringArray { "Auto", "Loop", "1-Shot" }, true),
      dragHandle_(p),
      leds_(p.outLevel),
      exportOverlay_(p) {
    setWantsKeyboardFocus(true);
    Cua::addListener(this);
    proc_.libraryChanged.addChangeListener(this);
    proc_.waveformChanged.addChangeListener(this);

    // ---- Header ----
    searchEditor_.getProperties().set("search", true);
    searchEditor_.setFont(Cua::css(10.0f, 400, 0.06f));
    searchEditor_.setTextToShowWhenEmpty("SEARCH SAMPLES, PACKS, BPM, KEY", Cua::faint);
    searchEditor_.setIndents(34, 7);
    searchEditor_.onTextChange = [this] {
        filter_.searchQuery = searchEditor_.getText().toStdString();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    searchEditor_.onEscapeKey = [this] {
        searchEditor_.clear();
        grabKeyboardFocus();
    };
    addAndMakeVisible(searchEditor_);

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

    addAndMakeVisible(finishPicker_);

    // ---- Visual stage: 4-column browser ----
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
    for (Component* c : std::initializer_list<Component*> { &authorList_, &packList_, &formList_, &categoryList_ })
        addAndMakeVisible(c);

    // ---- Visual stage: Sample table ----
    sampleTable_.onSelectRow = [this](const vaultz::SampleRecord& rec) {
        const bool autoPlay = proc_.apvts.getRawParameterValue(VzIds::autoPlay)->load() > 0.5f;
        proc_.selectSample(rec.id, autoPlay);
        sampleTable_.setSelectedId(rec.id);
        refreshTelemetry();
        dragHandle_.repaint();
    };
    sampleTable_.onDoubleClickRow = [this](const vaultz::SampleRecord& rec) {
        if (rec.id == proc_.selectedSampleId() && proc_.isPreviewPlaying()) {
            proc_.stopPreview();
        } else {
            proc_.selectSample(rec.id, true);
            sampleTable_.setSelectedId(rec.id);
            refreshTelemetry();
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

    // ---- Control Deck Module 1: Sources & Filters ----
    scanBtn_.getProperties().set("primary", true);
    scanBtn_.setToggleState(true, dontSendNotification);
    scanBtn_.setTooltip("Scan configured Splice, iCloud Drive, and custom folders.");
    scanBtn_.onClick = [this] {
        if (proc_.isScanning()) proc_.cancelScan();
        else proc_.startScan();
    };
    addAndMakeVisible(scanBtn_);

    spliceBtn_.setTooltip("Link or inspect your Splice Sounds folder (~/Splice/Sounds).");
    spliceBtn_.onClick = [this] { handleSpliceShortcut(); };
    addAndMakeVisible(spliceBtn_);

    icloudBtn_.setTooltip("Link or pick a folder inside iCloud Drive.");
    icloudBtn_.onClick = [this] { handleICloudShortcut(); };
    addAndMakeVisible(icloudBtn_);

    keyChoice_.box.setTooltip("Filter samples by musical key.");
    keyChoice_.box.onChange = [this] {
        if (syncingCombos_) return;
        const int id = keyChoice_.box.getSelectedId();
        filter_.keyFilter = id <= 1 ? "" : keyChoice_.box.getText().fromFirstOccurrenceOf("Key: ", false, true).toStdString();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    bpmChoice_.box.setTooltip("Filter samples by BPM range.");
    bpmChoice_.box.setSelectedId(1, dontSendNotification);
    bpmChoice_.box.onChange = [this] {
        if (syncingCombos_) return;
        filter_.bpmRangeIdx = jmax(0, bpmChoice_.box.getSelectedId() - 1);
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    sortChoice_.box.setTooltip("Sort matching samples.");
    sortChoice_.box.setSelectedId(1, dontSendNotification);
    sortChoice_.box.onChange = [this] {
        if (syncingCombos_) return;
        filter_.sortBy = static_cast<vaultz::SortBy>(jmax(0, sortChoice_.box.getSelectedId() - 1));
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    for (Component* c : std::initializer_list<Component*> { &keyChoice_, &bpmChoice_, &sortChoice_ })
        addAndMakeVisible(c);

    // ---- Control Deck Module 2: Audition Waveform ----
    addAndMakeVisible(waveformView_);

    // ---- Control Deck Module 3: Audition ----
    auto& s = proc_.apvts;
    dawSyncBtn_.attach(s, VzIds::dawSync);
    dawSyncBtn_.setTooltip("Sync loop audition speed to DAW BPM.");
    loopTabs_.setTooltip("Loop playback mode.");
    pitchKnob_.attach(s, VzIds::pitch);
    pitchKnob_.slider.setTooltip("Transpose auditioned samples (-12 to +12 semitones).");
    gainKnob_.attach(s, VzIds::auditionGain);
    gainKnob_.slider.setTooltip("Sample audition preview level.");

    playBtn_.getProperties().set("primary", true);
    playBtn_.setToggleState(true, dontSendNotification);
    playBtn_.setTooltip("Play or stop previewing the selected sample (Space).");
    playBtn_.onClick = [this] { proc_.togglePlay(); };

    revealBtn_.setTooltip("Reveal the selected sample in Finder (also downloads iCloud placeholders).");
    revealBtn_.onClick = [this] {
        vaultz::SampleRecord rec;
        if (proc_.selectedSampleRecord(rec)) revealInFinder(rec);
    };
    dragHandle_.setTooltip("Drag the selected sample straight into your DAW.");

    for (Component* c : std::initializer_list<Component*> { &dawSyncBtn_, &loopTabs_, &pitchKnob_, &gainKnob_,
                                                            &playBtn_, &revealBtn_, &dragHandle_ })
        addAndMakeVisible(c);

    // ---- Footer ----
    bypassBtn_.attach(s, VzIds::bypass);
    bypassBtn_.setTooltip("Bypass VAULTZ sample audition output.");
    targetBpmField_.attach(s, VzIds::targetBpm);
    targetBpmField_.slider.textFromValueFunction = [](double v) { return String(v, 1); };
    targetBpmField_.slider.updateText();
    targetBpmField_.slider.setTooltip("Manual audition BPM when DAW Sync is off.");
    outputField_.attach(s, VzIds::output);
    outputField_.slider.setTooltip("Master audition output trim.");

    for (Component* c : std::initializer_list<Component*> { &bypassBtn_, &targetBpmField_, &outputField_, &leds_ })
        addAndMakeVisible(c);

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

    setLookAndFeel(&laf_); // after all children exist so every control picks up the V5 LookAndFeel
    setSize(kWidth, kHeight);

    filter_ = proc_.currentFilterState();
    refreshLibraryView();
    timerCallback();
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
    laf_.applyColours();
    Cua::refreshTree(*this);
}

void VaultzPanel::changeListenerCallback(ChangeBroadcaster* src) {
    if (src == &proc_.libraryChanged) {
        filter_ = proc_.currentFilterState();
        refreshLibraryView();
    } else if (src == &proc_.waveformChanged) {
        refreshTelemetry();
        waveformView_.repaint();
    }
}

void VaultzPanel::refreshTelemetry() {
    String waveTxt;
    vaultz::SampleRecord selRec;
    if (proc_.selectedSampleRecord(selRec)) {
        waveTxt = String(selRec.displayName) + String(selRec.extension);
        if (selRec.bpm > 0.0) waveTxt += kDot + String(roundToInt(selRec.bpm)) + " BPM";
        if (!selRec.musicalKey.empty()) waveTxt += kDot + String(selRec.musicalKey);
    }
    if (waveTxt != waveTelemetryText_) {
        waveTelemetryText_ = waveTxt;
        repaint(waveTelemetryRect_);
    }

    String footTxt;
    if (proc_.isScanning()) {
        footTxt = "SCANNING " + formatWithCommas(proc_.scanProgress().filesDiscovered) + " FILES";
    } else {
        footTxt = String(proc_.activeTargetBpm(), 1) + " BPM" + kDot
                + formatWithCommas(totalLibraryCount_) + " SAMPLES";
    }
    if (footTxt != footerTelemetryText_) {
        footerTelemetryText_ = footTxt;
        repaint(footerTelemetryRect_);
    }
}

void VaultzPanel::timerCallback() {
    const bool playing = proc_.isPreviewPlaying();
    const String playLbl = playing ? "Stop" : "Play";
    if (playBtn_.getButtonText() != playLbl) playBtn_.setButtonText(playLbl);

    const bool dawSync = proc_.apvts.getRawParameterValue(VzIds::dawSync)->load() > 0.5f;
    targetBpmField_.setEnabled(!dawSync);

    const bool scanning = proc_.isScanning();
    const String scanLbl = scanning ? "Cancel" : "Scan Library";
    if (scanBtn_.getButtonText() != scanLbl) scanBtn_.setButtonText(scanLbl);
    scanBtn_.setToggleState(!scanning, dontSendNotification);

    vaultz::SampleRecord selRec;
    const bool hasSel = proc_.selectedSampleRecord(selRec);
    editTagsBtn_.setEnabled(hasSel);
    revealBtn_.setEnabled(hasSel);

    refreshTelemetry();
    waveformView_.tick();
    if (exportOverlay_.isVisible()) exportOverlay_.refreshProgress();
}

void VaultzPanel::refreshLibraryView() {
    std::vector<vaultz::FacetItem> authors, packs, forms, cats;
    std::vector<std::string> packTypes, keys;
    proc_.queryLibrary(filter_, authors, packs, forms, cats, visibleRows_, packTypes, keys,
                       totalLibraryCount_, totalAuthors_, totalPacks_);

    authorList_.setItems(std::move(authors), String(filter_.selectedAuthor), -1, formatWithCommas(totalLibraryCount_));
    packList_.setItems(std::move(packs), String(filter_.selectedPack));
    formList_.setItems(std::move(forms), {}, filter_.formFilter);
    categoryList_.setItems(std::move(cats), {}, filter_.categoryFilter);

    // Sync Splice & iCloud source buttons + per-source counts
    const auto srcs = proc_.getSources();
    const auto counts = proc_.getSourceCounts();
    const auto spDir = VaultzAudioProcessor::defaultSpliceDir();
    const auto icDir = VaultzAudioProcessor::defaultICloudDir();
    bool hasSp = false, hasIc = false;
    int spCount = 0, icCount = 0;
    for (std::size_t i = 0; i < srcs.size(); ++i) {
        const auto& s = srcs[i];
        const int c = i < counts.size() ? counts[i] : 0;
        if (s.label == "Splice" || s.path == spDir.getFullPathName().toStdString()) {
            hasSp = true;
            spCount += c;
        }
        if (s.label.find("iCloud") != std::string::npos || s.path.find("CloudDocs") != std::string::npos
            || s.path == icDir.getFullPathName().toStdString()) {
            hasIc = true;
            icCount += c;
        }
    }
    spliceBtn_.setToggleState(hasSp, dontSendNotification);
    spliceBtn_.setButtonText(spCount > 0 ? ("Splice (" + formatCompactCount(spCount) + ")") : "Splice");
    icloudBtn_.setToggleState(hasIc, dontSendNotification);
    icloudBtn_.setButtonText(icCount > 0 ? ("iCloud (" + formatCompactCount(icCount) + ")") : "iCloud");

    syncingCombos_ = true;
    keyChoice_.box.clear(dontSendNotification);
    keyChoice_.box.addItem("Key: All", 1);
    int kId = 2, selK = 1;
    for (const auto& k : keys) {
        keyChoice_.box.addItem("Key: " + String(k), kId);
        if (k == filter_.keyFilter) selK = kId;
        ++kId;
    }
    keyChoice_.box.setSelectedId(selK, dontSendNotification);

    bpmChoice_.box.setSelectedId(filter_.bpmRangeIdx + 1, dontSendNotification);
    sortChoice_.box.setSelectedId(static_cast<int>(filter_.sortBy) + 1, dontSendNotification);
    favFilterBtn_.setToggleState(filter_.favoritesOnly, dontSendNotification);
    syncingCombos_ = false;

    sampleTable_.setRows(visibleRows_, proc_.selectedSampleId());
    dragHandle_.repaint();
    waveformView_.repaint();
    refreshTelemetry();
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
        if (dir.isDirectory()) added |= proc_.addSourceFolder(dir);
    }
    if (added) proc_.startScan();
}

void VaultzPanel::paint(Graphics& g) {
    chrome_.paint(g, getLocalBounds(), [this](Graphics& g) {
        Cua::studio::paintChassis(g, getLocalBounds(), kDeckY);
        Cua::studio::paintBrand(g, "VAULTZ");
        paintVaultzTileIcon(g, Rectangle<float>(16.0f, 12.0f, 24.0f, 24.0f));

        // Visual stage apertures
        paintVaultzAperture(g, browserAperture_.toFloat());
        g.setColour(Cua::seam);
        g.fillRect(298.0f, 61.0f, 1.0f, 174.0f);
        g.fillRect(580.0f, 61.0f, 1.0f, 174.0f);
        g.fillRect(862.0f, 61.0f, 1.0f, 174.0f);

        paintVaultzAperture(g, tableAperture_.toFloat());

        // Control deck titles, seams, and waveform display well
        Cua::studio::paintModuleTitle(g, "Sources & Filters", 16.0f, 535.0f, 24.0f);
        Cua::studio::paintSeam(g, Rectangle<float>(304.0f, 539.0f, 2.0f, 141.0f));
        Cua::studio::paintModuleTitle(g, "Audition Waveform", 322.0f, 535.0f, 24.0f);
        Cua::paintDisplayWell(g, waveWellRect_.toFloat());
        Cua::studio::paintSeam(g, Rectangle<float>(790.0f, 539.0f, 2.0f, 141.0f));
        Cua::studio::paintModuleTitle(g, "Audition", 808.0f, 535.0f, 24.0f);

        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });

    Cua::studio::paintTelemetry(g, waveTelemetryText_, waveTelemetryRect_.toFloat(), Justification::centredRight, false);
    Cua::studio::paintTelemetry(g, footerTelemetryText_, footerTelemetryRect_.toFloat(), Justification::centredLeft, true);
}

void VaultzPanel::resized() {
    // Header
    searchEditor_.setBounds(311, 10, 312, 28);
    favFilterBtn_.setBounds(831, 10, 45, 28);
    editTagsBtn_.setBounds(884, 10, 66, 28);
    exportBtn_.setBounds(958, 10, 69, 28);
    finishPicker_.setBounds(cua::FinishPicker::headerBounds(getWidth()));

    // Visual stage
    browserAperture_ = { 16, 60, 1128, 176 };
    authorList_.setBounds(17, 61, 281, 174);
    packList_.setBounds(299, 61, 281, 174);
    formList_.setBounds(581, 61, 281, 174);
    categoryList_.setBounds(863, 61, 280, 174);

    tableAperture_ = { 16, 248, 1128, 262 };
    sampleTable_.setBounds(17, 249, 1126, 260);

    // Control deck module 1: Sources & Filters
    scanBtn_.setBounds(182, 535, 106, 24);
    spliceBtn_.setBounds(16, 600, 133, 24);
    icloudBtn_.setBounds(155, 600, 133, 24);
    keyChoice_.setBounds(16, 632, 87, 24);
    bpmChoice_.setBounds(109, 632, 87, 24);
    sortChoice_.setBounds(201, 632, 87, 24);

    // Control deck module 2: Audition Waveform
    waveTelemetryRect_ = { 455, 535, 319, 24 };
    waveWellRect_ = { 322, 571, 452, 113 };
    waveformView_.setBounds(waveWellRect_.reduced(1));

    // Control deck module 3: Audition
    dawSyncBtn_.setBounds(872, 535, 54, 24);
    loopTabs_.setBounds(987, 535, 157, 24);
    pitchKnob_.setBounds(804, 589, 54, 78);
    gainKnob_.setBounds(862, 589, 54, 78);
    playBtn_.setBounds(924, 599, 107, 24);
    revealBtn_.setBounds(1037, 599, 107, 24);
    dragHandle_.setBounds(924, 629, 220, 28);

    // Footer
    cua::ui::layoutFooter(*this, { &bypassBtn_ }, { &targetBpmField_, &outputField_ }, &leds_);
    footerTelemetryRect_ = { bypassBtn_.getRight() + 8, bypassBtn_.getY(), 380, 24 };

    // Overlays
    editTagsOverlay_.setBounds(getLocalBounds());
    exportOverlay_.setBounds(getLocalBounds());
}

// ============================================================================
// VaultzEditor (scaling shell)
// ============================================================================

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960;

Rectangle<int> defaultEditorSize() {
    const double aspect = static_cast<double>(VaultzPanel::kWidth) / VaultzPanel::kHeight;
    auto area = Rectangle<int>(0, 0, 1600, 1000);
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userBounds.getWidth() > 0 && d->userBounds.getHeight() > 0) area = d->userBounds.toNearestInt();
    int h = roundToInt(area.getHeight() * 0.93), w = roundToInt(h * aspect);
    if (w > area.getWidth() * 0.94) { w = roundToInt(area.getWidth() * 0.94); h = roundToInt(w / aspect); }
    if (w < VaultzPanel::kWidth && VaultzPanel::kWidth <= area.getWidth() && VaultzPanel::kHeight <= area.getHeight()) {
        w = VaultzPanel::kWidth;
        h = VaultzPanel::kHeight;
    }
    w = jmax(kMinW, w);
    return { w, cua::heightFor(w, VaultzPanel::kWidth, VaultzPanel::kHeight) };
}
} // namespace

VaultzEditor::VaultzEditor(VaultzAudioProcessor& p)
    : AudioProcessorEditor(p), proc_(p), panel_(p), licenseOverlay_("vaultz", "VAULTZ") {
    addAndMakeVisible(panel_);
#if !defined(VAULTZ_SNAPSHOT_BUILD)
    addChildComponent(licenseOverlay_);
    licenseOverlay_.refresh(true);
#endif

    auto size = defaultEditorSize();
    const int savedW = static_cast<int>(proc_.apvts.state.getProperty(kUiWidth, 0));
    const int savedH = static_cast<int>(proc_.apvts.state.getProperty(kUiHeight, 0));
    if (savedW >= kMinW && savedH > 0) {
        size = { savedW, cua::heightFor(savedW, VaultzPanel::kWidth, VaultzPanel::kHeight) };
    }
    cua::lockAspect(*this, VaultzPanel::kWidth, VaultzPanel::kHeight, kMinW);
    setSize(size.getWidth(), size.getHeight());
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
