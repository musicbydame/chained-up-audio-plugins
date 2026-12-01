#include "Fit.h"

#include <algorithm>
#include <cmath>

namespace pryzm {

namespace {

enum class Genre { House, Techno, DnB, RnB, Slow };

const char* genreName(Genre g) {
    switch (g) {
        case Genre::House: return "house tempo";
        case Genre::Techno: return "techno / trance tempo";
        case Genre::DnB: return "drum & bass tempo";
        case Genre::RnB: return "R&B / hip-hop tempo";
        case Genre::Slow: return "slow tempo";
    }
    return "";
}

std::string noteName(int midi, const Key& k) { return k.spellPc(pcOf(midi)) + std::to_string(midi / 12 - 1); }

// how alike the first and second half of the material are (pitch content per beat), 0..1
float halfSimilarity(const Analysis& a, int bars) {
    if (bars < 2 || bars % 2 != 0 || a.chroma.empty()) return 0.0f;
    const int half = bars / 2 * a.beatsPerBar;
    double dot = 0.0, na = 0.0, nb = 0.0;
    for (int b = 0; b < half && b + half < (int) a.chroma.size(); ++b)
        for (int i = 0; i < 12; ++i) {
            const double x = a.chroma[(size_t) b][(size_t) i], y = a.chroma[(size_t) (b + half)][(size_t) i];
            dot += x * y; na += x * x; nb += y * y;
        }
    return na > 0 && nb > 0 ? (float) (dot / std::sqrt(na * nb)) : 0.0f;
}

} // namespace

Fit suggestSettings(const Analysis& a, const Key& k) {
    Fit f;
    const double bpm = a.bpm;
    const Genre g = bpm >= 115 && bpm < 136 ? Genre::House
                  : bpm >= 136 && bpm < 160 ? Genre::Techno
                  : bpm >= 160              ? Genre::DnB
                  : bpm >= 80               ? Genre::RnB
                                            : Genre::Slow;
    const int bars = a.bars();
    const double notesPerBar = a.notes.empty() ? 0.0 : (double) a.notes.size() / bars;
    double avgLen = 0.0;
    for (const auto& n : a.notes) avgLen += n.length;
    avgLen = a.notes.empty() ? 0.0 : avgLen / (double) a.notes.size();
    const auto profile = pitchProfile(a);
    float outside = 0.0f;
    for (int pc = 0; pc < 12; ++pc)
        if (!k.inScale(pc)) outside += profile[(size_t) pc];
    const float tonicWeight = profile[(size_t) k.tonic];
    const bool minor = modeIsMinor(k.mode);
    const bool busy = !a.polyphonic && notesPerBar > 6.0;
    const bool sparse = !a.polyphonic && notesPerBar < 3.5;

    // ---- flavour: the mode first, then the tempo's world
    switch (k.mode) {
        case Mode::Phrygian: case Mode::HarmonicMinor: f.flavour = Flavour::Dark; break;
        case Mode::Lydian: f.flavour = Flavour::Dreamy; break;
        case Mode::Mixolydian: f.flavour = Flavour::Soul; break;
        default:
            switch (g) {
                case Genre::House: f.flavour = minor ? Flavour::Deep : Flavour::Soul; break;
                case Genre::Techno: f.flavour = minor ? Flavour::Dark : Flavour::Cinematic; break;
                case Genre::DnB: f.flavour = minor ? Flavour::Cinematic : Flavour::Dreamy; break;
                case Genre::RnB: f.flavour = Flavour::Soul; break;
                case Genre::Slow: f.flavour = minor ? Flavour::Cinematic : Flavour::Dreamy; break;
            }
    }
    if (k.mode == Mode::Dorian && g == Genre::House) f.flavour = Flavour::Deep;

    // ---- density: the style's own, then room around the melody
    switch (g) {
        case Genre::House: f.density = 0.55f; break;
        case Genre::Techno: f.density = 0.4f; break;
        case Genre::DnB: f.density = 0.45f; break;
        case Genre::RnB: f.density = 0.75f; break;
        case Genre::Slow: f.density = 0.5f; break;
    }
    if (busy) f.density -= 0.15f;                  // a busy line needs space, not more chords
    if (sparse && avgLen >= 1.0) f.density += 0.1f; // long held notes: room for richer chords
    if (a.polyphonic) f.density = std::min(f.density, 0.3f); // the sample has its own harmony
    f.density = std::clamp(f.density, 0.1f, 0.9f);

    // ---- colour
    switch (f.flavour) {
        case Flavour::Soul: f.colour = 0.5f; break;
        case Flavour::Cinematic: f.colour = 0.55f; break;
        case Flavour::Dreamy: f.colour = 0.45f; break;
        case Flavour::Dark: f.colour = 0.4f; break;
        default: f.colour = 0.35f; break;
    }
    if (outside > 0.05f) f.colour += 0.2f;         // the melody leaves the key itself: the chords may too
    if (a.polyphonic) f.colour = 0.15f;
    f.colour = std::clamp(f.colour, 0.0f, 0.9f);

    // ---- phrase: repeat where the material repeats
    const float sim = halfSimilarity(a, bars);
    if (bars >= 16) f.phraseBars = 8;
    else if (bars >= 2 && sim > 0.8f) f.phraseBars = std::clamp(bars / 2, 1, 8);
    else f.phraseBars = 4;
    if (f.phraseBars == 3) f.phraseBars = 2;
    if (f.phraseBars > 4 && f.phraseBars < 8) f.phraseBars = 4;

    // ---- voicing and register: under the melody
    f.voicing = (f.flavour == Flavour::Cinematic || f.flavour == Flavour::Dreamy) ? VoicingStyle::Wide : VoicingStyle::Open;
    if (!a.notes.empty()) {
        const int low = a.lowestNote();
        if (low < 62) f.registerShift = std::clamp(low - 66, -7, 0);
        else if (low >= 72) f.registerShift = 2;
    }
    switch (f.flavour) {
        case Flavour::Soul: case Flavour::Dreamy: f.bass = BassMode::Smooth; break;
        case Flavour::Cinematic: f.bass = tonicWeight > 0.22f ? BassMode::Pedal : BassMode::Smooth; break;
        case Flavour::Dark: f.bass = tonicWeight > 0.22f ? BassMode::Pedal : BassMode::Root; break;
        default: f.bass = BassMode::Root; break;
    }

    // ---- rhythm and sound
    switch (g) {
        case Genre::House: // tech house: off-beat stabs, or a 3-3-2 keys groove under a busy line
            if (busy) { f.rhythm = Rhythm::Syncopated; f.sound = 1; }
            else { f.rhythm = Rhythm::Stabs; f.sound = 2; }
            f.voicing = VoicingStyle::Close;
            break;
        case Genre::Techno:
            if (sparse) { f.rhythm = Rhythm::Pulse; f.sound = 2; f.voicing = VoicingStyle::Close; }
            else { f.rhythm = Rhythm::Hold; f.sound = 0; }
            break;
        case Genre::DnB: f.rhythm = Rhythm::Hold; f.sound = 0; break;
        case Genre::RnB: f.rhythm = Rhythm::Hold; f.sound = 1; break;
        case Genre::Slow: f.rhythm = Rhythm::Hold; f.sound = (f.flavour == Flavour::Soul || f.flavour == Flavour::Dreamy) ? 1 : 0; break;
    }
    if (a.polyphonic) { f.rhythm = Rhythm::Hold; f.sound = 0; }

    // ---- the story
    static const char* rhythmWord[] = { "", "stabs", "pulse", "3-3-2", "arp" };
    static const char* soundWord[] = { "pads", "keys", "plucks" };
    f.name = std::string("Auto: ") + flavourName(f.flavour) + " " + (f.rhythm == Rhythm::Hold ? soundWord[f.sound] : rhythmWord[(int) f.rhythm]);
    const std::string what = a.polyphonic ? "chord loop" : (busy ? "busy line" : sparse ? "sparse hook" : "melody");
    std::string r = std::to_string((int) std::lround(bpm)) + " bpm (" + genreName(g) + "), " + k.name() + " " + what;
    if (!a.notes.empty() && !a.polyphonic) r += ", " + noteName(a.lowestNote(), k) + "-" + noteName(a.highestNote(), k);
    if (outside > 0.05f) r += ", leaves the key";
    if (f.phraseBars < 4 && sim > 0.8f) r += ", repeats every " + std::to_string(f.phraseBars) + (f.phraseBars == 1 ? " bar" : " bars");
    r += std::string(" -> ") + flavourName(f.flavour) + ", density " + std::to_string((int) std::lround(f.density * 100)) + ", colour " +
         std::to_string((int) std::lround(f.colour * 100));
    f.reason = r;
    return f;
}

} // namespace pryzm
