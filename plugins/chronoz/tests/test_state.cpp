// A restored session's vocal and warp markers change together, and a save before the restore runs
// writes the restored session, not the previous one.
#include "../plugin/ChronozProcessor.h"
#include "TestHarness.h"
#include "ChainedUpExport.h"

#include <juce_events/juce_events.h>
#include <thread>

namespace {
struct Juce { Juce() { static auto* i = new juce::ScopedJuceInitialiser_GUI(); (void) i; } };

juce::File writeVocal(const juce::String& name) {
    const double fs = 44100.0;
    juce::AudioBuffer<float> b(1, (int) (2 * fs));
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample(0, i, (i % 22050 < 2000) ? 0.4f * std::sin(0.06f * (float) i) : 0.0f);
    auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name);
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os(f.createOutputStream().release());
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(os, juce::AudioFormatWriterOptions().withSampleRate(fs).withNumChannels(1).withBitsPerSample(16)));
    w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
    return f;
}

// p's current state with the vocal path (empty: none) and `markers` warp markers
juce::MemoryBlock session(ChronozAudioProcessor& p, const juce::String& path, int markers) {
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    auto state = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize()));
    if (path.isEmpty()) state.removeProperty("vocalPath", nullptr);
    else state.setProperty("vocalPath", path, nullptr);
    state.removeChild(state.getChildWithName("UserMarkers"), nullptr);
    juce::ValueTree um("UserMarkers");
    for (int i = 0; i < markers; ++i) {
        juce::ValueTree m("M");
        m.setProperty("srcSec", 0.5 + i, nullptr);
        m.setProperty("targetBeat", 1.0 + i, nullptr);
        um.addChild(m, -1, nullptr);
    }
    state.addChild(um, -1, nullptr);
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary(*state.createXml(), out);
    return out;
}

juce::ValueTree saved(ChronozAudioProcessor& p) {
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    return juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize()));
}

void restoreFromHostThread(ChronozAudioProcessor& p, const juce::MemoryBlock& mb) {
    std::thread t([&] { p.setStateInformation(mb.getData(), (int) mb.getSize()); }); // deferred to the message thread
    t.join();
}
void settle(ChronozAudioProcessor& p) {
    for (int i = 0; i < 100; ++i) {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        if (!p.isBusy() && i > 2) break;
    }
}
} // namespace

TEST(missing_vocal_restore_clears_the_old_vocal_and_keeps_path_and_markers) {
    Juce j;
    ChronozAudioProcessor p;
    const auto a = writeVocal("chronoz_state_a.wav");
    p.loadVocalFile(a);
    settle(p);
    CHECK(p.hasVocal());
    const juce::String missing = "/nonexistent/chronoz_missing.wav";
    const auto mb = session(p, missing, 2);

    restoreFromHostThread(p, mb);
    auto s = saved(p); // the host saves before the restore has run
    CHECK(s.getProperty("vocalPath").toString() == missing);
    CHECK(s.getChildWithName("UserMarkers").getNumChildren() == 2);

    settle(p);
    CHECK(!p.hasVocal());               // not the old vocal under the new markers
    CHECK(p.lastError().isNotEmpty());
    s = saved(p);
    CHECK(s.getProperty("vocalPath").toString() == missing); // still findable next time
    CHECK(s.getChildWithName("UserMarkers").getNumChildren() == 2);
    a.deleteFile();
}

TEST(empty_path_restore_clears_the_old_vocal) {
    Juce j;
    ChronozAudioProcessor p;
    const auto a = writeVocal("chronoz_state_b.wav");
    p.loadVocalFile(a);
    settle(p);
    CHECK(p.hasVocal());
    restoreFromHostThread(p, session(p, {}, 0));
    settle(p);
    CHECK(!p.hasVocal());
    CHECK(!saved(p).hasProperty("vocalPath"));
    a.deleteFile();
}

TEST(good_restore_loads_the_vocal_with_its_markers) {
    Juce j;
    ChronozAudioProcessor p;
    const auto a = writeVocal("chronoz_state_c.wav"), b = writeVocal("chronoz_state_d.wav");
    p.loadVocalFile(a);
    settle(p);
    CHECK(p.hasVocal());
    restoreFromHostThread(p, session(p, b.getFullPathName(), 1));
    CHECK(saved(p).getProperty("vocalPath").toString() == b.getFullPathName());
    settle(p);
    CHECK(p.hasVocal());
    CHECK(p.vocalName() == "chronoz_state_d");
    const auto s = saved(p);
    CHECK(s.getProperty("vocalPath").toString() == b.getFullPathName());
    CHECK(s.getChildWithName("UserMarkers").getNumChildren() == 1);
    a.deleteFile();
    b.deleteFile();
}


TEST(automatic_exports_keep_prior_takes_and_only_explicit_saves_replace) {
    Juce j;
    juce::TemporaryFile folder;
    CHECK(folder.getFile().createDirectory().wasOk());
    const auto wav = folder.getFile().getChildFile("vocal.wav");
    const auto midi = folder.getFile().getChildFile("notes.mid");
    CHECK(wav.replaceWithText("original"));
    CHECK(midi.replaceWithText("original"));

    juce::AudioBuffer<float> audio(2, 128);
    audio.clear();
    const auto first = cua::exportStereoWav(wav, audio, 48000.0);
    const auto second = cua::exportStereoWav(wav, audio, 48000.0);
    CHECK(first.existsAsFile() && second.existsAsFile() && first != second);
    CHECK(wav.loadFileAsString() == "original");

    juce::MidiFile notes;
    notes.setTicksPerQuarterNote(960);
    juce::MidiMessageSequence seq;
    seq.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f));
    notes.addTrack(seq);
    const auto take = cua::exportMidiTake(midi, notes);
    CHECK(take.existsAsFile() && midi.loadFileAsString() == "original");
    auto stream = take.createInputStream();
    juce::MidiFile read;
    CHECK(stream && read.readFrom(*stream) && read.getNumTracks() == 1);

    const auto mode = cua::WavDestination::explicitSave;
    CHECK(cua::exportStereoWav(wav, {}, 48000.0, mode) == juce::File());
    CHECK(wav.loadFileAsString() == "original");
    CHECK(cua::exportStereoWav(wav, audio, 48000.0, mode) == wav);
    CHECK(wav.hasIdenticalContentTo(first));
}

TEST(newest_vocal_wins_and_failed_manual_load_preserves_it) {
    Juce j;
    ChronozAudioProcessor p;
    const auto first = writeVocal("chronoz_first.wav"), last = writeVocal("chronoz_last.wav");
    p.loadVocalFile(first);
    restoreFromHostThread(p, session(p, first.getFullPathName(), 2));
    CHECK(saved(p).getChildWithName("UserMarkers").getNumChildren() == 2);
    p.loadVocalFile(last); // supersedes both the decode and the queued restore
    CHECK(p.isBusy());
    CHECK(saved(p).getProperty("vocalPath").toString() == last.getFullPathName());
    CHECK(saved(p).getChildWithName("UserMarkers").getNumChildren() == 0);
    settle(p);
    CHECK(p.hasVocal() && p.vocalName() == "chronoz_last");
    last.deleteFile();
    p.loadVocalFile(last);
    settle(p);
    CHECK(p.hasVocal() && p.vocalName() == "chronoz_last" && p.lastError().isNotEmpty());
    first.deleteFile();
}

TEST(immediate_save_reopens_pending_manual_vocal_with_its_own_markers) {
    Juce j;
    ChronozAudioProcessor p, reopened;
    const auto a = writeVocal("chronoz_manual_a.wav"), b = writeVocal("chronoz_manual_b.wav");
    p.loadVocalFile(a, {{ 0.5, 1.0, true, true }});
    settle(p);
    CHECK(p.hasVocal());

    p.loadVocalFile(b);
    const auto plain = saved(p);
    CHECK(plain.getProperty("vocalPath").toString() == b.getFullPathName());
    CHECK(plain.getChildWithName("UserMarkers").getNumChildren() == 0);

    p.loadVocalFile(b, {{ 0.75, 2.5, true, true }});
    juce::MemoryBlock mb;
    std::thread host([&] { p.getStateInformation(mb); });
    host.join(); // the message thread has not installed the decode yet
    reopened.setStateInformation(mb.getData(), (int) mb.getSize());
    settle(reopened);
    CHECK(reopened.hasVocal() && reopened.vocalName() == "chronoz_manual_b");
    const auto markers = saved(reopened).getChildWithName("UserMarkers");
    CHECK(markers.getNumChildren() == 1);
    CHECK((double) markers.getChild(0).getProperty("srcSec") == 0.75);
    CHECK((double) markers.getChild(0).getProperty("targetBeat") == 2.5);

    reopened.loadVocalFile(juce::File("/nonexistent/chronoz_manual.wav"));
    settle(reopened);
    const auto fallback = saved(reopened);
    CHECK(fallback.getProperty("vocalPath").toString() == b.getFullPathName());
    CHECK(fallback.getChildWithName("UserMarkers").getNumChildren() == 1);
    a.deleteFile();
    b.deleteFile();
}
