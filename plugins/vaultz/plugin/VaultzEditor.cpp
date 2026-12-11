#include "VaultzEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"
#include "SampleClassifier.h"

#include <algorithm>
#include <cmath>

using namespace juce;
using namespace vaultz::ui;

namespace {

constexpr float kTextX = 17.0f;                       // the header logo's left edge
constexpr int kHeadH = 26, kRowH = 24;                // column heads and rows of the browser
constexpr int kFacetY = 99, kTableY = 271;            // panel y of the facet columns and the table
constexpr int kStageBottom = 490;
const String kDot = String::fromUTF8(" \xc2\xb7 ");
const String kDash = String::fromUTF8("\xe2\x80\x94");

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

Font headFont() { return v6::sans(10.5f, 500, 0.08f); }
Font numberFont() { return v6::mono(11); }

// one line, cut with an ellipsis instead of squeezed
void line(Graphics& g, const String& s, float x, float w, float h, const Font& f, Colour c, Justification j = Justification::centredLeft) {
    g.setFont(f);
    g.setColour(c);
    g.drawText(s, Rectangle<float>(x, 0, w, h), j, true);
}

void columnHeadBg(Graphics& g, int width) {
    g.setColour(v6::col::white(0.022f));
    g.fillRect(0, 0, width, kHeadH - 1);
    g.setColour(v6::col::line);
    g.fillRect(0, kHeadH - 1, width, 1);
}

void selectedRow(Graphics& g, Rectangle<float> r) {
    g.setGradientFill(ColourGradient(v6::col::cryoA(0.20f), r.getX(), 0, v6::col::cryoA(0.06f), r.getRight(), 0, false));
    g.fillRect(r);
    g.setColour(v6::col::cryo);
    g.fillRect(r.withWidth(2.0f));
}

void styleList(ListBox& list) {
    list.setRowHeight(kRowH);
    list.setColour(ListBox::backgroundColourId, Colours::transparentBlack);
    list.setColour(ListBox::outlineColourId, Colours::transparentBlack);
    list.getViewport()->setScrollBarsShown(true, false);
    list.getViewport()->setScrollBarThickness(8);
}

void styleCaption(Label& l, const String& t) {
    l.setText(t, dontSendNotification);
    l.setFont(headFont());
    l.setColour(Label::textColourId, v6::col::ink2);
    l.setJustificationType(Justification::centredLeft);
    l.setBorderSize({});
}

void paintDialog(Graphics& g, Rectangle<int> bounds, Rectangle<float> d, const String& title) {
    g.setColour(v6::col::black(0.68f));
    g.fillRect(bounds);
    v6::roundedFill(g, d, 8.0f, Colour(0xff10131a), v6::col::deck);
    v6::panelBorder(g, d);
    v6::text(g, title, { d.getX() + 20, d.getY() + 14, d.getWidth() - 40, 20 }, v6::sans(14, 600, 0.04f), v6::col::ink1, Justification::centredLeft);
}

} // namespace

// ============================================================================
// FacetListComponent
// ============================================================================

FacetListComponent::FacetListComponent(const String& headerTitle, bool useEnumSelection)
    : title_(headerTitle), useEnum_(useEnumSelection) {
    list_.setModel(this);
    styleList(list_);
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
    columnHeadBg(g, getWidth());
    const float w = (float) getWidth();
    line(g, title_.toUpperCase(), kTextX, w - kTextX - 70, kHeadH, headFont(), v6::col::ink2);
    line(g, headerCount_, w - 70, 56, kHeadH, numberFont(), v6::col::ink3, Justification::centredRight);
}

void FacetListComponent::resized() {
    list_.setBounds(getLocalBounds().withTrimmedTop(kHeadH));
}

void FacetListComponent::paintListBoxItem(int rowNumber, Graphics& g, int width, int height, bool) {
    if (!isPositiveAndBelow(rowNumber, static_cast<int>(items_.size()))) return;
    const auto& item = items_[static_cast<std::size_t>(rowNumber)];
    const auto r = Rectangle<int>(width, height).toFloat();

    bool isSel = false;
    if (useEnum_) {
        isSel = (item.enumId == selectedEnum_);
    } else {
        isSel = (rowNumber == 0 && selectedName_.isEmpty()) || (selectedName_ == String(item.name));
    }
    if (isSel) selectedRow(g, r);

    line(g, String(item.name), kTextX, r.getWidth() - kTextX - 74, r.getHeight(), v6::sans(12, isSel ? 500 : 400), isSel ? v6::col::ink1 : v6::col::ink2);
    // counts line up with the one in the head whether or not the list scrolls
    line(g, formatWithCommas(item.count), (float) getWidth() - 70, 56, r.getHeight(), numberFont(), isSel ? v6::col::cryoHi : v6::col::ink3,
         Justification::centredRight);
}

void FacetListComponent::listBoxItemClicked(int row, const MouseEvent&) {
    if (!isPositiveAndBelow(row, static_cast<int>(items_.size()))) return;
    if (onSelect) onSelect(row, items_[static_cast<std::size_t>(row)]);
}

// ============================================================================
// SampleTableComponent
// ============================================================================

namespace {
constexpr float kColStarX   = kTextX;
constexpr float kColNameX   = 45.0f,   kColNameW   = 290.0f;
constexpr float kColPackX   = 351.0f,  kColPackW   = 236.0f;
constexpr float kColFolderX = 603.0f,  kColFolderW = 68.0f;
constexpr float kColTypeX   = 687.0f,  kColTypeW   = 218.0f;
constexpr float kColBpmX    = 921.0f,  kColBpmW    = 56.0f;
constexpr float kColKeyX    = 993.0f,  kColKeyW    = 56.0f;
constexpr float kColLenX    = 1065.0f, kColLenW    = 76.0f;

// filled or outlined five-point star (Plex has none)
void star(Graphics& g, float x, float cy, bool filled, Colour c) {
    Path p;
    p.addStar({ x + 5.5f, cy }, 5, 2.4f, 5.5f);
    g.setColour(c);
    if (filled) g.fillPath(p); else g.strokePath(p, PathStrokeType(1.0f));
}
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
        selectedRow(g, r);
    } else if (hover_) {
        g.setColour(v6::col::white(0.035f));
        g.fillRect(r);
    }
    g.setColour(v6::col::white(0.032f));
    g.fillRect(0.0f, h - 1.0f, r.getWidth(), 1.0f);

    star(g, kColStarX, h * 0.5f, rec_.favorite, rec_.favorite ? v6::col::cryo : hover_ ? v6::col::ink2 : v6::col::ink4);

    const auto text = v6::sans(12), number = numberFont();
    const auto dim = selected_ ? v6::col::ink1 : v6::col::ink2;
    line(g, String(rec_.displayName) + String(rec_.extension), kColNameX, kColNameW, h, v6::sans(12, 500),
         selected_ ? v6::col::ink1 : rec_.cloudOnly ? v6::col::ink3 : Colour(0xffc4cddb));
    line(g, String(rec_.author) + " / " + String(rec_.packName), kColPackX, kColPackW, h, text, selected_ ? v6::col::ink2 : v6::col::ink3);
    line(g, String(vaultz::formName(rec_.form)), kColFolderX, kColFolderW, h, text, dim);
    String type = vaultz::categoryName(rec_.category);
    for (std::size_t i = 0; i < rec_.subTypes.size(); ++i) type += (i == 0 ? kDot : String(", ")) + String(rec_.subTypes[i]);
    line(g, type, kColTypeX, kColTypeW, h, text, dim);

    const bool hasBpm = rec_.bpm > 0.0, hasKey = !rec_.musicalKey.empty();
    line(g, hasBpm ? String(roundToInt(rec_.bpm)) : kDash, kColBpmX, kColBpmW, h, number, hasBpm ? dim : v6::col::ink4);
    line(g, hasKey ? String(rec_.musicalKey) : kDash, kColKeyX, kColKeyW, h, number, !hasKey ? v6::col::ink4 : selected_ ? v6::col::cryoHi : dim);
    line(g, formatDuration(rec_.durationSec), kColLenX, kColLenW, h, number, dim);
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
    styleList(list_);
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
    columnHeadBg(g, getWidth());
    star(g, kColStarX, kHeadH * 0.5f, true, v6::col::ink3);
    for (const auto& [x, label] : { std::pair { kColNameX, "SAMPLE" }, { kColPackX, "AUTHOR / PACK" }, { kColFolderX, "FOLDER" },
                                    { kColTypeX, "TYPE / SUBTYPE" }, { kColBpmX, "BPM" }, { kColKeyX, "KEY" }, { kColLenX, "LEN" } })
        line(g, label, x, 160, kHeadH, headFont(), v6::col::ink2);

    if (rows_.empty())
        v6::text(g, "No matching samples. Link Splice or iCloud folders and click SCAN LIBRARY.",
                 getLocalBounds().withTrimmedTop(kHeadH).toFloat(), v6::sans(12), v6::col::ink3);
}

void SampleTableComponent::resized() {
    list_.setBounds(getLocalBounds().withTrimmedTop(kHeadH));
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

WaveformWellComponent::WaveformWellComponent(VaultzAudioProcessor& proc) : proc_(proc) { reload(); }

Rectangle<float> WaveformWellComponent::waveRect() const {
    return getLocalBounds().toFloat().reduced(8.0f, 6.0f);
}

float WaveformWellComponent::playheadX() const {
    const auto r = waveRect();
    return r.getX() + jlimit(0.0f, 1.0f, playhead_) * r.getWidth();
}

void WaveformWellComponent::reload() {
    auto w = proc_.waveformSnapshot();
    if (w.serial != wave_.serial) {
        wave_ = std::move(w);
        layerScale_ = 0.0f; // redraw the cached layers
    }
    playhead_ = proc_.uiState().playheadNorm.load(std::memory_order_relaxed);
    repaint();
}

void WaveformWellComponent::tick() {
    const float ph = proc_.uiState().playheadNorm.load(std::memory_order_relaxed);
    if (std::abs(ph - playhead_) * waveRect().getWidth() < 0.5f) return;
    const float from = playheadX();
    playhead_ = ph;
    const float to = playheadX();
    // only the strip the playhead crossed (and its glow)
    repaint(Rectangle<float>::leftTopRightBottom(jmin(from, to) - 5, 0, jmax(from, to) + 5, (float) getHeight()).getSmallestIntegerContainer());
}

void WaveformWellComponent::renderLayers(float scale) {
    layerScale_ = scale;
    for (auto* img : { &idle_, &lit_ }) {
        *img = Image(Image::ARGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), true);
        Graphics g(*img);
        g.addTransform(AffineTransform::scale(scale));
        paintWaveform(g, waveRect(), wave_.waveLo, wave_.waveHi, wave_.waveRms, img == &lit_);
    }
}

void WaveformWellComponent::paint(Graphics& g) {
    const auto box = getLocalBounds().toFloat(); // .pb
    g.setColour(dropHover_ ? v6::col::cryoA(0.16f) : v6::col::well);
    g.fillRoundedRectangle(box, 5.0f);

    const auto wr = waveRect();
    g.setColour(v6::col::white(0.032f));
    for (int i = 1; i < 4; ++i) g.fillRect(std::round(wr.getX() + wr.getWidth() * (float) i / 4.0f), 1.0f, 1.0f, box.getHeight() - 2.0f);

    if (!wave_.waveHi.empty()) {
        g.setColour(v6::col::white(0.055f));
        g.fillRect(1.0f, std::round(wr.getCentreY()), box.getWidth() - 2.0f, 1.0f);
        const float scale = jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        if (std::abs(scale - layerScale_) > 1e-3f) renderLayers(scale);
        const auto toBox = AffineTransform::scale(1.0f / layerScale_);
        const bool showHead = playhead_ > 0.001f || proc_.uiState().playing.load(std::memory_order_relaxed);
        const float x = showHead ? playheadX() : 0.0f;
        g.setOpacity(1.0f);
        for (const bool played : { false, true }) {
            Graphics::ScopedSaveState ss(g);
            const int split = roundToInt(x);
            if (g.reduceClipRegion(played ? Rectangle<int>(0, 0, split, getHeight()) : Rectangle<int>(split, 0, getWidth() - split, getHeight())))
                g.drawImageTransformed(played ? lit_ : idle_, toBox);
        }
        if (showHead) {
            g.setColour(v6::col::cryoA(0.22f));
            g.fillRect(x - 2.5f, 2.0f, 5.0f, box.getHeight() - 4.0f);
            g.setColour(v6::col::ink1);
            g.fillRect(x - 0.75f, 2.0f, 1.5f, box.getHeight() - 4.0f);
        }
    } else {
        vaultz::SampleRecord rec;
        const String statusMsg = proc_.auditionStatus();
        const String emptyTxt = statusMsg.isNotEmpty() ? statusMsg
                              : proc_.selectedSampleRecord(rec) ? String("Loading waveform...")
                                                                : "Select a sample to audition" + kDot + "Drop folders to scan";
        v6::text(g, emptyTxt, wr, v6::sans(12), v6::col::ink3);
    }
    g.setColour(dropHover_ ? v6::col::cryo : v6::col::white(0.08f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.5f, 1.0f);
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

    g.setColour(dragging_ ? v6::col::cryoA(0.16f) : Colour(0xff07080b));
    g.fillRoundedRectangle(r, 5.0f);
    Path border, dashed;
    border.addRoundedRectangle(r, 5.0f);
    const float dashes[2] = { 4.0f, 3.0f };
    PathStrokeType(1.0f).createDashedStroke(dashed, border, dashes, 2);
    g.setColour(dragging_ ? v6::col::cryo : v6::col::white(hasSel ? 0.22f : 0.10f));
    g.fillPath(dashed);

    const String txt = !hasSel && rec.cloudOnly ? "ICLOUD ONLY" : "DRAG SAMPLE";
    const auto f = VaultzLookAndFeel::buttonFont();
    const auto ink = dragging_ ? v6::col::cryoHi : hasSel ? v6::col::ink2 : v6::col::ink3;
    const float startX = r.getCentreX() - (14.0f + v6::textWidth(f, txt)) * 0.5f;
    g.setColour(ink); // 2 x 3 grip
    for (int row = 0; row < 3; ++row)
        for (int c = 0; c < 2; ++c)
            g.fillEllipse(startX + (float) c * 4.0f, r.getCentreY() - 4.4f + (float) row * 3.5f, 1.8f, 1.8f);
    v6::text(g, txt, r.withLeft(startX + 14.0f), f, ink, Justification::centredLeft);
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
        styleCaption(l, t);
        addAndMakeVisible(l);
    };

    setupLbl(authorLbl_, "AUTHOR");
    setupLbl(packLbl_, "PACK");
    setupLbl(packTypeLbl_, "PACK TYPE");
    setupLbl(formLbl_, "FOLDER");
    setupLbl(catLbl_, "SAMPLE TYPE");
    setupLbl(subLbl_, "SUBTYPE");
    setupLbl(bpmLbl_, "BPM");
    setupLbl(keyLbl_, "KEY");

    for (auto* ed : { &authorEdit_, &packEdit_, &bpmEdit_, &keyEdit_ }) {
        ed->setFont(v6::sans(12));
        ed->setJustification(Justification::centredLeft);
        ed->setIndents(8, 0);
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
        if (vaultz::savedCategory(i) == i) catBox_.addItem(String(vaultz::categoryName(static_cast<vaultz::SampleCategory>(i))), i + 1);
    catBox_.onChange = [this] { fillSubTypes(); };
    addAndMakeVisible(catBox_);
    addAndMakeVisible(subBox_);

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
        const auto subType = subBox_.getText().toStdString();
        ov.hasSubType = subType.size() > 0 && (ov.category != target_.category || target_.subTypes.empty() || subType != target_.subTypes.front());
        ov.subType = subType;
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
    return Rectangle<int>(0, 0, 500, 376).withCentre(getLocalBounds().getCentre());
}

void EditTagsOverlay::fillSubTypes() {
    const auto category = static_cast<vaultz::SampleCategory>(jmax(0, catBox_.getSelectedId() - 1));
    subBox_.clear(dontSendNotification);
    int id = 1;
    for (const auto& s : vaultz::subTypesFor(category)) subBox_.addItem(String(s), id++);
    if (category == target_.category && !target_.subTypes.empty()) subBox_.setText(String(target_.subTypes.front()), dontSendNotification);
    else subBox_.setSelectedId(1, dontSendNotification);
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
    fillSubTypes();
    bpmEdit_.setText(rec.bpm > 0.0 ? String(rec.bpm, 1) : "", dontSendNotification);
    keyEdit_.setText(String(rec.musicalKey), dontSendNotification);

    setVisible(true);
    toFront(true);
    grabKeyboardFocus();
    repaint();
}

void EditTagsOverlay::paint(Graphics& g) {
    const auto d = dialogRect().toFloat();
    paintDialog(g, getLocalBounds(), d, "Re-Tag Sample / Pack");
    g.setColour(v6::col::ink3);
    g.setFont(numberFont());
    g.drawText(String(target_.displayName + target_.extension), Rectangle<float>(d.getX() + 20, d.getY() + 36, d.getWidth() - 40, 18),
               Justification::centredLeft, true);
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
    row(subLbl_, subBox_);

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
        styleCaption(l, t);
        addAndMakeVisible(l);
    };

    setupLbl(destLbl_, "DESTINATION");
    setupLbl(scopeLbl_, "SCOPE");
    setupLbl(layoutLbl_, "LAYOUT");
    setupLbl(modeLbl_, "METHOD");

    const auto defDest = File::getSpecialLocation(File::userMusicDirectory).getChildFile("VAULTZ Organized Library");
    destEdit_.setText(defDest.getFullPathName(), dontSendNotification);
    destEdit_.setFont(v6::sans(12));
    destEdit_.setJustification(Justification::centredLeft);
    destEdit_.setIndents(8, 0);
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

    layoutBox_.addItem("Author / Pack [Type] / Loops|One-Shots / Type / Subtype", 1);
    layoutBox_.addItem("Author / Pack Type / Pack / Loops|One-Shots / Type / Subtype", 2);
    layoutBox_.setSelectedId(1, dontSendNotification);
    layoutBox_.onChange = [this] { updatePreview(); };
    addAndMakeVisible(layoutBox_);

    modeBox_.addItem("Instant Hardlink (fallback Copy, zero extra disk space)", 1);
    modeBox_.addItem("Full File Copy (portable across drives)", 2);
    modeBox_.setSelectedId(1, dontSendNotification);
    addAndMakeVisible(modeBox_);

    previewLbl_.setFont(v6::sans(11));
    previewLbl_.setBorderSize({});
    previewLbl_.setColour(Label::textColourId, v6::col::ink3);
    addAndMakeVisible(previewLbl_);

    statusLbl_.setFont(v6::sans(12, 500));
    statusLbl_.setBorderSize({});
    statusLbl_.setColour(Label::textColourId, v6::col::ink1);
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
        ? "Preview: <Dest>/Toolroom/Tech House/Mark Knight/Loops/Tops/Busy/TR_MK_126_Top_01.wav"
        : "Preview: <Dest>/Toolroom/Mark Knight [Tech House]/Loops/Tops/Busy/TR_MK_126_Top_01.wav";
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
    }
}

void ExportOverlay::paint(Graphics& g) {
    paintDialog(g, getLocalBounds(), dialogRect().toFloat(), "Export Organized Sample Folders");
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

namespace {
constexpr float kDeckTextPx = 12.0f, kFooterTextPx = 11.5f; // value sizes of v6::Knob and v6::FooterBar
}

VaultzPanel::VaultzPanel(VaultzAudioProcessor& p)
    : proc_(p),
      header_("VAULTZ", v6::loadImage(CuaV6Data::vaultz96_png, CuaV6Data::vaultz96_pngSize), p.presetManager(), p.apvts, p.undo),
      authorList_("Author", false),
      packList_("Pack / Pack Type", false),
      formList_("Folder", true),
      categoryList_("Sample Type", true),
      subTypeList_("Subtype", false),
      sampleTable_(p),
      waveformView_(p),
      dragHandle_(p),
      leds_(p.outLevel),
      exportOverlay_(p) {
    setWantsKeyboardFocus(true);
    proc_.libraryChanged.addChangeListener(this);
    proc_.waveformChanged.addChangeListener(this);

    // ---- Header ----
    editTagsBtn_.setTooltip("Re-tag the selected sample or pack (Author, Pack, Type, Subtype, Loops/One-Shots).");
    editTagsBtn_.onClick = [this] {
        vaultz::SampleRecord rec;
        if (proc_.selectedSampleRecord(rec)) openTagsFor(rec);
    };
    exportBtn_.setTooltip("Export an organized copy or hardlink folder hierarchy to disk.");
    exportBtn_.onClick = [this] { openExportDialog(1); };
    for (auto* b : { &editTagsBtn_, &exportBtn_ }) b->setSize(VaultzLookAndFeel::buttonWidth(b->getButtonText()), 28);
    header_.right = { &editTagsBtn_, &exportBtn_ };
    addAndMakeVisible(header_);

    // ---- Stage: search ----
    searchEditor_.getProperties().set(kSearchField, true);
    searchEditor_.setFont(v6::sans(12));
    searchEditor_.setTextToShowWhenEmpty("Search samples, packs, BPM, key", v6::col::ink3);
    searchEditor_.setJustification(Justification::centredLeft);
    searchEditor_.setIndents(30, 0);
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

    // ---- Stage: 5-column browser ----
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
        filter_.subTypeFilter.clear();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    subTypeList_.onSelect = [this](int row, const vaultz::FacetItem& item) {
        filter_.subTypeFilter = (row == 0) ? "" : item.name;
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    for (Component* c : std::initializer_list<Component*> { &authorList_, &packList_, &formList_, &categoryList_, &subTypeList_ })
        addAndMakeVisible(c);

    // ---- Stage: sample table ----
    sampleTable_.onSelectRow = [this](const vaultz::SampleRecord& rec) {
        const bool autoPlay = proc_.apvts.getRawParameterValue(VzIds::autoPlay)->load() > 0.5f;
        proc_.selectSample(rec.id, autoPlay);
        sampleTable_.setSelectedId(rec.id);
        refreshTelemetry();
        waveformView_.reload();
        dragHandle_.repaint();
    };
    sampleTable_.onDoubleClickRow = [this](const vaultz::SampleRecord& rec) {
        if (rec.id == proc_.selectedSampleId() && proc_.isPreviewPlaying()) {
            proc_.stopPreview();
        } else {
            proc_.selectSample(rec.id, true);
            sampleTable_.setSelectedId(rec.id);
            refreshTelemetry();
            waveformView_.reload();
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

    // ---- Deck right: sources & filters ----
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

    keyBox_.setTooltip("Filter samples by musical key.");
    keyBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.keyFilter = keyBox_.getSelectedId() <= 1 ? "" : keyBox_.getText().toStdString();
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    bpmBox_.addItemList({ "All", "< 100", String::fromUTF8("100\xe2\x80\x93" "120"), String::fromUTF8("120\xe2\x80\x93" "132"),
                          String::fromUTF8("132\xe2\x80\x93" "150"), "150+" }, 1);
    bpmBox_.setTooltip("Filter samples by BPM range.");
    bpmBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.bpmRangeIdx = jmax(0, bpmBox_.getSelectedId() - 1);
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };
    sortBox_.addItemList({ "Name", "Author", "Pack", "Type", "BPM", "Length", "Favorites" }, 1);
    sortBox_.setTooltip("Sort matching samples.");
    sortBox_.onChange = [this] {
        if (syncingCombos_) return;
        filter_.sortBy = static_cast<vaultz::SortBy>(jmax(0, sortBox_.getSelectedId() - 1));
        proc_.setFilterState(filter_);
        refreshLibraryView();
    };

    // ---- Deck left: audition ----
    auto& s = proc_.apvts;
    auto* u = &proc_.undo;
    pitchKnob_.attach(s, VzIds::pitch, u);
    pitchKnob_.setTooltip("Transpose auditioned samples (-12 to +12 semitones).");
    gainKnob_.attach(s, VzIds::auditionGain, u);
    gainKnob_.setTooltip("Sample audition preview level.");
    playBtn_.setTooltip("Play or stop previewing the selected sample (Space).");
    playBtn_.onClick = [this] { proc_.togglePlay(); };
    dawSyncBtn_.attach(s, VzIds::dawSync, u);
    dawSyncBtn_.setTooltip("Sync loop audition speed to DAW BPM.");
    loopTabs_.attach(s, VzIds::loopMode, u);
    loopTabs_.setTooltip("Loop playback mode.");
    loopTabs_.setFixedWidth(273);

    // ---- Deck middle: the selected sample ----
    sampleLabel_.setFont(v6::mono(kFooterTextPx, 500));
    sampleLabel_.setColour(Label::textColourId, v6::col::ink1);
    sampleLabel_.setBorderSize({});
    sampleLabel_.setMinimumHorizontalScale(1.0f);
    sampleLabel_.setInterceptsMouseClicks(false, false);
    revealBtn_.setTooltip("Reveal the selected sample in Finder (also downloads iCloud placeholders).");
    revealBtn_.onClick = [this] {
        vaultz::SampleRecord rec;
        if (proc_.selectedSampleRecord(rec)) revealInFinder(rec);
    };
    dragHandle_.setTooltip("Drag the selected sample straight into your DAW.");

    for (auto* b : { &playBtn_, &spliceBtn_, &icloudBtn_, &scanBtn_ }) b->getProperties().set(kDotButton, true);
    for (Component* c : std::initializer_list<Component*> { &pitchKnob_, &gainKnob_, &playBtn_, &dawSyncBtn_, &loopTabs_,
                                                            &sampleLabel_, &revealBtn_, &waveformView_, &dragHandle_, &spliceBtn_, &icloudBtn_,
                                                            &scanBtn_, &keyBox_, &bpmBox_, &sortBox_ })
        addAndMakeVisible(c);
    for (Component* c : std::initializer_list<Component*> { &playBtn_, &revealBtn_, &dragHandle_, &spliceBtn_, &icloudBtn_, &scanBtn_ })
        c->setBufferedToImage(true); // the deck is redrawn under the moving playhead

    // ---- Footer ----
    bypassBtn_.attach(s, VzIds::bypass, u);
    bypassBtn_.setTooltip("Bypass VAULTZ sample audition output.");
    bypassBtn_.setSize(roundToInt(bypassBtn_.naturalWidth()), 24);
    statusLabel_.setFont(numberFont());
    statusLabel_.setColour(Label::textColourId, v6::col::ink3);
    statusLabel_.setInterceptsMouseClicks(false, false);
    statusLabel_.setSize(380, 24);
    targetBpmBar_.attach(s, VzIds::targetBpm, u);
    targetBpmBar_.valueText = [this] { return String(proc_.apvts.getRawParameterValue(VzIds::targetBpm)->load(), 1); };
    targetBpmBar_.setTooltip("Manual audition BPM when DAW Sync is off.");
    outputBar_.attach(s, VzIds::output, u);
    outputBar_.setTooltip("Master audition output trim.");
    for (auto* b : std::initializer_list<v6::FooterBar*> { &targetBpmBar_, &outputBar_ }) b->setSize(roundToInt(b->naturalWidth()), 15);
    leds_.setSize(70, 9);
    footer_.left = { &bypassBtn_, &statusLabel_ };
    footer_.right = { &targetBpmBar_, &outputBar_, &leds_ };
    addAndMakeVisible(footer_);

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

    setLookAndFeel(&laf_); // after all children exist so every control picks it up
    setSize(kWidth, kHeight);

    filter_ = proc_.currentFilterState();
    refreshLibraryView();
    timerCallback();
    vblank_.setFps(30.0);
    startTimerHz(15);
    proc_.rescanIfOutdated();
}

VaultzPanel::~VaultzPanel() {
    stopTimer();
    proc_.libraryChanged.removeChangeListener(this);
    proc_.waveformChanged.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void VaultzPanel::changeListenerCallback(ChangeBroadcaster* src) {
    if (src == &proc_.libraryChanged) {
        filter_ = proc_.currentFilterState();
        refreshLibraryView();
    } else if (src == &proc_.waveformChanged) {
        refreshTelemetry();
        waveformView_.reload();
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
    sampleLabel_.setText(waveTxt, dontSendNotification); // repaints only when it changes

    String footTxt;
    if (proc_.isScanning()) {
        footTxt = "SCANNING " + formatWithCommas(proc_.scanProgress().filesDiscovered) + " FILES";
    } else {
        footTxt = String(proc_.activeTargetBpm(), 1) + " BPM" + kDot
                + formatWithCommas(totalLibraryCount_) + " SAMPLES";
    }
    statusLabel_.setText(footTxt, dontSendNotification);
}

void VaultzPanel::tick() {
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = lastTickMs_ > 0.0 ? (float) jlimit(0.0, 0.1, (now - lastTickMs_) / 1000.0) : 1.0f;
    lastTickMs_ = now;
    leds_.step(dt);
    waveformView_.tick();
}

void VaultzPanel::timerCallback() {
    if (Time::getMillisecondCounterHiRes() - lastTickMs_ > 100.0) tick(); // the vblank stops while hidden

    const bool playing = proc_.isPreviewPlaying();
    const String playLbl = playing ? "Stop" : "Play";
    if (playBtn_.getButtonText() != playLbl) playBtn_.setButtonText(playLbl);
    playBtn_.setToggleState(playing, dontSendNotification);

    const bool dawSync = proc_.apvts.getRawParameterValue(VzIds::dawSync)->load() > 0.5f;
    if (targetBpmBar_.isEnabled() == dawSync) {
        targetBpmBar_.setEnabled(!dawSync);
        targetBpmBar_.setAlpha(dawSync ? 0.4f : 1.0f);
    }

    const bool scanning = proc_.isScanning();
    const String scanLbl = scanning ? "Cancel" : "Scan Library";
    if (scanBtn_.getButtonText() != scanLbl) scanBtn_.setButtonText(scanLbl);
    scanBtn_.setToggleState(scanning, dontSendNotification);

    vaultz::SampleRecord selRec;
    const bool hasSel = proc_.selectedSampleRecord(selRec);
    editTagsBtn_.setEnabled(hasSel);
    revealBtn_.setEnabled(hasSel);

    refreshTelemetry();
    if (exportOverlay_.isVisible()) exportOverlay_.refreshProgress();
}

void VaultzPanel::refreshLibraryView() {
    std::vector<vaultz::FacetItem> authors, packs, forms, cats, subs;
    std::vector<std::string> packTypes, keys;
    proc_.queryLibrary(filter_, authors, packs, forms, cats, subs, visibleRows_, packTypes, keys,
                       totalLibraryCount_, totalAuthors_, totalPacks_);

    authorList_.setItems(std::move(authors), String(filter_.selectedAuthor), -1, formatWithCommas(totalLibraryCount_));
    packList_.setItems(std::move(packs), String(filter_.selectedPack));
    formList_.setItems(std::move(forms), {}, filter_.formFilter);
    categoryList_.setItems(std::move(cats), {}, filter_.categoryFilter);
    subTypeList_.setItems(std::move(subs), String(filter_.subTypeFilter));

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
    keyBox_.clear(dontSendNotification);
    keyBox_.addItem("All", 1);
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
    waveformView_.reload();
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
    v6::chassis(g, getLocalBounds().toFloat());

    // stage: the HTML's well, with hairlines between the search row, the facet columns and the table
    g.setColour(v6::col::well);
    g.fillRect(1, 57, 1158, 434);
    g.setColour(v6::col::line);
    for (int y : { kFacetY - 1, kTableY - 1, kStageBottom }) g.fillRect(1, y, 1158, 1);
    for (const auto* list : { &packList_, &formList_, &categoryList_, &subTypeList_ }) g.fillRect(list->getX() - 1, kFacetY, 1, kTableY - 1 - kFacetY);

    v6::deckBg(g, { 314, 844 });
    for (const auto& [box, label] : { std::pair { &keyBox_, "KEY" }, { &bpmBox_, "BPM" }, { &sortBox_, "SORT" } })
        v6::text(g, label, box->getBounds().toFloat().withHeight(14).translated(1, -19), headFont(), v6::col::ink2, Justification::centredLeft);
}

void VaultzPanel::paintOverChildren(Graphics& g) { v6::panelBorder(g, getLocalBounds().toFloat()); }

void VaultzPanel::resized() {
    header_.setBounds(1, 1, 1158, 56);
    footer_.setBounds(1, 701, 1158, 40);

    // Stage
    const int favW = VaultzLookAndFeel::buttonWidth(favFilterBtn_.getButtonText());
    favFilterBtn_.setBounds(1143 - favW, 64, favW, 28);
    searchEditor_.setBounds(17, 64, 1143 - favW - 10 - 17, 28);
    int x = 1;
    for (auto [list, w] : { std::pair<FacetListComponent*, int> { &authorList_, 214 }, { &packList_, 262 }, { &formList_, 186 },
                            { &categoryList_, 216 }, { &subTypeList_, 281 } }) { // the last divider falls on the panel border
        list->setBounds(x, kFacetY, w - 1, kTableY - 1 - kFacetY); // 1 px divider
        x += w;
    }
    sampleTable_.setBounds(1, kTableY, 1158, kStageBottom - kTableY);

    // Deck left: UMBRA's hero position, the level knob on the same centre line, then the transport
    pitchKnob_.setBounds(21, 511, 76, 116);
    gainKnob_.setBounds(115, 516, 64, 103);
    playBtn_.setBounds(201, 534, 93, 30);
    dawSyncBtn_.setBounds(201, 574, 93, 30);
    loopTabs_.setBounds(21, 649, 273, 30);

    // Deck middle
    const int finderW = VaultzLookAndFeel::buttonWidth(revealBtn_.getButtonText());
    revealBtn_.setBounds(824 - finderW, 513, finderW, 26);
    sampleLabel_.setBounds(335, 513, 489 - finderW - 12, 26);
    waveformView_.setBounds(335, 549, 489, 94);
    dragHandle_.setBounds(335, 653, 489, 28);

    // Deck right
    spliceBtn_.setBounds(865, 523, 133, 30);
    icloudBtn_.setBounds(1006, 523, 133, 30);
    scanBtn_.setBounds(865, 563, 274, 30);
    keyBox_.setBounds(865, 636, 86, 28);
    bpmBox_.setBounds(959, 636, 86, 28);
    sortBox_.setBounds(1053, 636, 86, 28);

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
