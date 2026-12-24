#include "InhaleEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace inhale {

namespace {
double coefMs(double fs, double ms) { return std::exp(-1.0 / (fs * ms * 0.001)); }
} // namespace

void spectrum(const float* const* x, int numCh, int len, double fs, std::vector<float>& avgDb, std::vector<uint8_t>& spectro) {
    constexpr int N = 2048;
    avgDb.assign(kSpecPoints, -120.0f);
    spectro.assign((size_t) kSpecCols * kSpecPoints, 0);
    if (len <= 0 || numCh <= 0 || fs <= 0.0) return;
    velvet::Fft fft;
    fft.prepare(N);
    fft.setSize(N);
    std::vector<float> win(N), work(N), re(N / 2 + 1), im(N / 2 + 1), mag(N / 2 + 1);
    double wsum = 0.0;
    for (int i = 0; i < N; ++i) { win[(size_t) i] = 0.5f - 0.5f * std::cos(6.283185307f * (float) i / (float) N); wsum += win[(size_t) i]; }
    const float norm = (float) (2.0 / wsum);
    // each point: the loudest bin halfway to its neighbours, or the two nearest bins interpolated
    struct Map { int k0, k1; float frac; bool interp; };
    std::vector<Map> map(kSpecPoints);
    const double binHz = fs / N, ratio = std::pow(1000.0, 0.5 / (kSpecPoints - 1));
    for (int i = 0; i < kSpecPoints; ++i) {
        const double f = specPointHz(i), lo = f / ratio / binHz, hi = f * ratio / binHz;
        if (hi - lo < 2.0) {
            const double b = std::min(f / binHz, (double) (N / 2 - 1));
            map[(size_t) i] = { (int) b, (int) b + 1, (float) (b - std::floor(b)), true };
        } else {
            const int k0 = std::clamp((int) std::ceil(lo), 0, N / 2), k1 = std::clamp((int) std::floor(hi), k0, N / 2);
            map[(size_t) i] = { k0, k1, 0.0f, false };
        }
    }
    std::vector<double> power(kSpecPoints, 0.0);
    for (int c = 0; c < kSpecCols; ++c) {
        const long centre = (long) ((c + 0.5) / kSpecCols * len), start = centre - N / 2;
        for (int i = 0; i < N; ++i) {
            const long k = start + i;
            float v = 0.0f;
            if (k >= 0 && k < len)
                for (int ch = 0; ch < numCh; ++ch) v += x[ch][k];
            work[(size_t) i] = v / (float) numCh * win[(size_t) i];
        }
        fft.forward(work.data(), re.data(), im.data());
        for (int b = 0; b <= N / 2; ++b) mag[(size_t) b] = std::sqrt(re[(size_t) b] * re[(size_t) b] + im[(size_t) b] * im[(size_t) b]) * norm;
        auto* row = spectro.data() + (size_t) c * kSpecPoints;
        for (int i = 0; i < kSpecPoints; ++i) {
            const auto& m = map[(size_t) i];
            float a;
            if (m.interp) a = mag[(size_t) m.k0] * (1.0f - m.frac) + mag[(size_t) m.k1] * m.frac;
            else { a = 0.0f; for (int k = m.k0; k <= m.k1; ++k) a = std::max(a, mag[(size_t) k]); }
            power[(size_t) i] += (double) a * a;
            const float db = 20.0f * std::log10(a + 1e-7f);
            const float u = std::clamp((db + 92.0f) / 82.0f, 0.0f, 1.0f);
            row[i] = (uint8_t) (std::pow(u, 1.55f) * 255.0f);
        }
    }
    for (int i = 0; i < kSpecPoints; ++i) avgDb[(size_t) i] = (float) (10.0 * std::log10(power[(size_t) i] / kSpecCols + 1e-14));
}

void overview(const float* const* x, int numCh, int len, int columns, std::vector<float>& lo, std::vector<float>& hi) {
    columns = std::max(1, columns);
    lo.assign((size_t) columns, 0.0f);
    hi.assign((size_t) columns, 0.0f);
    if (len <= 0) return;
    for (int c = 0; c < columns; ++c) {
        const int a = (int) ((int64_t) len * c / columns), b = std::max(a + 1, (int) ((int64_t) len * (c + 1) / columns));
        float l = 0, h = 0;
        for (int i = a; i < std::min(b, len); ++i) {
            const float v = numCh > 1 ? 0.5f * (x[0][i] + x[1][i]) : x[0][i];
            l = std::min(l, v);
            h = std::max(h, v);
        }
        lo[(size_t) c] = l;
        hi[(size_t) c] = h;
    }
}

Engine::~Engine() { stopWorker(); }

void Engine::stopWorker() {
    running.store(false);
    if (thread.joinable()) thread.join();
    // nothing else runs now: free whatever is still in flight
    Result r;
    while (results.pop(r)) delete r.riser;
    Riser* d;
    while (done.pop(d)) delete d;
    for (auto& v : voices) {
        delete v.riser;
        v = {};
    }
}

void Engine::prepare(double sampleRate, int numChannels) {
    stopWorker();
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    channels = std::clamp(numChannels, 1, 2);
    ringLen = (int64_t) ((kMaxRiserCap + kSourceMax + kMargin) * fs) + 16384;
    for (auto& r : ring) r.assign((size_t) ringLen, 0.0f);
    jobCap = (int) ((kSourceMax + kPreroll) * fs) + 64;
    int idx;
    while (readyJobs.pop(idx)) {}
    inFlight.store(0);
    while (freeJobs.pop(idx)) {}
    // live mode now (or used before): allocate here; else the render thread does it when asked
    const bool needJobs = !live.sampleMode || jobsReady.load();
    jobsReady.store(false);
    wantJobs.store(false);
    if (needJobs) allocateJobs();
    fastA = coefMs(fs, 0.3); fastR = coefMs(fs, 15.0);
    slowA = coefMs(fs, 40.0); slowR = coefMs(fs, 250.0);
    setMaxRiser(maxRiser);
    reset();
    renderFs.store(fs);
    running.store(true);
    thread = std::thread([this] { worker(); });
}

void Engine::allocateJobs() {
    for (auto& j : jobs)
        for (auto& ch : j.ch) ch.assign((size_t) jobCap, 0.0f);
    for (int i = 0; i < kJobs; ++i) freeJobs.push(i); // the audio thread sees the buffers through this queue
    jobsReady.store(true);
}

void Engine::reset() {
    for (auto& r : ring) std::fill(r.begin(), r.end(), 0.0f);
    pos = 0;
    fastEnv = slowEnv = 0.0;
    armed = true;
    lastTrigger = INT64_MIN / 2;
    for (auto& p : pending) p = {};
    for (auto& v : voices) finish(v);
    gainOut = std::pow(10.0, live.outputDb / 20.0);
    dryGain = live.dry ? 1.0 : 0.0;
    riserGain = live.risers ? 1.0 : 0.0;
}

void Engine::setMaxRiser(double seconds) {
    maxRiser = std::clamp(seconds, 0.25, kMaxRiserCap);
    lookahead = (int) ((maxRiser + kSourceMax + kMargin) * fs);
    latency = live.sampleMode ? 0 : lookahead;
}

void Engine::setParams(const LiveParams& lp, const RenderParams& rp) {
    // live mode plays a whole lookahead later: a sample still sounding would start over there
    if (live.sampleMode && !lp.sampleMode)
        for (auto& v : voices)
            if (v.src != nullptr) v = {};
    live = lp;
    render = rp;
    latency = lp.sampleMode ? 0 : lookahead;
}

void Engine::finish(Voice& v) {
    if (v.riser != nullptr && !done.push(v.riser)) delete v.riser; // (can't happen: done is larger than the voice count)
    v = {};
}

void Engine::trigger(int64_t at) {
    Pending* slot = nullptr;
    for (auto& p : pending)
        if (!p.used) { slot = &p; break; }
    if (slot == nullptr) { ui.dropped.fetch_add(1, std::memory_order_relaxed); return; }
    lastTrigger = at;
    int64_t onset = at;
    if (!live.midiTrigger) {
        // the detector fires a little after the attack starts: walk back to where it began
        const double thr = std::pow(10.0, live.thresholdDb / 20.0) * 0.5;
        const int64_t back = std::min<int64_t>(at, (int64_t) (0.005 * fs));
        for (int64_t k = at - back; k <= at; ++k) {
            const auto i = (size_t) (k % ringLen);
            if (std::max(std::abs(ring[0][i]), std::abs(ring[1][i])) >= thr) { onset = k; break; }
        }
    }
    slot->used = true;
    slot->onset = onset;
    slot->sourceLen = (int) (std::clamp((double) live.sourceSec, 0.02, kSourceMax) * fs);
    slot->readyAt = onset + slot->sourceLen;
}

void Engine::dispatch(Pending& p) {
    p.used = false;
    int idx = -1;
    if (!freeJobs.pop(idx)) { ui.dropped.fetch_add(1, std::memory_order_relaxed); return; }
    auto& j = jobs[(size_t) idx];
    j.preroll = (int) (kPreroll * fs);
    j.len = std::min(j.preroll + p.sourceLen, (int) j.ch[0].size());
    for (int k = 0; k < j.len; ++k) {
        const int64_t at = p.onset - j.preroll + k;
        const auto i = (size_t) (((at % ringLen) + ringLen) % ringLen);
        j.ch[0][(size_t) k] = at >= 0 ? ring[0][i] : 0.0f;
        j.ch[1][(size_t) k] = at >= 0 ? ring[1][i] : 0.0f;
    }
    j.onset = p.onset;
    j.params = render;
    j.riserLen = (int) std::clamp(std::round(live.riserSec * fs), 16.0, maxRiser * fs);
    j.gap = (int) (std::clamp((double) live.gapMs, 0.0, 250.0) * 0.001 * fs);
    inFlight.fetch_add(1);
    readyJobs.push(idx);
}

void Engine::collectResults() {
    Result r;
    while (results.pop(r)) {
        auto it = std::find_if(voices.begin(), voices.end(), [](const Voice& v) { return v.riser == nullptr && v.src == nullptr; });
        if (it != voices.end()) {
            it->riser = r.riser;
            it->start = r.start;
            it->end = r.start + r.riser->length();
            continue;
        }
        ui.dropped.fetch_add(1, std::memory_order_relaxed);
        if (!done.push(r.riser)) delete r.riser;
    }
}

void Engine::waitForRenderer() {
    const auto giveUp = std::chrono::steady_clock::now() + std::chrono::seconds(10); // never hang an export
    while ((inFlight.load() > 0 || (!live.sampleMode && !jobsReady.load())) && running.load() && std::chrono::steady_clock::now() < giveUp)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void Engine::process(float* const* io, int numCh, int n, const int* midiNotes, int numMidi) {
    blockRunning.store(true);
    numCh = std::clamp(numCh, 1, 2);
    if (!live.sampleMode && !jobsReady.load(std::memory_order_relaxed)) wantJobs.store(true, std::memory_order_relaxed);
    if (offline) waitForRenderer();

    // sample mode: a new sample replaces the old one; voices still playing the old one stop here,
    // before anything reads them, so the owner may free it once this block has ended
    const SampleSource* s = sample.load();
    if (s != lastSample) {
        for (auto& v : voices)
            if (v.src != nullptr) v = {};
        lastSample = s;
    }
    int top = 0; // voices past this one are free
    for (int k = 0; k < kVoices; ++k)
        if (voices[(size_t) k].riser != nullptr || voices[(size_t) k].src != nullptr) top = k + 1;
    auto freeVoice = [&]() -> Voice* {
        for (int k = 0; k < kVoices; ++k)
            if (auto& v = voices[(size_t) k]; v.riser == nullptr && v.src == nullptr) { top = std::max(top, k + 1); return &v; }
        return nullptr;
    };
    // the riser starts now (at the output position) and the hit lands at its end
    auto startSampleVoice = [&] {
        if (s == nullptr) return;
        if (auto* v = freeVoice()) {
            const int gap = (int) (std::clamp((double) live.gapMs, 0.0, 250.0) * 0.001 * fs);
            v->src = s;
            v->start = pos - latency;
            v->hitAt = v->start + s->riser.length() + gap;
            v->end = v->hitAt + (int64_t) s->hitLength();
        }
    };
    const int64_t fadeLen = std::max<int64_t>(1, (int64_t) (0.01 * fs)); // a stopped preview fades out, so it doesn't click
    if (previewRequest.exchange(false, std::memory_order_acq_rel)) {
        bool stopped = false;
        for (auto& v : voices)
            if (v.src != nullptr && v.fadeAt == INT64_MAX) { v.fadeAt = pos - latency; stopped = true; }
        if (!stopped) startSampleVoice();
    }

    collectResults();
    for (int k = 0; k < kVoices; ++k)
        if (voices[(size_t) k].riser != nullptr) top = std::max(top, k + 1);

    const double thr = std::pow(10.0, live.thresholdDb / 20.0);
    const int64_t spacing = (int64_t) (std::max(kMinSpacing, (double) live.spacingSec) * fs); // pending is sized for this floor
    const double targetOut = std::pow(10.0, live.outputDb / 20.0), targetDry = live.dry ? 1.0 : 0.0, targetRiser = live.risers ? 1.0 : 0.0;
    const double glide = 1.0 - std::exp(-1.0 / (0.01 * fs));
    const bool detect = !live.sampleMode && !live.midiTrigger;
    int mi = 0;

    for (int i = 0; i < n; ++i) {
        const float x0 = io[0][i], x1 = numCh > 1 ? io[1][i] : x0;
        const auto w = (size_t) (pos % ringLen);
        ring[0][w] = x0;
        ring[1][w] = x1;

        if (detect) {
            const double a = std::max(std::abs(x0), std::abs(x1));
            fastEnv = a + (fastEnv - a) * (a > fastEnv ? fastA : fastR);
            slowEnv = a + (slowEnv - a) * (a > slowEnv ? slowA : slowR);
            if (fastEnv < thr * 0.5) armed = true;
            const bool rising = (armed && fastEnv >= thr) || (fastEnv >= thr && fastEnv >= 2.8 * slowEnv);
            if (rising && pos - lastTrigger >= spacing) {
                trigger(pos);
                armed = false;
            }
        }
        while (mi < numMidi && midiNotes[mi] <= i) {
            if (live.sampleMode) startSampleVoice();
            else if (live.midiTrigger && pos - lastTrigger >= spacing) trigger(pos);
            ++mi;
        }
        bool dispatched = false;
        for (auto& p : pending)
            if (p.used && pos >= p.readyAt) {
                // offline: render each riser now, so a long block never runs out of job slots or
                // passes the moment the riser must start
                if (offline && dispatched) { waitForRenderer(); collectResults(); }
                dispatch(p);
                dispatched = true;
            }
        if (offline && dispatched) {
            waitForRenderer();
            collectResults();
            for (int k = 0; k < kVoices; ++k)
                if (voices[(size_t) k].riser != nullptr) top = std::max(top, k + 1);
        }

        // the delayed timeline
        const int64_t t = pos - latency;
        double y[2] = { 0.0, 0.0 };
        if (t >= 0) {
            const auto ri = (size_t) (t % ringLen);
            y[0] = ring[0][ri];
            y[1] = ring[1][ri];
        }
        gainOut += (targetOut - gainOut) * glide;
        dryGain += (targetDry - dryGain) * glide;
        riserGain += (targetRiser - riserGain) * glide;
        y[0] *= dryGain;
        y[1] *= dryGain;
        double add[2] = { 0.0, 0.0 };
        for (int q = 0; q < top; ++q) {
            auto& v = voices[(size_t) q];
            if (v.riser == nullptr && v.src == nullptr) continue;
            const Riser& rz = v.riser != nullptr ? *v.riser : v.src->riser;
            const int64_t j = t - v.start;
            const float fade = t < v.fadeAt ? 1.0f : 1.0f - (float) (t - v.fadeAt) / (float) fadeLen;
            if (j >= 0 && j < rz.length())
                for (int c = 0; c < 2; ++c) add[c] += rz.ch[c][(size_t) j] * fade;
            if (v.src != nullptr) {
                const int64_t k = t - v.hitAt;
                if (k >= 0 && k < (int64_t) v.src->hitLength())
                    for (int c = 0; c < 2; ++c) add[c] += v.src->hit->ch[c][(size_t) k] * fade;
            }
            if (t >= v.end || t - fadeLen + 1 >= v.fadeAt) finish(v);
        }
        y[0] += add[0] * riserGain;
        y[1] += add[1] * riserGain;
        io[0][i] = (float) (y[0] * gainOut);
        if (numCh > 1) io[1][i] = (float) (y[1] * gainOut);
        ++pos;
    }

    // meters
    ui.inputDb.store((float) (20.0 * std::log10(std::max(fastEnv, 1e-6))), std::memory_order_relaxed);
    float prog = -1.0f, hitProg = -1.0f;
    bool samplePlaying = false;
    const int64_t t = pos - latency;
    for (const auto& v : voices) {
        if (v.riser == nullptr && v.src == nullptr) continue;
        samplePlaying = samplePlaying || (v.src != nullptr && v.fadeAt == INT64_MAX);
        const int len = v.riser != nullptr ? v.riser->length() : v.src->riser.length();
        if (t >= v.start && t < v.start + len) prog = (float) (t - v.start) / (float) len;
        if (v.src != nullptr && t >= v.hitAt && t < v.end) hitProg = (float) (t - v.hitAt) / (float) std::max<int64_t>(1, v.end - v.hitAt);
    }
    ui.progress.store(prog, std::memory_order_relaxed);
    ui.hitProgress.store(hitProg, std::memory_order_relaxed);
    ui.samplePlaying.store(samplePlaying, std::memory_order_relaxed);
    blockRunning.store(false);
}

void Engine::worker() {
    RiserRenderer renderer;
    const double wfs = renderFs.load();
    int idleMs = 3;
    while (running.load()) {
        bool any = false;
        int idx = -1;
        Riser* r = nullptr;
        bool handedBack = false;
        // Out of memory must never escape this thread (it would terminate the host): drop the
        // riser, give the job slot back and carry on.
        try {
        if (wantJobs.load(std::memory_order_relaxed) && !jobsReady.load()) allocateJobs(); // live mode was switched on
        while (readyJobs.pop(idx)) {
            handedBack = false;
            auto& j = jobs[(size_t) idx];
            r = new Riser;
            const float* src[2] = { j.ch[0].data(), j.ch[1].data() };
            renderer.render(src, 2, j.len, j.preroll, wfs, j.riserLen, j.params, *r);
            const Result res { r, j.onset - j.gap - j.riserLen };
            // what the display shows: this riser and the hit it leads into
            Shown s;
            const float* rr[2] = { r->ch[0].data(), r->ch[1].data() };
            overview(rr, 2, r->length(), 400, s.riserLo, s.riserHi);
            const float* hh[2] = { j.ch[0].data() + j.preroll, j.ch[1].data() + j.preroll };
            const int hitLen = j.len - j.preroll;
            const int hitCols = std::clamp((int) (400.0 * hitLen / std::max(1, r->length())), 12, 200);
            overview(hh, 2, hitLen, hitCols, s.hitLo, s.hitHi);
            s.riserSec = r->length() / wfs;
            s.hitSec = hitLen / wfs;
            freeJobs.push(idx);
            handedBack = true;
            // hand the riser over first: the spectrum below is display-only and must never delay it
            const bool delivered = results.push(res);
            inFlight.fetch_sub(1);
            const int riserLen = r->length();
            if (delivered) r = nullptr; // the audio thread owns it now (it comes back through `done`)
            else ui.dropped.fetch_add(1, std::memory_order_relaxed);
            if (delivered) spectrum(rr, 2, riserLen, wfs, s.specDb, s.spectro); // only this thread deletes risers
            {
                std::lock_guard<std::mutex> g(shownLock);
                s.serial = shownData.serial + 1;
                shownData = std::move(s);
            }
            delete r;
            r = nullptr;
            ui.risers.fetch_add(1, std::memory_order_relaxed);
            any = true;
        }
        } catch (...) {
            delete r; // (only set while this thread still owns it)
            if (idx >= 0 && !handedBack) { freeJobs.push(idx); inFlight.fetch_sub(1); }
            ui.dropped.fetch_add(1, std::memory_order_relaxed);
        }
        Riser* d;
        while (done.pop(d)) delete d;
        // Back off between live hits. Even the shortest capture takes 20 ms, and
        // the renderer has at least 250 ms of lookahead after the capture ends.
        if (any) idleMs = 3;
        else {
            const bool liveReady = jobsReady.load(std::memory_order_relaxed);
            std::this_thread::sleep_for(std::chrono::milliseconds(liveReady ? idleMs : 20));
            if (liveReady) idleMs = std::min(10, idleMs + 1);
        }
    }
}

Engine::Shown Engine::shown() const {
    std::lock_guard<std::mutex> g(shownLock);
    return shownData;
}

} // namespace inhale
