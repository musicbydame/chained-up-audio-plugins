#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <filesystem>

namespace cua {

// Automatic exports may already be referenced by an open DAW project. Publish
// the completed file without replacing a take, even if another instance races us.
inline juce::File publishTake(const juce::TemporaryFile& temp) {
    namespace fs = std::filesystem;
    const auto path = [](const juce::File& file) { return fs::u8path(file.getFullPathName().toRawUTF8()); };
    const auto src = path(temp.getFile());
    for (int attempt = 0; attempt < 16; ++attempt) {
        const auto dest = temp.getTargetFile().getNonexistentSibling();
        std::error_code ec;
        fs::create_hard_link(src, path(dest), ec);
        if (!ec) return dest; // temp's destructor removes just the temporary name
        if (ec == std::errc::file_exists) continue;
        // External volumes may not support hard links.
        if (fs::copy_file(src, path(dest), fs::copy_options::none, ec)) return dest;
        if (ec != std::errc::file_exists) break;
    }
    return {};
}

inline juce::File exportMidiTake(const juce::File& dest, const juce::MidiFile& midi) {
    juce::TemporaryFile temp(dest);
    {
        juce::FileOutputStream out(temp.getFile());
        if (!out.openedOk() || !midi.writeTo(out)) return {};
        out.flush();
        if (out.getStatus().failed()) return {};
    }
    return publishTake(temp);
}

enum class WavDestination { newTake, explicitSave };

inline juce::File exportStereoWav(const juce::File& dest, const juce::AudioBuffer<float>& audio,
                                  double rate, WavDestination mode = WavDestination::newTake) {
    if (audio.getNumChannels() != 2 || audio.getNumSamples() <= 0 || !dest.getParentDirectory().createDirectory()) return {};
    juce::TemporaryFile temp(dest);
    juce::WavAudioFormat wav;
    {
        std::unique_ptr<juce::OutputStream> stream(temp.getFile().createOutputStream());
        if (!stream) return {};
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        if (!writer || !writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()) || !writer->flush()) return {};
    }
    // The WAV header is finalized on close. Check it and the payload length before replacing a user file.
    {
        auto in = temp.getFile().createInputStream();
        if (!in) return {};
        std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(in.release(), true));
        if (!reader || reader->lengthInSamples != audio.getNumSamples() || reader->numChannels != 2
            || temp.getFile().getSize() < 44 + 6LL * audio.getNumSamples()) return {};
    }
    if (mode == WavDestination::explicitSave)
        return temp.overwriteTargetFileWithTemporary() ? dest : juce::File();
    return publishTake(temp);
}

} // namespace cua
