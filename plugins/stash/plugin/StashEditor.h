#pragma once
// Stash in Studio V6 (design-system/prototype/velvet.html): shared header, deck and footer parts,
// its own sample browser and audition waveform.

#include "ChainedUpLicense.h"
#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"
#include "StashProcessor.h"
#include "StashTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <vector>

class FacetListComponent : public juce::Component, private juce::ListBoxModel {
public:
    FacetListComponent(const juce::String& headerTitle, bool useEnumSelection);
    void setItems(std::vector<stash::FacetItem> items,
                  const juce::String& selectedName,
                  int selectedEnumId = -1,
                  const juce::String& headerCountOverride = {});
    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<void(int rowIndex, const stash::FacetItem& item)> onSelect;

private:
    int getNumRows() override { return static_cast<int>(items_.size()); }
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

    juce::String title_;
    juce::String headerCount_;
    bool useEnum_ = false;
    std::vector<stash::FacetItem> items_;
    juce::String selectedName_;
    int selectedEnum_ = -1;
    juce::ListBox list_;
};

class SampleTableComponent : public juce::Component, private juce::ListBoxModel {
public:
    explicit SampleTableComponent(StashAudioProcessor& proc);
    void setRows(std::vector<stash::SampleRecord> rows, const std::string& selectedId);
    void setSelectedId(const std::string& id);
    void selectRelative(int delta, bool triggerPlay);

    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<void(const stash::SampleRecord&)> onSelectRow;
    std::function<void(const stash::SampleRecord&)> onDoubleClickRow;
    std::function<void(const stash::SampleRecord&)> onToggleFavorite;
    std::function<void(const stash::SampleRecord&)> onEditTags;
    std::function<void(const stash::SampleRecord&)> onRevealInFinder;
    std::function<void(const stash::SampleRecord&)> onExportPack;

private:
    class RowComp : public juce::Component {
    public:
        explicit RowComp(SampleTableComponent& owner);
        void update(int row, const stash::SampleRecord& rec, bool selected);
        void paint(juce::Graphics&) override;
        void mouseMove(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override;

    private:
        SampleTableComponent& owner_;
        int row_ = -1;
        stash::SampleRecord rec_;
        bool selected_ = false;
        bool hover_ = false;
        bool dragging_ = false;
    };

    int getNumRows() override { return static_cast<int>(rows_.size()); }
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow(int rowNumber, bool isRowSelected, juce::Component* existing) override;
    void showContextMenu(const stash::SampleRecord& rec);

    StashAudioProcessor& proc_;
    std::vector<stash::SampleRecord> rows_;
    std::string selectedId_;
    juce::ListBox list_;
};

class WaveformWellComponent : public juce::Component {
public:
    explicit WaveformWellComponent(StashAudioProcessor& proc);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void setDropHover(bool h) { if (dropHover_ != h) { dropHover_ = h; repaint(); } }
    void reload(); // the selected sample or its waveform changed
    void tick();   // moves the playhead

private:
    juce::Rectangle<float> waveRect() const;
    float playheadX() const;
    void renderLayers(float scale);

    StashAudioProcessor& proc_;
    StashAudioProcessor::WaveformSnapshot wave_;
    juce::Image idle_, lit_; // the whole waveform unplayed / played, at device scale
    float layerScale_ = 0.0f;
    float playhead_ = 0.0f;
    bool headVisible_ = false;
    bool dropHover_ = false;
};

// v6::FooterBar that can be switched off and still shows its tooltip (target BPM while synced).
class SwitchableBar : public cua::v6::FooterBar {
public:
    using FooterBar::FooterBar;
    void mouseDown(const juce::MouseEvent& e) override { active_ = isEnabled(); if (active_) FooterBar::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (active_) FooterBar::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override { if (active_) FooterBar::mouseUp(e); active_ = false; }
    void mouseDoubleClick(const juce::MouseEvent& e) override { if (isEnabled()) FooterBar::mouseDoubleClick(e); }

private:
    bool active_ = false;
};

class SampleDragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit SampleDragHandle(StashAudioProcessor& proc) : proc_(proc) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { if (dragging_) { dragging_ = false; repaint(); } }

private:
    StashAudioProcessor& proc_;
    bool dragging_ = false;
};

class EditTagsOverlay : public juce::Component {
public:
    EditTagsOverlay();
    void openFor(const stash::SampleRecord& rec);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

    std::function<void(const std::string& id, const stash::SampleOverride&)> onSaveSample;
    std::function<void(const std::string& oldAuthor, const std::string& oldPack,
                       const std::string& newAuthor, const std::string& newPack,
                       const std::string& newPackType)> onApplyToPack;
    std::function<void()> onClose;

private:
    juce::Rectangle<int> dialogRect() const;
    void fillSubTypes();

    stash::SampleRecord target_;
    juce::Label authorLbl_, packLbl_, packTypeLbl_, formLbl_, catLbl_, subLbl_, bpmLbl_, keyLbl_;
    juce::TextEditor authorEdit_, packEdit_, bpmEdit_, keyEdit_;
    cua::v6::MenuBox packTypeBox_, formBox_, catBox_, subBox_;
    stash::ui::ActionButton saveSampleBtn_ { "SAVE SAMPLE" };
    stash::ui::ActionButton applyPackBtn_ { "APPLY TO PACK" };
    stash::ui::ActionButton cancelBtn_ { "CANCEL" };
};

class ExportOverlay : public juce::Component {
public:
    explicit ExportOverlay(StashAudioProcessor& proc);
    void open(const stash::FilterState& filter, int allCount, int filteredCount,
              const std::string& selectedAuthor, const std::string& selectedPack, int packCount,
              int defaultScope = 1);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void refreshProgress();

    std::function<void()> onClose;

private:
    juce::Rectangle<int> dialogRect() const;
    void chooseFolder();
    void runExport();
    void updatePreview();

    StashAudioProcessor& proc_;
    stash::FilterState filter_;
    std::string selAuthor_, selPack_;
    int allCount_ = 0, filteredCount_ = 0, packCount_ = 0;

    juce::Label destLbl_, scopeLbl_, layoutLbl_, modeLbl_, previewLbl_, statusLbl_;
    juce::TextEditor destEdit_;
    stash::ui::ActionButton browseBtn_ { "BROWSE..." };
    cua::v6::MenuBox scopeBox_, layoutBox_, modeBox_;
    stash::ui::ActionButton exportBtn_ { "EXPORT NOW" };
    stash::ui::ActionButton openFinderBtn_ { "OPEN FOLDER" };
    stash::ui::ActionButton closeBtn_ { "CLOSE" };
    std::unique_ptr<juce::FileChooser> chooser_;
};

class StashPanel : public juce::Component,
                    public juce::DragAndDropContainer,
                    public juce::FileDragAndDropTarget,
                    private juce::ChangeListener,
                    private juce::Timer {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;
    explicit StashPanel(StashAudioProcessor&);
    ~StashPanel() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { waveformView_.setDropHover(true); }
    void fileDragExit(const juce::StringArray&) override { waveformView_.setDropHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override; // button states and readouts, 15 Hz
    void tick();                   // LEDs and playhead

    void refreshLibraryView();
    void refreshTelemetry();
    void handleSpliceShortcut();
    void handleICloudShortcut();
    void openTagsFor(const stash::SampleRecord& rec);
    void openExportDialog(int defaultScope = 1);
    void revealInFinder(const stash::SampleRecord& rec);

    StashAudioProcessor& proc_;
    stash::ui::StashLookAndFeel laf_;

    // Header, with the selected sample's re-tag and the export
    cua::v6::Header header_;
    stash::ui::ActionButton editTagsBtn_ { "Re-Tag" };
    stash::ui::ActionButton exportBtn_ { "Export" };

    // Stage: search, five facet columns, sample table
    juce::TextEditor searchEditor_;
    stash::ui::ActionButton favFilterBtn_ { "Fav" };
    FacetListComponent authorList_;
    FacetListComponent packList_;
    FacetListComponent formList_;
    FacetListComponent categoryList_;
    FacetListComponent subTypeList_;
    SampleTableComponent sampleTable_;

    // Deck left: how samples are auditioned
    cua::v6::Knob pitchKnob_ { "PITCH", 76, true };
    cua::v6::Knob gainKnob_ { "LEVEL", 64 };
    stash::ui::ActionButton playBtn_ { "Play" };
    cua::v6::Button dawSyncBtn_ { "SYNC", { 11, 22, 30, 6, true } };
    cua::v6::Seg loopTabs_ { { "AUTO", "LOOP", "1-SHOT" }, { 11.5f, 10, 30 } };

    // Deck middle: the selected sample
    juce::Label sampleLabel_;
    stash::ui::ActionButton revealBtn_ { "Finder" };
    WaveformWellComponent waveformView_;
    SampleDragHandle dragHandle_;

    // Deck right: sources and filters
    stash::ui::ActionButton spliceBtn_ { "Splice" };
    stash::ui::ActionButton icloudBtn_ { "iCloud" };
    stash::ui::ActionButton scanBtn_ { "Scan Library" };
    cua::v6::MenuBox keyBox_, bpmBox_, sortBox_;

    // Footer
    cua::v6::Footer footer_;
    cua::v6::Button bypassBtn_ { "BYPASS", { 10.5f, 10, 24 } };
    juce::Label statusLabel_;
    SwitchableBar targetBpmBar_ { "BPM", false };
    cua::v6::FooterBar outputBar_ { "OUT", false }; // -24..+12 dB: 0 is not the middle, so fill from the left
    cua::v6::Leds leds_;

    // Modal overlays
    EditTagsOverlay editTagsOverlay_;
    ExportOverlay exportOverlay_;

    stash::FilterState filter_;
    int totalLibraryCount_ = 0;
    int totalAuthors_ = 0;
    int totalPacks_ = 0;
    std::vector<stash::SampleRecord> visibleRows_;
    bool syncingCombos_ = false;

    juce::TooltipWindow tooltips_ { this, 450 };
    std::unique_ptr<juce::FileChooser> chooser_;
    double lastTickMs_ = 0.0;
    cua::VBlank60 vblank_ { this, [this](double) { tick(); } };
};

class StashEditor : public juce::AudioProcessorEditor {
public:
    explicit StashEditor(StashAudioProcessor&);
    ~StashEditor() override = default;
    void resized() override;

private:
    StashAudioProcessor& proc_;
    StashPanel panel_;
    cua::LicenseOverlay licenseOverlay_;
    bool constructed_ = false;
};
