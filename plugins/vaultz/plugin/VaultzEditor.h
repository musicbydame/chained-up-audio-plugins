#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpWidgets.h"
#include "VaultzProcessor.h"
#include "VaultzTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <vector>

class FacetListComponent : public juce::Component, private juce::ListBoxModel {
public:
    FacetListComponent(const juce::String& headerTitle, bool useEnumSelection);
    void setItems(std::vector<vaultz::FacetItem> items,
                  const juce::String& selectedName,
                  int selectedEnumId = -1,
                  const juce::String& headerCountOverride = {});
    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<void(int rowIndex, const vaultz::FacetItem& item)> onSelect;

private:
    int getNumRows() override { return static_cast<int>(items_.size()); }
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

    juce::String title_;
    juce::String headerCount_;
    bool useEnum_ = false;
    std::vector<vaultz::FacetItem> items_;
    juce::String selectedName_;
    int selectedEnum_ = -1;
    juce::ListBox list_;
};

class SampleTableComponent : public juce::Component, private juce::ListBoxModel {
public:
    explicit SampleTableComponent(VaultzAudioProcessor& proc);
    void setRows(std::vector<vaultz::SampleRecord> rows, const std::string& selectedId);
    void setSelectedId(const std::string& id);
    void selectRelative(int delta, bool triggerPlay);

    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<void(const vaultz::SampleRecord&)> onSelectRow;
    std::function<void(const vaultz::SampleRecord&)> onDoubleClickRow;
    std::function<void(const vaultz::SampleRecord&)> onToggleFavorite;
    std::function<void(const vaultz::SampleRecord&)> onEditTags;
    std::function<void(const vaultz::SampleRecord&)> onRevealInFinder;
    std::function<void(const vaultz::SampleRecord&)> onExportPack;

private:
    class RowComp : public juce::Component {
    public:
        explicit RowComp(SampleTableComponent& owner);
        void update(int row, const vaultz::SampleRecord& rec, bool selected);
        void paint(juce::Graphics&) override;
        void mouseMove(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override;

    private:
        SampleTableComponent& owner_;
        int row_ = -1;
        vaultz::SampleRecord rec_;
        bool selected_ = false;
        bool hover_ = false;
        bool dragging_ = false;
    };

    int getNumRows() override { return static_cast<int>(rows_.size()); }
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow(int rowNumber, bool isRowSelected, juce::Component* existing) override;
    void showContextMenu(const vaultz::SampleRecord& rec);

    VaultzAudioProcessor& proc_;
    std::vector<vaultz::SampleRecord> rows_;
    std::string selectedId_;
    juce::ListBox list_;
};

class WaveformWellComponent : public juce::Component {
public:
    explicit WaveformWellComponent(VaultzAudioProcessor& proc);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void setDropHover(bool h) { if (dropHover_ != h) { dropHover_ = h; repaint(); } }
    void tick();

private:
    juce::Rectangle<float> waveRect() const;

    VaultzAudioProcessor& proc_;
    int lastSerial_ = -1;
    std::string lastSampleId_;
    float lastPlayhead_ = -1.0f;
    bool lastPlaying_ = false;
    bool dropHover_ = false;
    int idleTick_ = 0;
};

class SampleDragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit SampleDragHandle(VaultzAudioProcessor& proc) : proc_(proc) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { if (dragging_) { dragging_ = false; repaint(); } }

private:
    VaultzAudioProcessor& proc_;
    bool dragging_ = false;
};

class EditTagsOverlay : public juce::Component {
public:
    EditTagsOverlay();
    void openFor(const vaultz::SampleRecord& rec);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

    std::function<void(const std::string& id, const vaultz::SampleOverride&)> onSaveSample;
    std::function<void(const std::string& oldAuthor, const std::string& oldPack,
                       const std::string& newAuthor, const std::string& newPack,
                       const std::string& newPackType)> onApplyToPack;
    std::function<void()> onClose;

private:
    juce::Rectangle<int> dialogRect() const;

    vaultz::SampleRecord target_;
    juce::Label authorLbl_, packLbl_, packTypeLbl_, formLbl_, catLbl_, bpmLbl_, keyLbl_;
    juce::TextEditor authorEdit_, packEdit_, bpmEdit_, keyEdit_;
    juce::ComboBox packTypeBox_, formBox_, catBox_;
    juce::TextButton saveSampleBtn_ { "SAVE SAMPLE" };
    juce::TextButton applyPackBtn_ { "APPLY TO PACK" };
    juce::TextButton cancelBtn_ { "CANCEL" };
};

class ExportOverlay : public juce::Component {
public:
    explicit ExportOverlay(VaultzAudioProcessor& proc);
    void open(const vaultz::FilterState& filter, int allCount, int filteredCount,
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

    VaultzAudioProcessor& proc_;
    vaultz::FilterState filter_;
    std::string selAuthor_, selPack_;
    int allCount_ = 0, filteredCount_ = 0, packCount_ = 0;

    juce::Label destLbl_, scopeLbl_, layoutLbl_, modeLbl_, previewLbl_, statusLbl_;
    juce::TextEditor destEdit_;
    juce::TextButton browseBtn_ { "BROWSE..." };
    juce::ComboBox scopeBox_, layoutBox_, modeBox_;
    juce::TextButton exportBtn_ { "EXPORT NOW" };
    juce::TextButton openFinderBtn_ { "OPEN FOLDER" };
    juce::TextButton closeBtn_ { "CLOSE" };
    std::unique_ptr<juce::FileChooser> chooser_;
};

class VaultzPanel : public juce::Component,
                    public juce::DragAndDropContainer,
                    public juce::FileDragAndDropTarget,
                    private juce::ChangeListener,
                    private juce::Timer,
                    private Cua::FinishListener {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;
    explicit VaultzPanel(VaultzAudioProcessor&);
    ~VaultzPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { waveformView_.setDropHover(true); }
    void fileDragExit(const juce::StringArray&) override { waveformView_.setDropHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void finishChanged() override;

    void refreshLibraryView();
    void refreshTelemetry();
    void handleSpliceShortcut();
    void handleICloudShortcut();
    void openTagsFor(const vaultz::SampleRecord& rec);
    void openExportDialog(int defaultScope = 1);
    void revealInFinder(const vaultz::SampleRecord& rec);

    VaultzAudioProcessor& proc_;
    vaultz::ui::VaultzLookAndFeel laf_;
    cua::FinishPicker finishPicker_;
    cua::ChromeCache chrome_;

    // Header
    juce::TextEditor searchEditor_;
    juce::TextButton favFilterBtn_ { "Fav" };
    juce::TextButton editTagsBtn_ { "Re-Tag" };
    juce::TextButton exportBtn_ { "Export" };

    // Visual stage: 4-column browser + sample table
    FacetListComponent authorList_;
    FacetListComponent packList_;
    FacetListComponent formList_;
    FacetListComponent categoryList_;
    SampleTableComponent sampleTable_;

    // Control deck module 1: Sources & Filters
    juce::TextButton scanBtn_ { "Scan Library" };
    juce::TextButton spliceBtn_ { "Splice" };
    juce::TextButton icloudBtn_ { "iCloud" };
    cua::ui::Choice keyChoice_;
    cua::ui::Choice bpmChoice_;
    cua::ui::Choice sortChoice_;

    // Control deck module 2: Audition Waveform
    WaveformWellComponent waveformView_;

    // Control deck module 3: Audition
    cua::ui::Toggle dawSyncBtn_ { "Sync" };
    cua::ui::Segmented loopTabs_;
    cua::ui::Knob pitchKnob_ { "pitch" };
    cua::ui::Knob gainKnob_ { "level" };
    juce::TextButton playBtn_ { "Play" };
    juce::TextButton revealBtn_ { "Finder" };
    SampleDragHandle dragHandle_;

    // Footer
    cua::ui::Toggle bypassBtn_ { "Bypass" };
    cua::ui::Field targetBpmField_ { "bpm" };
    cua::ui::Field outputField_ { "out" };
    cua::OutputLeds leds_;

    // Modal overlays
    EditTagsOverlay editTagsOverlay_;
    ExportOverlay exportOverlay_;

    // Layout rects
    juce::Rectangle<int> browserAperture_, tableAperture_, waveWellRect_;
    juce::Rectangle<int> waveTelemetryRect_, footerTelemetryRect_;

    // Cached dynamic strings (for dirty-rect repaints)
    juce::String waveTelemetryText_;
    juce::String footerTelemetryText_;

    vaultz::FilterState filter_;
    int totalLibraryCount_ = 0;
    int totalAuthors_ = 0;
    int totalPacks_ = 0;
    std::vector<vaultz::SampleRecord> visibleRows_;
    bool syncingCombos_ = false;

    juce::TooltipWindow tooltips_ { this, 450 };
    std::unique_ptr<juce::FileChooser> chooser_;
};

class VaultzEditor : public juce::AudioProcessorEditor {
public:
    explicit VaultzEditor(VaultzAudioProcessor&);
    ~VaultzEditor() override = default;
    void resized() override;

private:
    VaultzAudioProcessor& proc_;
    VaultzPanel panel_;
    cua::LicenseOverlay licenseOverlay_;
    bool constructed_ = false;
};
