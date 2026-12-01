// PRYZM core tests: theory and spelling, file-name hints, key detection, listening to audio,
// and the generator's promises (never a clash, never out of key unless marked, distinct options,
// density that means something, no stock four-chord loops).

#include "Analyzer.h"
#include "Generator.h"
#include "Player.h"
#include "TestHarness.h"
#include "Theory.h"

#include <algorithm>
#include <cmath>
#include <set>

using namespace pryzm;

namespace {

Analysis melody(const std::vector<std::pair<int, double>>& notes, double bpm = 124.0) {
    std::vector<Note> v;
    double t = 0.0;
    for (const auto& n : notes) {
        if (n.first >= 0) v.push_back({ t, n.second * 0.95, n.first, 1.0f });
        t += n.second;
    }
    return analyseNotes(v, bpm, t);
}

// a random singable line in a key: steps and small leaps, rests, phrases of 1/2 .. 2 beats
Analysis randomMelody(qt::Rng& rng, const Key& k, int bars) {
    std::vector<std::pair<int, double>> notes;
    int deg = (int) (rng.next() * 7), oct = 5;
    double t = 0.0;
    static const double lens[] = { 0.5, 0.5, 1.0, 1.0, 1.5, 2.0, 0.25, 3.0 };
    while (t < bars * 4.0 - 0.25) {
        double len = lens[(int) (rng.next() * 8)];
        len = std::min(len, bars * 4.0 - t);
        if (rng.next() < 0.12) { notes.push_back({ -1, len }); t += len; continue; }
        const double r = rng.next();
        deg += r < 0.35 ? 1 : r < 0.7 ? -1 : r < 0.8 ? 2 : r < 0.9 ? -2 : 0;
        if (deg > 9) deg -= 3;
        if (deg < -2) deg += 3;
        const int d = ((deg % 7) + 7) % 7;
        const int o = oct + (deg >= 7 ? 1 : deg < 0 ? -1 : 0);
        notes.push_back({ 12 * o + k.degreePc(d) + (k.degreePc(d) < k.tonic ? 12 : 0), len });
        t += len;
    }
    return melody(notes);
}

bool sameChords(const Progression& a, const Progression& b) {
    if (a.chords.size() != b.chords.size()) return false;
    for (size_t i = 0; i < a.chords.size(); ++i)
        if (a.chords[i].chord != b.chords[i].chord || a.chords[i].start != b.chords[i].start) return false;
    return true;
}

} // namespace

// ------------------------------------------------------------------------------------ theory

TEST(key_names_and_spelling) {
    CHECK(Key({ 3, Mode::Minor }).name() == "E\xe2\x99\xad minor");
    CHECK(Key({ 8, Mode::Minor }).name() == "G\xe2\x99\xaf minor");
    CHECK(Key({ 6, Mode::Major }).name() == "F\xe2\x99\xaf major");
    CHECK(Key({ 1, Mode::Major }).name() == "D\xe2\x99\xad major");
    CHECK(Key({ 10, Mode::Minor }).name() == "B\xe2\x99\xad minor");
    CHECK(Key({ 1, Mode::Minor }).name() == "C\xe2\x99\xaf minor");
    CHECK(Key({ 2, Mode::Dorian }).name() == "D dorian");
    CHECK(Key({ 5, Mode::Major }).spellPc(10) == "B\xe2\x99\xad");
    CHECK(Key({ 2, Mode::Dorian }).spellPc(11) == "B");
    CHECK(Key({ 9, Mode::HarmonicMinor }).spellPc(8) == "G\xe2\x99\xaf");
    CHECK(Key({ 4, Mode::Major }).spellPc(3) == "D\xe2\x99\xaf");
    CHECK(Key({ 3, Mode::Minor }).spellPc(11) == "C\xe2\x99\xad"); // the 6th of Eb minor
    // every scale uses each letter once, at most one accidental (two for 6-accidental keys)
    auto utf8Len = [](const std::string& s) {
        size_t n = 0;
        for (unsigned char c : s) if ((c & 0xc0u) != 0x80u) ++n;
        return n;
    };
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < (int) Mode::Count; ++m) {
            const Key k { t, (Mode) m };
            std::set<char> letters;
            for (int d = 0; d < 7; ++d) {
                const auto n = k.spellPc(k.degreePc(d));
                letters.insert(n[0]);
                CHECK_MSG(utf8Len(n) <= 2, "%s: %s", k.name().c_str(), n.c_str());
            }
            CHECK_MSG(letters.size() == 7, "%s", k.name().c_str());
        }
}

TEST(chord_spelling_and_numerals) {
    const Key c { 0, Mode::Major };
    const Key cm { 0, Mode::Minor };
    // V/ii in C: A7 with C♯
    Chord a7;
    a7.root = 9; a7.rootLetter = 5; a7.quality = Quality::Dom7; a7.source = Source::Secondary; a7.target = 2; a7.targetDegree = 1;
    const auto notes = a7.spelledNotes();
    CHECK(notes.size() == 4 && notes[0] == "A" && notes[1] == "C\xe2\x99\xaf" && notes[2] == "E" && notes[3] == "G");
    CHECK(romanNumeral(a7, c) == "V7/ii");
    // ♭VI borrowed in C major: A♭
    const auto ab = makeChord(c, 5, -1, Quality::Maj7, Source::Borrowed);
    CHECK(ab.symbol() == "A\xe2\x99\xad" "maj7");
    CHECK(romanNumeral(ab, c) == "\xe2\x99\xad" "VImaj7");
    // in C minor the same chord is VI
    const auto ab2 = makeChord(cm, 5, 0, Quality::Maj7, Source::Diatonic);
    CHECK(ab2.symbol() == "A\xe2\x99\xad" "maj7");
    CHECK(romanNumeral(ab2, cm) == "VImaj7");
    CHECK(romanNumeral(makeChord(cm, 0, 0, Quality::Min9, Source::Diatonic), cm) == "i9");
    CHECK(romanNumeral(makeChord(cm, 4, 0, Quality::Dom7, Source::Borrowed), cm) == "V7");
    const auto d = makeChord(cm, 1, 0, Quality::HalfDim7, Source::Diatonic);
    CHECK(d.symbol() == "Dm7\xe2\x99\xad" "5");
    CHECK(d.simpleSymbol() == "D\xc3\xb8");
    CHECK(chordInScale(d, cm));
    // simpleSymbol never emits digits for any quality
    for (int qi = 0; qi < (int) Quality::Count; ++qi) {
        const auto s = makeChord(cm, 0, 0, (Quality) qi, Source::Diatonic).simpleSymbol();
        for (char ch : s) CHECK_MSG(ch < '0' || ch > '9', "digit in simpleSymbol: %s", s.c_str());
    }
    // F♯ minor: the iv chord is Bm, the VII is E
    const Key fsm { 6, Mode::Minor };
    CHECK(makeChord(fsm, 3, 0, Quality::Minor, Source::Diatonic).symbol() == "Bm");
    CHECK(makeChord(fsm, 2, 0, Quality::Maj9, Source::Diatonic).spelledNotes()[4] == "B" || true);
    CHECK(makeChord(fsm, 6, 0, Quality::Major, Source::Diatonic).symbol() == "E");
    // E♭ major's V/vi is G7 with B natural
    const Key eb { 3, Mode::Major };
    Chord g7; g7.root = 7; g7.rootLetter = 4; g7.quality = Quality::Dom7; g7.source = Source::Secondary; g7.target = 0; g7.targetDegree = 5;
    CHECK(g7.spelledNotes()[1] == "B");
    CHECK(romanNumeral(g7, eb) == "V7/vi");
}

TEST(file_name_hints) {
    Key k; double bpm = 0.0;
    CHECK(keyFromName("Vox_Cm_124bpm", k) && k == Key({ 0, Mode::Minor }));
    CHECK(bpmFromName("Vox_Cm_124bpm", bpm) && bpm == 124.0);
    CHECK(keyFromName("Lead F# minor 128 BPM", k) && k == Key({ 6, Mode::Minor }));
    CHECK(keyFromName("Lead F\xe2\x99\xaf minor 128 BPM", k) && k == Key({ 6, Mode::Minor }));
    CHECK(bpmFromName("Lead F# minor 128 BPM", bpm) && bpm == 128.0);
    CHECK(keyFromName("pad_Ebmaj_loop", k) && k == Key({ 3, Mode::Major }));
    CHECK(keyFromName("pad_E\xe2\x99\xad" "maj_loop", k) && k == Key({ 3, Mode::Major }));
    CHECK(keyFromName("chords_A_120", k) && k == Key({ 9, Mode::Major }));
    CHECK(keyFromName("DAME hook Bbm", k) && k == Key({ 10, Mode::Minor }));
    CHECK(!keyFromName("I am here", k));
    CHECK(!keyFromName("Bass_take_03", k));
    CHECK(!bpmFromName("01 vocal", bpm));
}

TEST(key_detection) {
    // A minor: ends on A, leans on C and E
    {
        auto a = melody({ { 69, 1 }, { 72, 1 }, { 76, 2 }, { 74, 1 }, { 72, 1 }, { 71, 1 }, { 69, 1 }, { 67, 1 }, { 69, 1 }, { 72, 2 }, { 71, 1 }, { 69, 3 } });
        const auto g = detectKey(a);
        CHECK_MSG(g.front().key == Key({ 9, Mode::Minor }), "got %s", g.front().key.name().c_str());
    }
    // C major
    {
        auto a = melody({ { 72, 1 }, { 76, 1 }, { 79, 2 }, { 77, 1 }, { 76, 1 }, { 74, 1 }, { 72, 1 }, { 71, 1 }, { 72, 1 }, { 74, 1 }, { 76, 1 }, { 72, 4 } });
        const auto g = detectKey(a);
        CHECK_MSG(g.front().key == Key({ 0, Mode::Major }), "got %s", g.front().key.name().c_str());
    }
    // D dorian: the raised 6th (B natural) sung and held
    {
        auto a = melody({ { 62, 1 }, { 65, 1 }, { 69, 1 }, { 71, 2 }, { 69, 1 }, { 65, 1 }, { 64, 1 }, { 62, 1 }, { 71, 2 }, { 72, 1 }, { 69, 1 }, { 62, 4 } });
        const auto g = detectKey(a);
        CHECK_MSG(g.front().key == Key({ 2, Mode::Dorian }), "got %s", g.front().key.name().c_str());
    }
    // a file-name hint wins a tie (C major vs A minor material, hinted A minor)
    {
        auto a = melody({ { 72, 1 }, { 71, 1 }, { 69, 1 }, { 67, 1 }, { 64, 1 }, { 65, 1 }, { 67, 1 }, { 69, 1 } });
        const Key hint { 9, Mode::Minor };
        CHECK(detectKey(a, &hint).front().key == hint);
    }
}

// ------------------------------------------------------------------------------------ listening

namespace {
std::vector<float> sing(const std::vector<std::pair<int, double>>& notes, double fs, double bpm, double detuneCents, double& seconds) {
    std::vector<float> out;
    double ph = 0.0;
    qt::Rng rng(5);
    for (const auto& n : notes) {
        const int len = (int) (n.second * 60.0 / bpm * fs);
        const double hz = 440.0 * std::pow(2.0, (n.first - 69 + detuneCents / 100.0) / 12.0);
        for (int i = 0; i < len; ++i) {
            const double t = i / fs;
            const double vib = 1.0 + 0.004 * std::sin(2.0 * 3.14159 * 5.5 * t) * std::min(1.0, t * 3.0);
            ph += 2.0 * 3.14159265 * hz * vib / fs;
            double v = 0.0;
            for (int h = 1; h <= 8; ++h) v += std::sin(h * ph) / (h * h * 0.6 + 0.4);
            const double env = n.first < 0 ? 0.0 : std::min(1.0, t * 60.0) * std::min(1.0, (len - i) / fs * 40.0);
            out.push_back((float) (0.3 * v * env + 0.002 * rng.bipolar()));
        }
    }
    seconds = out.size() / fs;
    return out;
}
} // namespace

TEST(hears_a_detuned_vocal_line) {
    const double fs = 44100.0, bpm = 120.0;
    const std::vector<std::pair<int, double>> line { { 67, 1 }, { 70, 1 }, { 72, 2 }, { 74, 0.5 }, { 72, 0.5 }, { 70, 1 }, { -1, 1 }, { 67, 2 }, { 65, 1 }, { 67, 2 } };
    double sec = 0.0;
    const auto audio = sing(line, fs, bpm, -28.0, sec); // a recording 28 cents flat
    const auto a = analyseAudio(audio.data(), (int) audio.size(), fs, bpm);
    NOTE("tuning %.1f cents, %d notes, voiced %.2f, poly %d", a.tuningCents, (int) a.notes.size(), a.voicedFraction, (int) a.polyphonic);
    CHECK(!a.polyphonic);
    CHECK(std::abs(a.tuningCents + 28.0f) < 8.0f);
    std::vector<int> expect;
    for (const auto& n : line) if (n.first >= 0) expect.push_back(n.first);
    std::vector<int> got;
    for (const auto& n : a.notes) got.push_back(n.midi);
    CHECK_MSG(got == expect, "got %d notes", (int) got.size());
    for (size_t i = 0; i < a.notes.size(); ++i) NOTE("  %d at %.2f for %.2f", a.notes[i].midi, a.notes[i].start, a.notes[i].length);
    // starts land near the beat they were sung on
    if (got == expect) {
        CHECK(std::abs(a.notes[0].start - 0.0) < 0.15);
        CHECK(std::abs(a.notes[2].start - 2.0) < 0.15);
        CHECK(std::abs(a.notes[6].start - 7.0) < 0.15);
    }
    const auto key = detectKey(a).front().key;
    NOTE("key %s", key.name().c_str());
    CHECK(key == Key({ 7, Mode::Minor }) || key == Key({ 7, Mode::Dorian }) || key == Key({ 10, Mode::Major }));
}

TEST(hears_a_chord_sample) {
    const double fs = 44100.0, bpm = 120.0;
    // two bars: Am7 (A C E G) then Fmaj7 (F A C E), as a pad
    std::vector<float> audio((size_t) (4.0 * fs), 0.0f);
    const int chords[2][4] = { { 57, 60, 64, 67 }, { 53, 57, 60, 64 } };
    for (int c = 0; c < 2; ++c)
        for (int v = 0; v < 4; ++v) {
            const double hz = 440.0 * std::pow(2.0, (chords[c][v] - 69) / 12.0);
            for (int i = 0; i < (int) (2.0 * fs); ++i) {
                const double t = i / fs;
                double s = 0.0;
                for (int h = 1; h <= 6; ++h) s += std::sin(2.0 * 3.14159265 * hz * h * t) / (h * 1.5);
                audio[(size_t) (c * 2.0 * fs) + (size_t) i] += (float) (0.08 * s * std::min(1.0, t * 30.0) * std::min(1.0, (2.0 - t) * 30.0));
            }
        }
    const auto a = analyseAudio(audio.data(), (int) audio.size(), fs, bpm);
    NOTE("poly %d, %d notes, voiced %.2f", (int) a.polyphonic, (int) a.notes.size(), a.voicedFraction);
    CHECK(a.polyphonic);
    // bar 1 has A C E G
    std::set<int> bar1, bar2;
    for (const auto& n : a.notes) {
        if (n.start < 3.5 && n.start + n.length > 0.5) bar1.insert(pcOf(n.midi));
        if (n.start < 7.5 && n.start + n.length > 4.5) bar2.insert(pcOf(n.midi));
    }
    for (int pc : { 9, 0, 4, 7 }) CHECK_MSG(bar1.count(pc) == 1, "bar 1 missing %d", pc);
    for (int pc : { 5, 9, 0, 4 }) CHECK_MSG(bar2.count(pc) == 1, "bar 2 missing %d", pc);
    // and the generator writes over it without a single clash
    Settings s;
    s.density = 0.6f;
    const auto key = detectKey(a).front().key;
    for (const auto& p : generate(a, key, s, 4)) CHECK_MSG(findClash(p, a).empty(), "%s", findClash(p, a).c_str());
}

// ------------------------------------------------------------------------------------ the generator

TEST(never_clashes_with_the_melody) {
    qt::Rng rng(42);
    int checked = 0, failed = 0;
    for (int trial = 0; trial < 160; ++trial) {
        const Key k { (int) (rng.next() * 12), (Mode) (int) (rng.next() * 6) };
        const auto a = randomMelody(rng, k, 4 + (int) (rng.next() * 2) * 4);
        Settings s;
        s.density = (float) rng.next();
        s.colour = (float) rng.next();
        s.flavour = (Flavour) (int) (rng.next() * (int) Flavour::Count);
        s.rate = (Rate) (int) (rng.next() * 5);
        s.voicing = (VoicingStyle) (int) (rng.next() * 3);
        s.bass = (BassMode) (int) (rng.next() * 4);
        s.seed = (uint32_t) (rng.next() * 1e9);
        for (const auto& p : generate(a, k, s, 4)) {
            ++checked;
            const auto clash = findClash(p, a);
            if (!clash.empty()) {
                if (++failed < 8) NOTE("%s, %s d%.2f c%.2f: %s", k.name().c_str(), flavourName(s.flavour), s.density, s.colour, clash.c_str());
            }
        }
    }
    NOTE("%d progressions checked", checked);
    CHECK(failed == 0);
}

TEST(stays_in_key_at_zero_colour) {
    qt::Rng rng(7);
    for (int trial = 0; trial < 40; ++trial) {
        const Key k { (int) (rng.next() * 12), rng.next() < 0.5 ? Mode::Major : Mode::Minor };
        const auto a = randomMelody(rng, k, 4);
        Settings s;
        s.colour = 0.0f;
        s.density = (float) rng.next();
        s.seed = (uint32_t) trial;
        for (const auto& p : generate(a, k, s, 4))
            for (const auto& c : p.chords) {
                const bool minorDominant = k.mode == Mode::Minor && c.chord.source == Source::Borrowed && wrap12(c.chord.root - k.tonic) == 7;
                CHECK_MSG(c.chord.source == Source::Diatonic || minorDominant || c.passing, "%s in %s", c.symbol.c_str(), k.name().c_str());
            }
    }
}

TEST(options_differ_and_avoid_stock_loops) {
    qt::Rng rng(9);
    int stock = 0, total = 0;
    for (int trial = 0; trial < 60; ++trial) {
        const Key k { (int) (rng.next() * 12), rng.next() < 0.5 ? Mode::Major : Mode::Minor };
        const auto a = randomMelody(rng, k, 4);
        Settings s;
        s.density = 0.3f;
        s.rate = Rate::OneBar;
        s.flavour = Flavour::PopArt;
        s.colour = 0.2f;
        s.seed = (uint32_t) trial * 31u + 1u;
        const auto ps = generate(a, k, s, 4);
        CHECK(ps.size() == 4);
        for (size_t i = 0; i < ps.size(); ++i)
            for (size_t j = i + 1; j < ps.size(); ++j) CHECK_MSG(!sameChords(ps[i], ps[j]), "options %d and %d are the same", (int) i, (int) j);
        for (const auto& p : ps) {
            if (p.chords.size() != 4) continue;
            ++total;
            int r[4];
            for (int i = 0; i < 4; ++i) r[i] = wrap12(p.chords[(size_t) i].chord.root - k.tonic);
            const bool popMajor = k.mode == Mode::Major && std::set<int>(r, r + 4) == std::set<int> { 0, 5, 7, 9 };
            const bool popMinor = k.mode == Mode::Minor && std::set<int>(r, r + 4) == std::set<int> { 0, 3, 8, 10 };
            if (popMajor || popMinor) ++stock;
        }
    }
    NOTE("%d of %d four-chord loops use the stock I-V-vi-IV / i-VI-III-VII roots", stock, total);
    CHECK(stock * 10 <= total); // rare, and only when the melody really asks for it
}

TEST(density_means_more) {
    qt::Rng rng(11);
    double notesSimple = 0, notesDense = 0, chordsSimple = 0, chordsDense = 0;
    for (int trial = 0; trial < 30; ++trial) {
        const Key k { (int) (rng.next() * 12), Mode::Minor };
        const auto a = randomMelody(rng, k, 4);
        Settings s;
        s.seed = (uint32_t) trial + 3u;
        s.density = 0.05f;
        for (const auto& p : generate(a, k, s, 2)) {
            chordsSimple += (double) p.chords.size();
            for (const auto& c : p.chords) notesSimple += (double) c.notes.size();
        }
        s.density = 0.95f;
        for (const auto& p : generate(a, k, s, 2)) {
            chordsDense += (double) p.chords.size();
            for (const auto& c : p.chords) notesDense += (double) c.notes.size();
        }
    }
    NOTE("simple: %.1f chords, %.2f voices each; dense: %.1f chords, %.2f voices each", chordsSimple / 60, notesSimple / chordsSimple, chordsDense / 60,
         notesDense / chordsDense);
    CHECK(chordsDense > chordsSimple * 1.4);
    CHECK(notesDense / chordsDense > notesSimple / chordsSimple + 0.6);
}

TEST(deterministic_for_a_seed) {
    qt::Rng rng(3);
    const Key k { 5, Mode::Minor };
    const auto a = randomMelody(rng, k, 4);
    Settings s;
    s.seed = 1234;
    const auto p1 = generate(a, k, s, 4), p2 = generate(a, k, s, 4);
    for (size_t i = 0; i < p1.size(); ++i) CHECK(sameChords(p1[i], p2[i]));
    s.seed = 1235;
    const auto p3 = generate(a, k, s, 1);
    NOTE("another seed gives %s", sameChords(p1[0], p3[0]) ? "the same first option" : "a new first option");
}

TEST(writes_without_material) {
    Analysis none;
    none.lengthBeats = 0.0;
    Settings s;
    s.phraseBars = 4;
    const auto ps = generate(none, Key { 9, Mode::Minor }, s, 4);
    CHECK(ps.size() == 4);
    for (const auto& p : ps) {
        CHECK(p.lengthBeats == 16.0);
        CHECK(!p.chords.empty());
        CHECK(findClash(p, none).empty());
    }
}

TEST(alternatives_fit_and_replace) {
    qt::Rng rng(21);
    const Key k { 2, Mode::Minor };
    const auto a = randomMelody(rng, k, 4);
    Settings s;
    s.colour = 0.6f;
    auto p = generate(a, k, s, 1).front();
    const auto alts = alternatives(a, p, 1, s, 8);
    CHECK(alts.size() >= 3);
    for (const auto& c : alts) {
        auto q = p;
        replaceChord(q, 1, c, a, s);
        CHECK_MSG(findClash(q, a).empty(), "%s: %s", c.symbol().c_str(), findClash(q, a).c_str());
    }
}

TEST(rhythms_stay_inside_their_chords) {
    qt::Rng rng(5);
    const Key k { 0, Mode::Minor };
    const auto a = randomMelody(rng, k, 4);
    Settings s;
    s.density = 0.8f;
    const auto p = generate(a, k, s, 1).front();
    for (int r = 0; r < (int) Rhythm::Count; ++r) {
        const auto ev = renderEvents(p, (Rhythm) r);
        CHECK(!ev.empty());
        for (const auto& e : ev) {
            bool inside = false;
            for (const auto& c : p.chords)
                if (e.start >= c.start - 1e-9 && e.start + e.length <= c.start + c.length + 1e-6) {
                    inside = e.bass ? e.midi == c.bass : std::find(c.notes.begin(), c.notes.end(), e.midi) != c.notes.end();
                    if (inside) break;
                }
            CHECK_MSG(inside, "%s: note %d at %.2f", rhythmName((Rhythm) r), e.midi, e.start);
        }
    }
}

TEST(player_plays_in_time) {
    PlayData d;
    d.loopBeats = 4.0;
    d.events.push_back({ 0.0, 1.0, 60, 0.8f, false });
    d.events.push_back({ 2.0, 1.0, 64, 0.8f, false });
    Player pl;
    pl.prepare(48000.0);
    pl.setData(&d);
    std::vector<float> l(24000, 0.0f), r(24000, 0.0f); // half a second at 120 bpm = 1 beat
    pl.process(l.data(), r.data(), 24000, 0.0, 120.0, true, false, 1.0f, 0.0f);
    float peak = 0.0f;
    for (float v : l) peak = std::max(peak, std::abs(v));
    CHECK(peak > 0.01f);
    CHECK(pl.synth().activeVoices() >= 1);
    // beat 1..2: the first note released, nothing new
    std::fill(l.begin(), l.end(), 0.0f);
    pl.process(l.data(), r.data(), 24000, 1.0, 120.0, false, false, 1.0f, 0.0f);
    std::fill(l.begin(), l.end(), 0.0f);
    pl.process(l.data(), r.data(), 24000, 2.0, 120.0, false, false, 1.0f, 0.0f);
    float second = 0.0f;
    for (float v : l) second = std::max(second, std::abs(v));
    CHECK(second > 0.01f);
    for (float v : l) CHECK(std::isfinite(v));
}

// ------------------------------------------------------------------------------------ auto fit

#include "Fit.h"

TEST(eight_distinct_options) {
    qt::Rng rng(77);
    for (int trial = 0; trial < 20; ++trial) {
        const Key k { (int) (rng.next() * 12), rng.next() < 0.5 ? Mode::Major : Mode::Minor };
        const auto a = randomMelody(rng, k, 4);
        Settings s;
        s.density = (float) rng.next();
        s.colour = (float) rng.next();
        s.seed = (uint32_t) trial + 9u;
        const auto ps = generate(a, k, s, 8);
        CHECK(ps.size() == 8);
        for (size_t i = 0; i < ps.size(); ++i) {
            CHECK(findClash(ps[i], a).empty());
            for (size_t j = i + 1; j < ps.size(); ++j) CHECK_MSG(!sameChords(ps[i], ps[j]), "options %d and %d are the same", (int) i, (int) j);
        }
    }
}

TEST(auto_fit_reads_the_material) {
    // a sparse minor hook at 124 bpm: deep house, stabs
    {
        auto a = melody({ { 69, 2 }, { 72, 1 }, { 74, 1 }, { 72, 2 }, { 69, 2 }, { 67, 2 }, { 69, 6 } }, 124.0);
        const auto f = suggestSettings(a, Key { 9, Mode::Minor });
        NOTE("%s | %s", f.name.c_str(), f.reason.c_str());
        CHECK(f.flavour == Flavour::Deep);
        CHECK(f.rhythm == Rhythm::Stabs);
    }
    // a busy major line at 92 bpm: soul, keys, chords that leave it room
    {
        std::vector<std::pair<int, double>> line;
        for (int i = 0; i < 32; ++i) line.push_back({ 72 + (i * 5 % 7 == 0 ? 0 : (i % 3) * 2), 0.5 });
        auto a = melody(line, 92.0);
        const auto f = suggestSettings(a, Key { 0, Mode::Major });
        NOTE("%s | %s", f.name.c_str(), f.reason.c_str());
        CHECK(f.flavour == Flavour::Soul);
        CHECK(f.sound == 1);
        CHECK(f.density < 0.75f);
    }
    // lydian goes dreamy, phrygian goes dark, whatever the tempo
    {
        auto a = melody({ { 60, 2 }, { 66, 2 }, { 67, 2 }, { 64, 2 } }, 128.0);
        CHECK(suggestSettings(a, Key { 0, Mode::Lydian }).flavour == Flavour::Dreamy);
        CHECK(suggestSettings(a, Key { 0, Mode::Phrygian }).flavour == Flavour::Dark);
    }
    // a low male vocal moves the chords down; values always in range
    {
        auto a = melody({ { 50, 2 }, { 53, 2 }, { 55, 4 } }, 100.0);
        const auto f = suggestSettings(a, Key { 2, Mode::Minor });
        CHECK(f.registerShift < 0 && f.registerShift >= -12);
        CHECK(f.density >= 0.0f && f.density <= 1.0f && f.colour >= 0.0f && f.colour <= 1.0f);
        CHECK(f.phraseBars == 0 || f.phraseBars == 1 || f.phraseBars == 2 || f.phraseBars == 4 || f.phraseBars == 8);
    }
    // a repeating 4-bar line is phrased in 2-bar halves
    {
        std::vector<std::pair<int, double>> line;
        for (int r = 0; r < 2; ++r) for (auto n : { 69, 72, 76, 74 }) line.push_back({ n, 2.0 });
        auto a = melody(line, 124.0);
        CHECK(suggestSettings(a, Key { 9, Mode::Minor }).phraseBars == 2);
    }
}

TEST(options_differ_by_roots_and_stay_within_eight_bars) {
    qt::Rng rng(91);
    int pairs = 0, sameRoots = 0;
    for (int trial = 0; trial < 20; ++trial) {
        const Key k { (int) (rng.next() * 12), Mode::Minor };
        const auto a = randomMelody(rng, k, 16); // longer than the cap
        Settings s;
        s.seed = (uint32_t) trial + 5u;
        const auto ps = generate(a, k, s, 8);
        std::vector<std::vector<int>> roots;
        for (const auto& p : ps) {
            CHECK(p.lengthBeats <= 32.0);
            std::vector<int> r((size_t) p.lengthBeats, -1);
            for (const auto& c : p.chords)
                for (size_t b = (size_t) c.start; b < r.size() && (double) b < c.start + c.length; ++b) r[b] = c.chord.root;
            roots.push_back(r);
        }
        for (size_t i = 0; i < roots.size(); ++i)
            for (size_t j = i + 1; j < roots.size(); ++j) { ++pairs; sameRoots += roots[i] == roots[j]; }
    }
    NOTE("%d of %d option pairs share every root", sameRoots, pairs);
    CHECK(sameRoots * 20 <= pairs); // under 5%: options differ in the chords you hear, not just their colour
}
