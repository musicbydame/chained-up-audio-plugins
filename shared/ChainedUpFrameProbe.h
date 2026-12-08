#pragma once
// For the snapshot tools' --live mode: shows an editor in a real window while audio keeps
// playing, and reports the frame rate it actually draws at and the UI thread's CPU per frame.
// The window goes on the fastest display (CoreVideo knows each display's refresh rate), so a
// 120/144/180 Hz monitor shows whether the editor keeps up with it.

#include <juce_audio_processors/juce_audio_processors.h>

#if JUCE_MAC
 #include <CoreGraphics/CoreGraphics.h>
 #include <CoreVideo/CoreVideo.h>
 #include <mach/mach.h>
#endif

#include <atomic>
#include <chrono>
#include <thread>

namespace cua {

inline double uiThreadCpuSeconds() {
#if JUCE_MAC
    thread_basic_info_data_t info {};
    mach_msg_type_number_t n = THREAD_BASIC_INFO_COUNT;
    const auto self = mach_thread_self();
    thread_info(self, THREAD_BASIC_INFO, (thread_info_t) &info, &n);
    mach_port_deallocate(mach_task_self(), self);
    return info.user_time.seconds + info.user_time.microseconds * 1e-6 + info.system_time.seconds + info.system_time.microseconds * 1e-6;
#else
    return 0.0;
#endif
}

// The fastest display: its rectangle in global coordinates (points) and refresh rate.
inline std::pair<juce::Rectangle<int>, double> fastestDisplay() {
    juce::Rectangle<int> area;
    double best = 0.0;
#if JUCE_MAC
    CGDirectDisplayID ids[16];
    uint32_t count = 0;
    CGGetActiveDisplayList(16, ids, &count);
    for (uint32_t i = 0; i < count; ++i) {
        CVDisplayLinkRef link = nullptr;
        if (CVDisplayLinkCreateWithCGDisplay(ids[i], &link) != kCVReturnSuccess) continue;
        const CVTime t = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(link);
        CVDisplayLinkRelease(link);
        const double hz = t.timeValue > 0 ? (double) t.timeScale / (double) t.timeValue : 0.0;
        if (hz > best) {
            best = hz;
            const CGRect b = CGDisplayBounds(ids[i]);
            area = { (int) b.origin.x, (int) b.origin.y, (int) b.size.width, (int) b.size.height };
        }
    }
#endif
    return { area, best };
}

struct FrameCounter : juce::Component {
    explicit FrameCounter(juce::Component& c) : content(c) {
        addAndMakeVisible(c);
        setSize(c.getWidth(), c.getHeight());
    }
    void resized() override { content.setBounds(getLocalBounds()); }
    void paintOverChildren(juce::Graphics&) override { ++frames; } // once per drawn frame
    juce::Component& content;
    int frames = 0;
};

// Replays `blocks` (recorded input) through `proc` at real-time speed on a background thread,
// with the editor open, and prints the drawn frame rate and UI CPU at the default size and
// at 1.5x. Call from the message thread.
inline void runLive(juce::AudioProcessor& proc, juce::AudioProcessorEditor& ed, const std::vector<juce::AudioBuffer<float>>& blocks,
                    double seconds, double fs) {
    std::atomic<bool> run { true };
    std::thread audio([&] {
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b;
        size_t i = 0;
        auto next = std::chrono::steady_clock::now();
        while (run.load() && !blocks.empty()) {
            b.makeCopyOf(blocks[i++ % blocks.size()], true);
            proc.processBlock(b, midi);
            next += std::chrono::microseconds((long long) (1e6 * b.getNumSamples() / fs));
            std::this_thread::sleep_until(next);
        }
    });

    const auto fastest = fastestDisplay();
    const auto area = fastest.first;
    const double hz = fastest.second;
    FrameCounter counter(ed);
    juce::DocumentWindow w(proc.getName() + " live", juce::Colours::white, 0);
    w.setUsingNativeTitleBar(true);
    w.setResizable(true, false);
    w.setContentNonOwned(&counter, true);
    if (!area.isEmpty()) w.setTopLeftPosition(area.getX() + 60, area.getY() + 60);
    w.setVisible(true);
    w.toFront(true);

    auto measure = [&](const char* label) {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(600); // settle
        counter.frames = 0;
        const double cpu0 = uiThreadCpuSeconds();
        const auto t0 = std::chrono::steady_clock::now();
        juce::MessageManager::getInstance()->runDispatchLoopUntil((int) (seconds * 1000.0));
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double cpu = uiThreadCpuSeconds() - cpu0;
        const int f = counter.frames;
        std::printf("live %-10s %4dx%-4d on a %.0f Hz display: %.1f fps drawn, UI thread %.3f %% CPU, %.2f ms per frame\n", label,
                    ed.getWidth(), ed.getHeight(), hz, f / secs, 100.0 * cpu / secs, f > 0 ? 1000.0 * cpu / f : 0.0);
    };
    measure("default");
    w.setSize(w.getWidth() * 3 / 2, w.getHeight() * 3 / 2);
    measure("1.5x");

    run = false;
    audio.join();
    w.clearContentComponent();
}

} // namespace cua
