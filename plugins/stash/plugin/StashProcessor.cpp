#include "StashProcessor.h"
#include <stdexcept>
#include "StashEditor.h"
#include "ChainedUpState.h"
#include "SampleClassifier.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;
using namespace juce;

AudioProcessorValueTreeState::ParameterLayout StashAudioProcessor::createLayout() {
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { VzIds::dawSync, 1 }, "DAW Sync", true));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { VzIds::targetBpm, 1 }, "Target BPM",
        NormalisableRange<float>(60.0f, 200.0f, 0.1f), 128.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(v, 1) + " BPM";
        })));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID { VzIds::loopMode, 1 }, "Loop Mode", StringArray { "Auto", "Loop", "One-Shot" }, 0));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { VzIds::autoPlay, 1 }, "Auto Play", true));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { VzIds::pitch, 1 }, "Pitch",
        NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            if (std::abs(v) < 0.05f) return String("0.0 st");
            return (v > 0.0f ? "+" : "") + String(v, 1) + " st";
        })));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { VzIds::auditionGain, 1 }, "Audition Level",
        NormalisableRange<float>(-36.0f, 6.0f, 0.1f), -3.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return (v > 0.05f ? "+" : "") + String(v, 1) + " dB";
        })));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { VzIds::output, 1 }, "Output",
        NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return (v > 0.05f ? "+" : "") + String(v, 1) + " dB";
        })));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { VzIds::bypass, 1 }, "Bypass", false));

    return { p.begin(), p.end() };
}

File StashAudioProcessor::defaultSpliceDir() {
    auto home = File::getSpecialLocation(File::userHomeDirectory);
    auto sounds = home.getChildFile("Splice/Sounds");
    if (sounds.isDirectory()) return sounds;
    auto splice = home.getChildFile("Splice");
    if (splice.isDirectory()) return splice;
    return sounds;
}

File StashAudioProcessor::defaultICloudDir() {
    auto home = File::getSpecialLocation(File::userHomeDirectory);
#if JUCE_MAC
    return home.getChildFile("Library/Mobile Documents/com~apple~CloudDocs");
#else
    return home.getChildFile("iCloudDrive");
#endif
}

File StashAudioProcessor::storageDir() {
#if JUCE_MAC
    return File::getSpecialLocation(File::userHomeDirectory)
        .getChildFile("Library/Application Support/Chained Up Audio/Stash");
#else
    return File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile("Chained Up Audio/Stash");
#endif
}

StashAudioProcessor::StashAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", AudioChannelSet::stereo(), true)
                         .withOutput("Output", AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Stash", createLayout()) {
#if defined(STASH_SNAPSHOT_BUILD)
    snapshotMode_ = true;
#endif
    bypassParam_ = dynamic_cast<AudioParameterBool*>(apvts.getParameter(VzIds::bypass));
    formatManager_.registerBasicFormats();

    if (!snapshotMode_) {
        const auto dir = storageDir();
        const auto srcFile = dir.getChildFile("sources.json");
        const auto libFile = dir.getChildFile("library.json");

        std::lock_guard<std::mutex> lk(libraryMutex_);
        if (srcFile.existsAsFile()) {
            index_.loadSourcesJson(srcFile.getFullPathName().toStdString());
        } else {
            // Seed discovered macOS Splice / iCloud locations without scanning until user requests scan
            const auto sp = defaultSpliceDir();
            if (sp.isDirectory()) {
                index_.addSource({ sp.getFullPathName().toStdString(), "Splice", true });
            }
            const auto ic = defaultICloudDir();
            if (ic.isDirectory()) {
                index_.addSource({ ic.getFullPathName().toStdString(), "iCloud Drive", true });
            }
        }
        reloadOverridesLocked();
        try { // a damaged file must not take the host down with it
            if (libFile.existsAsFile()) index_.loadLibraryJson(libFile.getFullPathName().toStdString());
        } catch (...) {}
        if (index_.totalCount() > 0) {
            lastScanSummary_ = String(index_.totalCount()) + " samples loaded from vault cache";
        }
    }

    presets_ = std::make_unique<cua::PresetManager>(apvts, std::vector<cua::FactoryPreset> { { "Init", "Basics", {} } }, "Stash",
                                                    "stashpreset", StringArray { VzIds::bypass, VzIds::autoPlay }); // auto_play has no control

    decodeThread_ = std::thread([this] { decodeLoop(); });
    startTimerHz(20);
}

StashAudioProcessor::~StashAudioProcessor() {
    stopTimer();
    cancelScan();
    cancelExport();
    if (scanThread_.joinable()) scanThread_.join();
    if (exportThread_.joinable()) exportThread_.join();

    {
        std::lock_guard<std::mutex> dk(decodeMutex_);
        stopDecode_.store(true, std::memory_order_release);
    }
    decodeWake_.notify_one();
    if (decodeThread_.joinable()) decodeThread_.join();
}

void StashAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine_.prepare(sampleRate_, samplesPerBlock);
}

bool StashAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == out;
}

double StashAudioProcessor::activeTargetBpm() const {
    const bool sync = rawParam(VzIds::dawSync)->load() > 0.5f;
    const double hb = hostBpm_.load(std::memory_order_relaxed);
    if (sync && hb >= 40.0 && hb <= 240.0) return hb;
    return static_cast<double>(rawParam(VzIds::targetBpm)->load());
}

void StashAudioProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) { run(buffer, false); }
void StashAudioProcessor::processBlockBypassed(AudioBuffer<float>& buffer, MidiBuffer&) { run(buffer, true); }

void StashAudioProcessor::run(AudioBuffer<float>& buffer, bool forceBypass) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    ScopedNoDenormals noDenormals;
    const bool locked = licence.locked();
    const bool bypassed = forceBypass || locked || (bypassParam_ != nullptr && bypassParam_->get());

    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            if (auto b = pos->getBpm(); b.hasValue() && *b >= 40.0 && *b <= 240.0) {
                hostBpm_.store(*b, std::memory_order_relaxed);
            }
        }
    }

    const int n = buffer.getNumSamples();
    const int nCh = buffer.getNumChannels();
    if (n <= 0 || nCh <= 0) return;

    stash::AuditionEngine::PlayParams p;
    p.bypassed = bypassed;
    p.tempoSync = rawParam(VzIds::dawSync)->load() > 0.5f;
    p.loopMode = roundToInt(rawParam(VzIds::loopMode)->load());
    p.targetBpm = activeTargetBpm();
    p.pitchSemitones = rawParam(VzIds::pitch)->load();
    p.auditionGainDb = rawParam(VzIds::auditionGain)->load();
    p.outputGainDb = rawParam(VzIds::output)->load();

    // Pass incoming DAW audio straight through at unity and mix auditioned sample on top
    float* ch0 = buffer.getWritePointer(0);
    float* ch1 = nCh > 1 ? buffer.getWritePointer(1) : nullptr;
    engine_.process(ch0, ch1, n, p);

    for (int c = 2; c < nCh; ++c) buffer.clear(c, 0, n);
}

AudioProcessorEditor* StashAudioProcessor::createEditor() {
    return new StashEditor(*this);
}

// ============================================================================
// Persistence helpers
// ============================================================================

void StashAudioProcessor::persistSourcesLocked() const {
    if (snapshotMode_) return;
    const auto dir = storageDir();
    dir.createDirectory();
    index_.saveSourcesJson(dir.getChildFile("sources.json").getFullPathName().toStdString());
}

void StashAudioProcessor::persistLibraryLocked() const {
    if (snapshotMode_) return;
    const auto dir = storageDir();
    dir.createDirectory();
    index_.saveLibraryJson(dir.getChildFile("library.json").getFullPathName().toStdString());
}

void StashAudioProcessor::persistOverridesLocked() const {
    if (snapshotMode_) return;
    const auto dir = storageDir();
    dir.createDirectory();
    index_.saveOverridesJson(dir.getChildFile("overrides.json").getFullPathName().toStdString());
}

// Every Stash in the session shares overrides.json. Read it back before changing it, so this one
// doesn't write its old copy over favourites and edits made in another.
void StashAudioProcessor::reloadOverridesLocked() {
    if (snapshotMode_) return;
    const auto f = storageDir().getChildFile("overrides.json");
    try {
        if (f.existsAsFile()) index_.loadOverridesJson(f.getFullPathName().toStdString());
    } catch (...) {}
}

// ============================================================================
// Sources & Querying
// ============================================================================

std::vector<stash::SourceFolder> StashAudioProcessor::getSources() const {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    return index_.sources();
}

std::vector<int> StashAudioProcessor::getSourceCounts() const {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    const auto& srcs = index_.sources();
    std::vector<int> counts(srcs.size(), 0);
    for (const auto& r : index_.records()) {
        for (std::size_t i = 0; i < srcs.size(); ++i) {
            if (r.sourceRoot == srcs[i].path) { counts[i] += 1; break; }
        }
    }
    return counts;
}

bool StashAudioProcessor::hasSourcePath(const File& dir) const {
    const std::string target = fs::path(dir.getFullPathName().toStdString()).lexically_normal().string();
    std::lock_guard<std::mutex> lk(libraryMutex_);
    for (const auto& s : index_.sources()) {
        std::string ex = fs::path(s.path).lexically_normal().string();
        if (ex == target) return true;
    }
    return false;
}

bool StashAudioProcessor::addSourceFolder(const File& dir, const String& label) {
    if (!dir.isDirectory()) return false;
    bool added = false;
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        stash::SourceFolder sf;
        sf.path = dir.getFullPathName().toStdString();
        sf.label = label.isNotEmpty() ? label.toStdString() : dir.getFileName().toStdString();
        sf.enabled = true;
        added = index_.addSource(sf);
        if (added) persistSourcesLocked();
    }
    if (added) {
        librarySerial_.fetch_add(1, std::memory_order_relaxed);
        libraryChanged.sendChangeMessage();
    }
    return added;
}

void StashAudioProcessor::removeSourceFolder(std::size_t index) {
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        index_.removeSource(index);
        persistSourcesLocked();
    }
    librarySerial_.fetch_add(1, std::memory_order_relaxed);
    libraryChanged.sendChangeMessage();
}

void StashAudioProcessor::queryLibrary(const stash::FilterState& filter,
                                        std::vector<stash::FacetItem>& outAuthors,
                                        std::vector<stash::FacetItem>& outPacks,
                                        std::vector<stash::FacetItem>& outForms,
                                        std::vector<stash::FacetItem>& outCategories,
                                        std::vector<stash::FacetItem>& outSubTypes,
                                        std::vector<stash::SampleRecord>& outMatchingRows,
                                        std::vector<std::string>& outPackTypes,
                                        std::vector<std::string>& outKeys,
                                        int& outTotal,
                                        int& outAuthorsTotal,
                                        int& outPacksTotal) const {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    outAuthors = index_.authors(filter);
    outPacks = index_.packs(filter);
    outForms = index_.forms(filter);
    outCategories = index_.categories(filter);
    outSubTypes = index_.subTypes(filter);
    outPackTypes = index_.uniquePackTypes();
    outKeys = index_.uniqueKeys();
    outTotal = index_.totalCount();
    outAuthorsTotal = index_.authorCount();
    outPacksTotal = index_.packCount();

    const auto idxs = index_.matchingIndices(filter);
    const auto& all = index_.records();
    outMatchingRows.clear();
    outMatchingRows.reserve(idxs.size());
    for (int i : idxs) {
        outMatchingRows.push_back(all[static_cast<std::size_t>(i)]);
    }
}

bool StashAudioProcessor::findSampleById(const std::string& id, stash::SampleRecord& out) const {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    if (const auto* r = index_.findById(id)) {
        out = *r;
        return true;
    }
    return false;
}

std::vector<stash::SampleRecord> StashAudioProcessor::collectExportRecords(const stash::FilterState& filter,
                                                                             int scopeMode,
                                                                             const std::string& selectedAuthor,
                                                                             const std::string& selectedPack) const {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    if (scopeMode == 0) { // All Library
        return index_.records();
    }
    if (scopeMode == 2 && !selectedPack.empty()) { // Selected Pack
        std::vector<stash::SampleRecord> out;
        for (const auto& r : index_.records()) {
            if (r.packName == selectedPack && (selectedAuthor.empty() || r.author == selectedAuthor))
                out.push_back(r);
        }
        return out;
    }
    // Scope 1: Filtered view
    const auto idxs = index_.matchingIndices(filter);
    const auto& all = index_.records();
    std::vector<stash::SampleRecord> out;
    out.reserve(idxs.size());
    for (int i : idxs) out.push_back(all[static_cast<std::size_t>(i)]);
    return out;
}

void StashAudioProcessor::applySampleOverride(const std::string& id, const stash::SampleOverride& ov) {
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        reloadOverridesLocked();
        index_.setSampleOverride(id, ov);
        persistOverridesLocked(); // applied over the library when it loads: no need to rewrite that (many MB)
    }
    librarySerial_.fetch_add(1, std::memory_order_relaxed);
    libraryChanged.sendChangeMessage();
}

void StashAudioProcessor::applyPackOverride(const std::string& oldAuthor,
                                             const std::string& oldPack,
                                             const std::string& newAuthor,
                                             const std::string& newPack,
                                             const std::string& newPackType) {
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        reloadOverridesLocked();
        index_.setPackOverride(oldAuthor, oldPack, newAuthor, newPack, newPackType);
        persistOverridesLocked(); // applied over the library when it loads: no need to rewrite that (many MB)
    }
    librarySerial_.fetch_add(1, std::memory_order_relaxed);
    libraryChanged.sendChangeMessage();
}

bool StashAudioProcessor::toggleFavorite(const std::string& id) {
    bool res = false;
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        reloadOverridesLocked();
        res = index_.toggleFavorite(id);
        persistOverridesLocked(); // applied over the library when it loads: no need to rewrite that (many MB)
    }
    librarySerial_.fetch_add(1, std::memory_order_relaxed);
    libraryChanged.sendChangeMessage();
    return res;
}

// ============================================================================
// Scanning
// ============================================================================

void StashAudioProcessor::startScan() {
    if (scanning_.load(std::memory_order_relaxed)) return;
    if (scanThread_.joinable()) scanThread_.join();

    std::vector<stash::SourceFolder> srcs;
    stash::LibraryIndex cacheCopy;
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        srcs = index_.sources();
        cacheCopy.setRecords(index_.records());
    }
    if (srcs.empty()) {
        std::lock_guard<std::mutex> sk(scanMutex_);
        lastScanSummary_ = "Add Splice, iCloud Drive, or a sample folder to scan";
        libraryChanged.sendChangeMessage();
        return;
    }

    cancelScan_.store(false, std::memory_order_release);
    scanReady_.store(false, std::memory_order_release);
    scanning_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> sk(scanMutex_);
        scanProg_ = {};
        lastScanSummary_ = "Scanning sample folders...";
    }

    scanThread_ = std::thread([this, scanSrcs = std::move(srcs), scanCache = std::move(cacheCopy)]() mutable {
        stash::ScanResult result;
        try { // an exception escaping this thread would take the whole host down
            result = stash::LibraryScanner::scan(
                scanSrcs, &scanCache, cancelScan_,
                [this](const stash::ScanProgress& p) {
                    std::lock_guard<std::mutex> sk(scanMutex_);
                    scanProg_ = p;
                });
        } catch (...) {
            result = {};
            result.cancelled = true; // keep the library as it was
        }

        {
            std::lock_guard<std::mutex> sk(scanMutex_);
            pendingScanResult_ = std::move(result);
        }
        scanReady_.store(true, std::memory_order_release);
        scanning_.store(false, std::memory_order_release);
    });
}

void StashAudioProcessor::rescanIfOutdated() {
    if (snapshotMode_) return;
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        if (!index_.needsResort()) return;
        // a scan forgets the samples of a missing folder, so never start one on our own with a drive unplugged
        for (const auto& s : index_.sources())
            if (s.enabled && !File(s.path).isDirectory()) return;
    }
    startScan();
}

void StashAudioProcessor::cancelScan() {
    cancelScan_.store(true, std::memory_order_release);
}

stash::ScanProgress StashAudioProcessor::scanProgress() const {
    std::lock_guard<std::mutex> sk(scanMutex_);
    return scanProg_;
}

String StashAudioProcessor::lastScanSummary() const {
    std::lock_guard<std::mutex> sk(scanMutex_);
    return lastScanSummary_;
}

void StashAudioProcessor::installCompletedScan() {
    if (!scanReady_.exchange(false, std::memory_order_acq_rel)) return;
    stash::ScanResult res;
    {
        std::lock_guard<std::mutex> sk(scanMutex_);
        res = std::move(pendingScanResult_);
    }

    if (res.cancelled) {
        std::lock_guard<std::mutex> sk(scanMutex_);
        lastScanSummary_ = "Scan cancelled";
        libraryChanged.sendChangeMessage();
        return;
    }

    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        index_.setRecords(std::move(res.records));
        persistLibraryLocked();
    }
    {
        std::lock_guard<std::mutex> sk(scanMutex_);
        lastScanSummary_ = "Scanned " + String(res.totalScanned) + " samples (" +
                           String(res.cacheHits) + " cached, " + String(res.newlyProbed) + " indexed)";
        if (res.cloudPlaceholders > 0)
            lastScanSummary_ += String::fromUTF8(" \xc2\xb7 ") + String(res.cloudPlaceholders) + " in iCloud";
    }
    librarySerial_.fetch_add(1, std::memory_order_relaxed);
    libraryChanged.sendChangeMessage();
}

// ============================================================================
// Export
// ============================================================================

void StashAudioProcessor::startExport(const File& destDir,
                                       std::vector<stash::SampleRecord> records,
                                       stash::ExportLayout layout,
                                       stash::ExportMode mode) {
    if (exporting_.load(std::memory_order_relaxed)) return;
    if (exportThread_.joinable()) exportThread_.join();

    cancelExport_.store(false, std::memory_order_release);
    exportReady_.store(false, std::memory_order_release);
    exporting_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> ek(exportMutex_);
        exportProg_ = {};
        exportProg_.total = static_cast<int>(records.size());
        lastExportStats_ = {};
    }

    const std::string destPath = destDir.getFullPathName().toStdString();
    exportThread_ = std::thread([this, destPath, exportRecs = std::move(records), layout, mode]() {
        stash::ExportStats stats;
        try { // an exception escaping this thread would take the whole host down
            stats = stash::LibraryExporter::exportOrganized(
                exportRecs, destPath, layout, mode, cancelExport_,
                [this](const stash::ExportProgress& p) {
                    std::lock_guard<std::mutex> ek(exportMutex_);
                    exportProg_ = p;
                });
        } catch (const std::exception& e) {
            stats.failed = 1;
            stats.lastError = e.what();
        }
        {
            std::lock_guard<std::mutex> ek(exportMutex_);
            lastExportStats_ = std::move(stats);
        }
        exportReady_.store(true, std::memory_order_release);
        exporting_.store(false, std::memory_order_release);
    });
}

void StashAudioProcessor::cancelExport() {
    cancelExport_.store(true, std::memory_order_release);
}

stash::ExportProgress StashAudioProcessor::exportProgress() const {
    std::lock_guard<std::mutex> ek(exportMutex_);
    return exportProg_;
}

stash::ExportStats StashAudioProcessor::lastExportStats() const {
    std::lock_guard<std::mutex> ek(exportMutex_);
    return lastExportStats_;
}

void StashAudioProcessor::installCompletedExport() {
    if (!exportReady_.exchange(false, std::memory_order_acq_rel)) return;
    libraryChanged.sendChangeMessage();
}

// ============================================================================
// Auditioning & Decode Worker
// ============================================================================

void StashAudioProcessor::selectSample(const std::string& id, bool triggerPlayback) {
    stash::SampleRecord rec;
    if (!findSampleById(id, rec)) return;

    {
        std::lock_guard<std::mutex> ck(clipMutex_);
        selectedId_ = id;
    }

    const bool legacyPlaceholder = rec.cloudOnly && File(rec.filePath).hasFileExtension("icloud");
    if (rec.cloudOnly) {
        std::lock_guard<std::mutex> ck(clipMutex_);
        publishClipLocked(nullptr, false);
        waveform_.waveLo.clear();
        waveform_.waveHi.clear();
        waveform_.waveRms.clear();
        waveform_.durationSec = 0.0;
        waveform_.sampleRate = 0;
        waveform_.numChannels = 0;
        ++waveform_.serial;
        auditionStatus_ = legacyPlaceholder ? "Open in Finder to download, then rescan"
                        : triggerPlayback ? "Loading sample from iCloud..." : "Press Play to load from iCloud";
        waveformChanged.sendChangeMessage();
    }

    {
        std::lock_guard<std::mutex> dk(decodeMutex_);
        unsigned nextGen = decodeReqGen_.fetch_add(1, std::memory_order_acq_rel) + 1;
        hasDecodedResult_ = false;
        hasPendingDecode_ = !rec.cloudOnly || (triggerPlayback && !legacyPlaceholder);
        if (hasPendingDecode_)
            pendingDecode_ = { rec.id, rec.filePath, rec.bpm, rec.form == stash::SampleForm::Loop, triggerPlayback, nextGen };
    }
    decodeWake_.notify_one();
}

void StashAudioProcessor::decodeLoop() {
    while (!stopDecode_.load(std::memory_order_acquire)) {
        DecodeJob job;
        {
            std::unique_lock<std::mutex> dk(decodeMutex_);
            decodeWake_.wait(dk, [this] { return hasPendingDecode_ || stopDecode_.load(std::memory_order_acquire); });
            if (stopDecode_.load(std::memory_order_acquire)) return;
            job = pendingDecode_;
            hasPendingDecode_ = false;
        }

        if (job.gen != decodeReqGen_.load(std::memory_order_acquire))
            continue;

        const File f(job.filePath);
        auto clip = std::make_unique<stash::AuditionClip>();
        WaveformSnapshot wave;
        String err;

        try { // an exception escaping this thread would take the whole host down
        if (!f.existsAsFile()) {
            err = "File not found on disk";
        } else {
            std::unique_ptr<AudioFormatReader> reader(formatManager_.createReaderFor(f));
            if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0) {
                err = "Unsupported or unreadable audio format";
            } else {
                // Cap audition preview memory at 60 seconds
                const int64 maxFrames = static_cast<int64>(reader->sampleRate * 60.0);
                const int numFrames = static_cast<int>(jmin<int64>(reader->lengthInSamples, maxFrames));
                const int nCh = static_cast<int>(jlimit<int64>(1, 2, static_cast<int64>(reader->numChannels)));

                AudioBuffer<float> tmp(nCh, numFrames);
                if (!reader->read(&tmp, 0, numFrames, 0, true, nCh > 1))
                    throw std::runtime_error("Incomplete preview");

                clip->L.resize(static_cast<std::size_t>(numFrames));
                clip->R.resize(static_cast<std::size_t>(numFrames));
                std::copy_n(tmp.getReadPointer(0), numFrames, clip->L.data());
                if (nCh > 1)
                    std::copy_n(tmp.getReadPointer(1), numFrames, clip->R.data());
                else
                    clip->R = clip->L;

                clip->sampleRate = reader->sampleRate;
                clip->detectedBpm = job.bpm;
                clip->isLoop = job.isLoop;

                stash::AuditionEngine::buildWaveform(clip->L, clip->R, 512, clip->waveLo, clip->waveHi, clip->waveRms);
                wave.waveLo = clip->waveLo;
                wave.waveHi = clip->waveHi;
                wave.waveRms = clip->waveRms;
                wave.durationSec = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
                wave.sampleRate = static_cast<int>(reader->sampleRate);
                wave.numChannels = static_cast<int>(reader->numChannels);
            }
        }
        } catch (...) {
            err = "Couldn't decode this file";
        }

        {
            std::lock_guard<std::mutex> dk(decodeMutex_);
            if (job.gen != decodeReqGen_.load(std::memory_order_acquire)) continue;
            decodedClip_ = std::move(clip);
            decodedWave_ = std::move(wave);
            decodedId_ = job.sampleId;
            decodedErr_ = err;
            decodedAutoTrigger_ = job.autoTrigger;
            hasDecodedResult_ = true;
        }
    }
}

void StashAudioProcessor::togglePlay() {
    if (engine_.isPlaying()) {
        engine_.stop();
        return;
    }
    std::string id;
    {
        std::lock_guard<std::mutex> ck(clipMutex_);
        if (hasPreview_) {
            engine_.trigger();
            return;
        }
        id = selectedId_;
    }
    if (!id.empty()) selectSample(id, true);
}

void StashAudioProcessor::stopPreview() {
    engine_.stop();
}

void StashAudioProcessor::seekNormalized(double norm01) {
    engine_.seekNormalized(norm01);
}

std::string StashAudioProcessor::selectedSampleId() const {
    std::lock_guard<std::mutex> ck(clipMutex_);
    return selectedId_;
}

bool StashAudioProcessor::selectedSampleRecord(stash::SampleRecord& out) const {
    std::string id;
    {
        std::lock_guard<std::mutex> ck(clipMutex_);
        id = selectedId_;
    }
    if (id.empty()) return false;
    return findSampleById(id, out);
}

String StashAudioProcessor::auditionStatus() const {
    std::lock_guard<std::mutex> ck(clipMutex_);
    return auditionStatus_;
}

StashAudioProcessor::WaveformSnapshot StashAudioProcessor::waveformSnapshot() const {
    std::lock_guard<std::mutex> ck(clipMutex_);
    return waveform_;
}

void StashAudioProcessor::publishClipLocked(std::unique_ptr<stash::AuditionClip> clip, bool startNow) {
    hasPreview_ = clip && !clip->empty();
    engine_.setClip(std::move(clip), startNow);
}

void StashAudioProcessor::timerCallback() {
    installCompletedScan();
    installCompletedExport();

    // Install decoded audio clip safely on message thread
    bool gotDecoded = false;
    std::unique_ptr<stash::AuditionClip> newClip;
    WaveformSnapshot newWave;
    std::string newId;
    String newErr;
    bool autoTrig = false;

    {
        std::lock_guard<std::mutex> dk(decodeMutex_);
        if (hasDecodedResult_) {
            newClip = std::move(decodedClip_);
            newWave = std::move(decodedWave_);
            newId = std::move(decodedId_);
            newErr = std::move(decodedErr_);
            autoTrig = decodedAutoTrigger_;
            hasDecodedResult_ = false;
            gotDecoded = true;
        }
    }

    if (gotDecoded) {
        const bool ok = newErr.isEmpty() && newClip != nullptr && !newClip->empty();
        {
            std::lock_guard<std::mutex> ck(clipMutex_);
            if (newId == selectedId_) {
                publishClipLocked(ok ? std::move(newClip) : nullptr, ok && autoTrig);
                if (ok) {
                    waveform_.waveLo = std::move(newWave.waveLo);
                    waveform_.waveHi = std::move(newWave.waveHi);
                    waveform_.waveRms = std::move(newWave.waveRms);
                    waveform_.durationSec = newWave.durationSec;
                    waveform_.sampleRate = newWave.sampleRate;
                    waveform_.numChannels = newWave.numChannels;
                    ++waveform_.serial;
                    auditionStatus_ = {};
                } else {
                    waveform_.waveLo.clear();
                    waveform_.waveHi.clear();
                    waveform_.waveRms.clear();
                    waveform_.durationSec = 0.0;
                    ++waveform_.serial;
                    auditionStatus_ = newErr;
                }
            }
        }
        waveformChanged.sendChangeMessage();
    }
}

stash::FilterState StashAudioProcessor::currentFilterState() const {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    return filterState_;
}

void StashAudioProcessor::setFilterState(const stash::FilterState& fs) {
    std::lock_guard<std::mutex> lk(libraryMutex_);
    filterState_ = fs;
}

// ============================================================================
// State Save / Restore
// ============================================================================

void StashAudioProcessor::getStateInformation(MemoryBlock& destData) {
    auto state = apvts.copyState();
    presets_->storeInto(state);
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        state.setProperty("selAuthor", String(filterState_.selectedAuthor), nullptr);
        state.setProperty("selPack", String(filterState_.selectedPack), nullptr);
        state.setProperty("selPackType", String(filterState_.selectedPackType), nullptr);
        state.setProperty("formFilter", filterState_.formFilter, nullptr);
        state.setProperty("catFilter", filterState_.categoryFilter, nullptr);
        state.setProperty("subTypeFilter", String(filterState_.subTypeFilter), nullptr);
        state.setProperty("keyFilter", String(filterState_.keyFilter), nullptr);
        state.setProperty("bpmRange", filterState_.bpmRangeIdx, nullptr);
        state.setProperty("favOnly", filterState_.favoritesOnly, nullptr);
        state.setProperty("sortBy", static_cast<int>(filterState_.sortBy), nullptr);
        state.setProperty("sortAsc", filterState_.sortAscending, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void StashAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        if (cua::adoptSession(*xml, apvts)) {
            const auto tree = ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            presets_->restoreFromState(tree);
            undo.clearUndoHistory();

            stash::FilterState fs;
            fs.selectedAuthor = tree.getProperty("selAuthor", "").toString().toStdString();
            fs.selectedPack = tree.getProperty("selPack", "").toString().toStdString();
            fs.selectedPackType = tree.getProperty("selPackType", "").toString().toStdString();
            fs.formFilter = static_cast<int>(tree.getProperty("formFilter", -1));
            fs.categoryFilter = stash::savedCategory(static_cast<int>(tree.getProperty("catFilter", -1)));
            fs.subTypeFilter = tree.getProperty("subTypeFilter", "").toString().toStdString();
            fs.keyFilter = tree.getProperty("keyFilter", "").toString().toStdString();
            fs.bpmRangeIdx = static_cast<int>(tree.getProperty("bpmRange", 0));
            fs.favoritesOnly = static_cast<bool>(tree.getProperty("favOnly", false));
            fs.sortBy = static_cast<stash::SortBy>(static_cast<int>(tree.getProperty("sortBy", 0)));
            fs.sortAscending = static_cast<bool>(tree.getProperty("sortAsc", true));
            setFilterState(fs);
            libraryChanged.sendChangeMessage();
        }
    }
}

// ============================================================================
// Demo library for Snapshot / UI Verification
// ============================================================================

void StashAudioProcessor::loadDemoLibraryForSnapshot() {
    const std::string spliceRoot = "/Users/emad/Splice/Sounds";
    const std::string icloudRoot = "/Users/emad/Library/Mobile Documents/com~apple~CloudDocs/Sample Packs";

    std::vector<stash::SourceFolder> srcs {
        { spliceRoot, "Splice", true },
        { icloudRoot, "iCloud Drive", true }
    };

    auto mk = [&](const std::string& author, const std::string& pack, const std::string& ptype,
                  stash::SampleForm form, stash::SampleCategory cat, const std::string& name,
                  double bpm, const std::string& key, double dur, const std::string& srcLbl,
                  bool fav = false, bool cloud = false) {
        stash::SampleRecord r;
        const std::string& sRoot = (srcLbl == "Splice") ? spliceRoot : icloudRoot;
        r.filePath = sRoot + "/" + author + "/" + pack + "/" + name + ".wav";
        r.id = stash::makeSampleId(r.filePath);
        r.displayName = name;
        r.extension = ".wav";
        r.sourceRoot = sRoot;
        r.sourceLabel = srcLbl;
        r.packKey = author + "|" + pack;
        r.author = author;
        r.packName = pack;
        r.packType = ptype;
        r.form = form;
        r.category = cat;
        r.bpm = bpm;
        r.musicalKey = key;
        r.durationSec = dur;
        r.sampleRate = 48000;
        r.numChannels = 2;
        r.bitsPerSample = 24;
        r.favorite = fav;
        r.cloudOnly = cloud;
        stash::AudioFeatures heard;
        heard.valid = true;
        heard.sideRatio = 0.05f;
        r.subTypes = stash::detectSubTypes(r, &heard);
        r.classifierVersion = stash::kClassifierVersion;
        return r;
    };

    std::vector<stash::SampleRecord> demo {
        // KSHMR
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::OneShot, stash::SampleCategory::Kicks, "KSHMR_BigRoom_Kick_01_F", 0.0, "F", 0.42, "Splice", true),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::OneShot, stash::SampleCategory::Kicks, "KSHMR_Punchy_Kick_04", 0.0, "", 0.36, "Splice", false),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::OneShot, stash::SampleCategory::Snares, "KSHMR_Acoustic_Snare_07", 0.0, "", 0.38, "Splice"),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::OneShot, stash::SampleCategory::Claps, "KSHMR_Crisp_Clap_12", 0.0, "", 0.29, "Splice", true),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::OneShot, stash::SampleCategory::Hats, "KSHMR_Open_Hat_03", 0.0, "", 0.48, "Splice"),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::OneShot, stash::SampleCategory::FxRisers, "KSHMR_Sweep_Up_4Bar_128bpm", 128.0, "", 3.75, "Splice"),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::Loop, stash::SampleCategory::Tops, "KSHMR_Top_Loop_128_09", 128.0, "", 3.75, "Splice"),
        mk("KSHMR", "Sounds of KSHMR Vol 4", "House", stash::SampleForm::Loop, stash::SampleCategory::Percussion, "KSHMR_Bongo_Groove_126", 126.0, "", 3.81, "Splice"),
        // Toolroom
        mk("Toolroom", "Mark Knight House Essentials", "Tech House", stash::SampleForm::Loop, stash::SampleCategory::Tops, "TR_MK_126_Top_Loop_01", 126.0, "", 3.81, "Splice", true),
        mk("Toolroom", "Mark Knight House Essentials", "Tech House", stash::SampleForm::Loop, stash::SampleCategory::FullDrums, "TR_MK_126_Full_Groove_04", 126.0, "", 7.62, "Splice"),
        mk("Toolroom", "Mark Knight House Essentials", "Tech House", stash::SampleForm::Loop, stash::SampleCategory::Hats, "TR_MK_126_OpenHat_Loop_02", 126.0, "", 3.81, "Splice"),
        mk("Toolroom", "Mark Knight House Essentials", "Tech House", stash::SampleForm::Loop, stash::SampleCategory::Bass, "TR_MK_126_Rolling_Bass_Am", 126.0, "Am", 3.81, "Splice"),
        mk("Toolroom", "Mark Knight House Essentials", "Tech House", stash::SampleForm::OneShot, stash::SampleCategory::Kicks, "TR_MK_Club_Kick_02", 0.0, "", 0.34, "Splice"),
        mk("Toolroom", "Mark Knight House Essentials", "Tech House", stash::SampleForm::OneShot, stash::SampleCategory::Claps, "TR_MK_Tight_Clap_05", 0.0, "", 0.25, "Splice"),
        // DECAP
        mk("DECAP", "Drums That Knock Vol. 9", "Trap / Hip-Hop", stash::SampleForm::OneShot, stash::SampleCategory::Kicks, "DECAP_Kick_Knock_01", 0.0, "", 0.44, "iCloud Drive", true),
        mk("DECAP", "Drums That Knock Vol. 9", "Trap / Hip-Hop", stash::SampleForm::OneShot, stash::SampleCategory::Snares, "DECAP_Snare_Crack_08", 0.0, "", 0.31, "iCloud Drive"),
        mk("DECAP", "Drums That Knock Vol. 9", "Trap / Hip-Hop", stash::SampleForm::OneShot, stash::SampleCategory::Sub808, "DECAP_808_Clean_Cm", 0.0, "Cm", 1.35, "iCloud Drive", true),
        mk("DECAP", "Drums That Knock Vol. 9", "Trap / Hip-Hop", stash::SampleForm::OneShot, stash::SampleCategory::Hats, "DECAP_Closed_Hat_11", 0.0, "", 0.14, "iCloud Drive"),
        mk("DECAP", "Drums That Knock Vol. 9", "Trap / Hip-Hop", stash::SampleForm::Loop, stash::SampleCategory::FullDrums, "DECAP_Drum_Break_94bpm", 94.0, "", 5.10, "iCloud Drive", false, true),
        // Sample Magic
        mk("Sample Magic", "Minimal & Deep Tech", "Minimal / Deep Tech", stash::SampleForm::Loop, stash::SampleCategory::Tops, "SM_MDT_127_Tops_06", 127.0, "", 3.78, "Splice"),
        mk("Sample Magic", "Minimal & Deep Tech", "Minimal / Deep Tech", stash::SampleForm::Loop, stash::SampleCategory::Synths, "SM_MDT_127_Chord_Stab_F#m", 127.0, "F#m", 3.78, "Splice"),
        mk("Sample Magic", "Minimal & Deep Tech", "Minimal / Deep Tech", stash::SampleForm::OneShot, stash::SampleCategory::Percussion, "SM_MDT_Wood_Perc_03", 0.0, "", 0.22, "Splice"),
        // Black Octopus
        mk("Black Octopus", "Leviathan 3", "Dubstep / Bass", stash::SampleForm::OneShot, stash::SampleCategory::Kicks, "BOS_Lev3_Kick_Sub_05", 0.0, "", 0.41, "iCloud Drive"),
        mk("Black Octopus", "Leviathan 3", "Dubstep / Bass", stash::SampleForm::OneShot, stash::SampleCategory::Percussion, "BOS_Lev3_Crash_Long_02", 0.0, "", 2.40, "iCloud Drive"),
        mk("Black Octopus", "Leviathan 3", "Dubstep / Bass", stash::SampleForm::OneShot, stash::SampleCategory::Toms, "BOS_Lev3_Floor_Tom_01", 0.0, "", 0.55, "iCloud Drive"),
        // Splice Originals
        mk("Splice Originals", "Midnight UKG", "UK Garage", stash::SampleForm::Loop, stash::SampleCategory::FullDrums, "SO_UKG_132_Skippy_Beat_03", 132.0, "", 3.64, "Splice"),
        mk("Splice Originals", "Midnight UKG", "UK Garage", stash::SampleForm::Loop, stash::SampleCategory::Vocals, "SO_UKG_132_Vocal_Chop_Dm", 132.0, "Dm", 3.64, "Splice", true),
        mk("Splice Originals", "Midnight UKG", "UK Garage", stash::SampleForm::Loop, stash::SampleCategory::Instruments, "SO_UKG_132_Rhodes_Chords_Dm", 132.0, "Dm", 7.27, "Splice"),
        // Riemann Kollektion
        mk("Riemann Kollektion", "Berlin Techno 4", "Techno", stash::SampleForm::Loop, stash::SampleCategory::Tops, "RIEM_BT4_134_Industrial_Top", 134.0, "", 3.58, "iCloud Drive"),
        mk("Riemann Kollektion", "Berlin Techno 4", "Techno", stash::SampleForm::OneShot, stash::SampleCategory::Kicks, "RIEM_BT4_Rumble_Kick_02", 0.0, "", 0.52, "iCloud Drive")
    };

    const std::string firstId = demo[8].id; // TR_MK_126_Top_Loop_01
    {
        std::lock_guard<std::mutex> lk(libraryMutex_);
        index_.setSources(std::move(srcs));
        index_.setRecords(std::move(demo));
        filterState_ = {};
        filterState_.selectedAuthor = "Toolroom";
        lastScanSummary_ = String::fromUTF8("30 samples \xc2\xb7 7 authors \xc2\xb7 Splice & iCloud Drive");
    }

    // Populate a rich studio waveform in the display well for snapshot rendering
    constexpr int kSr = 48000;
    constexpr int kLen = 48000 * 2;
    auto clip = std::make_unique<stash::AuditionClip>();
    clip->L.resize(kLen);
    clip->R.resize(kLen);
    clip->sampleRate = kSr;
    clip->detectedBpm = 126.0;
    clip->isLoop = true;

    for (int i = 0; i < kLen; ++i) {
        const double t = static_cast<double>(i) / kSr;
        const double beat = std::fmod(t * (126.0 / 60.0), 1.0);
        const double off = std::fmod(t * (126.0 / 60.0) + 0.5, 1.0);
        const double kick = 0.72 * std::exp(-beat * 14.0) * std::sin(6.2831853 * 58.0 * beat);
        const double hat = 0.36 * std::exp(-off * 24.0) * std::sin(6.2831853 * 2100.0 * t + 1.5 * std::sin(6.2831853 * 430.0 * t));
        const double perc = 0.28 * std::exp(-std::fmod(t * 8.4, 1.0) * 18.0) * std::sin(6.2831853 * 780.0 * t);
        const float s = static_cast<float>(kick + hat + perc);
        clip->L[static_cast<std::size_t>(i)] = s;
        clip->R[static_cast<std::size_t>(i)] = s * 0.96f;
    }
    stash::AuditionEngine::buildWaveform(clip->L, clip->R, 512, clip->waveLo, clip->waveHi, clip->waveRms);

    {
        std::lock_guard<std::mutex> ck(clipMutex_);
        selectedId_ = firstId;
        waveform_.waveLo = clip->waveLo;
        waveform_.waveHi = clip->waveHi;
        waveform_.waveRms = clip->waveRms;
        waveform_.durationSec = 3.81;
        waveform_.sampleRate = 48000;
        waveform_.numChannels = 2;
        ++waveform_.serial;
        publishClipLocked(std::move(clip), false);
        engine_.ui.playheadNorm.store(0.37f, std::memory_order_relaxed);
    }

    librarySerial_.fetch_add(1, std::memory_order_relaxed);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new StashAudioProcessor();
}
