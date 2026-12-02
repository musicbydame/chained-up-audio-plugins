#pragma once

#include "ChainedUpTheme.h"
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>

#if CHAINEDUP_ENABLE_LICENSING
#include <monocypher-ed25519.h>
#endif

#ifndef CHAINEDUP_ENABLE_LICENSING
#define CHAINEDUP_ENABLE_LICENSING 0
#endif

namespace cua {

// 32-byte Ed25519 public key matching Chained Up Audio Hub (safe to embed; verify-only).
inline constexpr const char* kEmbeddedPublicKeyHex =
    "99a0aa07faad8af324eb6b972ea3684892ed9242e2f072325312ea18ca2f64f3";

enum class LicenseStatus {
    Owned,
    Trial,
    Expired,
    Locked,
};

struct LicenseCheckResult {
    LicenseStatus status = LicenseStatus::Owned;
    juce::String detail;
    int daysRemaining = 0;

    bool isUnlocked() const noexcept {
        return status == LicenseStatus::Owned || status == LicenseStatus::Trial;
    }
};

inline juce::File licenseFile() {
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile("Library/Application Support/Chained Up Audio/license.cualic");
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Chained Up Audio/license.cualic");
#endif
}

#if CHAINEDUP_ENABLE_LICENSING
/// True if sigBase64 (standard Base64, 64 bytes) is the Hub's Ed25519 signature of the
/// email-lifetime message for this email. Must match license.rs email_lifetime_message().
inline bool verifyEmailLifetime(const juce::String& email, const juce::String& sigBase64) {
    juce::MemoryOutputStream sig;
    if (!juce::Base64::convertFromBase64(sig, sigBase64.trim()) || sig.getDataSize() != 64)
        return false;
    juce::MemoryBlock key;
    key.loadFromHexString(kEmbeddedPublicKeyHex);
    if (key.getSize() != 32)
        return false;
    // the Hub lowercases ASCII only (Rust to_ascii_lowercase), so do exactly the same
    std::string norm = email.trim().toStdString();
    for (auto& c : norm)
        if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    const std::string msg = "cua-v2|lifetime|" + norm + "|all";
    return crypto_ed25519_check(static_cast<const uint8_t*>(sig.getData()), static_cast<const uint8_t*>(key.getData()),
                                reinterpret_cast<const uint8_t*>(msg.data()), msg.size()) == 0;
}
#endif

inline constexpr int kTrialDays = 14;

/// One suite-wide trial, started from any plug-in's locked overlay.
inline juce::File trialFile() { return licenseFile().getSiblingFile("trial.json"); }

/// Seal binding the trial start time to this Mac, so the date can't be edited or the file copied.
// shortcut: deleting trial.json starts a fresh trial; move the start record server-side for a public release.
inline juce::String trialTag(juce::int64 startedMs) {
#if !CHAINEDUP_ENABLE_LICENSING
    return juce::String(startedMs); // unused: licensing-off builds are always unlocked
#else
    static constexpr char kTrialKey[] = "cua-trial-v1|8f3d1c0b7a2e4d69";
    const auto msg = (juce::String(startedMs) + "|" + juce::SystemStats::getUniqueDeviceID()).toStdString();
    uint8_t hash[32];
    crypto_blake2b_keyed(hash, sizeof hash, reinterpret_cast<const uint8_t*>(kTrialKey), sizeof kTrialKey - 1,
                         reinterpret_cast<const uint8_t*>(msg.data()), msg.size());
    return juce::String::toHexString(hash, (int) sizeof hash, 0);
#endif
}

/// Trial start in ms since epoch; 0 if no trial was ever started here, -1 if the record was tampered with.
inline juce::int64 trialStartedMs() {
    if (!trialFile().existsAsFile()) return 0;
    const auto parsed = juce::JSON::parse(trialFile().loadFileAsString());
    auto* root = parsed.getDynamicObject();
    if (root == nullptr) return -1;
    const auto started = (juce::int64) root->getProperty("started_ms");
    return started > 0 && root->getProperty("tag").toString() == trialTag(started) ? started : -1;
}

/// Starts the suite trial once; an existing valid trial is never restarted.
inline bool startTrial() {
    if (trialStartedMs() != 0) return false; // used, ended or tampered: never restarted
    const auto now = juce::Time::currentTimeMillis();
    auto* obj = new juce::DynamicObject();
    obj->setProperty("started_ms", now);
    obj->setProperty("tag", trialTag(now));
    trialFile().getParentDirectory().createDirectory();
    return trialFile().replaceWithText(juce::JSON::toString(juce::var(obj)));
}

/// Offline-only license check for a Chained Up Audio product ID (e.g. "umbra", "seizmic").
/// Call on processor/editor construction or UI timer only — NEVER on the audio thread.
#if CHAINEDUP_ENABLE_LICENSING
inline LicenseCheckResult checkLifetimeOffline() {
    const auto file = licenseFile();
    if (!file.existsAsFile())
        return { LicenseStatus::Locked, "Activate in Chained Up Audio Hub to unlock.", 0 };

    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return { LicenseStatus::Locked, "License file is unreadable.", 0 };

    const int schema = (int) root->getProperty("schema_version");
    const auto sig = root->getProperty("signature").toString().trim();
    if (sig.length() < 64)
        return { LicenseStatus::Locked, "Missing license signature.", 0 };

    // Schema v2: email-bound lifetime grant, signed by the Hub's private key (friend and owner codes)
    if (schema == 2 && root->getProperty("grant_type").toString() == "email_lifetime") {
        const auto email = root->getProperty("owner_email").toString().trim();
        if (email.containsChar('@') && verifyEmailLifetime(email, sig))
            return { LicenseStatus::Owned, "Lifetime (" + email + ")", 0 };
        return { LicenseStatus::Locked, "License signature is not valid. Activate in Chained Up Audio Hub.", 0 };
    }

    // shortcut: schema v1 (per-plug-in trials, machine-bound) signs serde's compact JSON, which
    // can't be rebuilt byte-for-byte from the pretty-printed file, so plug-ins don't accept it.
    // Only this Mac can mint v1; to support it, sign a canonical string like v2 instead.
    return { LicenseStatus::Locked, "Activate with a lifetime code in Chained Up Audio Hub.", 0 };
}
#endif

inline LicenseCheckResult checkLicenseOffline(const juce::String& productId) {
    juce::ignoreUnused(productId); // one lifetime code or trial covers the whole suite
#if !CHAINEDUP_ENABLE_LICENSING
    return { LicenseStatus::Owned, "Licensing disabled", 0 };
#else
    const auto lifetime = checkLifetimeOffline();
    if (lifetime.isUnlocked()) return lifetime;

    const auto started = trialStartedMs();
    if (started == 0) return lifetime; // never trialled: keep the lifetime check's reason
    const auto elapsedMs = juce::Time::currentTimeMillis() - started;
    const auto trialMs = (juce::int64) kTrialDays * 24 * 60 * 60 * 1000;
    if (started > 0 && elapsedMs >= 0 && elapsedMs < trialMs) {
        const int left = (int) ((trialMs - elapsedMs + 86399999) / 86400000);
        return { LicenseStatus::Trial, "Trial: " + juce::String(left) + (left == 1 ? " day" : " days") + " left", left };
    }
    return { LicenseStatus::Expired, "Your 14-day trial has ended. Activate in Chained Up Audio Hub to keep using it.", 0 };
#endif
}

/// Processor-side lock: while locked, processBlock runs the plug-in's own bypass (latency-matched).
/// Checked on the message thread every 2 s, read lock-free on the audio thread.
class LicenceGate : private juce::Timer {
public:
    LicenceGate() {
        check();
#if CHAINEDUP_ENABLE_LICENSING
        startTimer(2000);
#endif
    }
    ~LicenceGate() override { stopTimer(); }
    bool locked() const noexcept { return isLocked.load(std::memory_order_relaxed); }

private:
    void check() { isLocked.store(!checkLicenseOffline({}).isUnlocked(), std::memory_order_relaxed); }
    void timerCallback() override { check(); }
    std::atomic<bool> isLocked { false };
};

/// Optional translucent activation overlay for locked/expired plugins.
/// Polls license.cualic modification time once every 2s so activating in the Hub
/// automatically unlocks the open DAW window.
class LicenseOverlay : public juce::Component, private juce::Timer {
public:
    LicenseOverlay(juce::String productIdToCheck, juce::String displayNameToShow)
        : productId(std::move(productIdToCheck)), displayName(std::move(displayNameToShow)) {
        activateBtn.setButtonText("Activate in Hub");
        activateBtn.setColour(juce::TextButton::buttonColourId, Cua::purple);
        activateBtn.setColour(juce::TextButton::textColourOffId, Cua::onAccent);
        activateBtn.onClick = [this] {
            juce::URL("chainedup://activate?plugin=" + productId).launchInDefaultBrowser();
        };

        trialBtn.setButtonText("Start " + juce::String(kTrialDays) + "-day free trial");
        trialBtn.setColour(juce::TextButton::buttonColourId, Cua::raised);
        trialBtn.setColour(juce::TextButton::textColourOffId, Cua::ink);
        trialBtn.onClick = [this] {
            startTrial();
            refresh(true);
        };

        recheckBtn.setButtonText("Re-check");
        recheckBtn.setColour(juce::TextButton::buttonColourId, Cua::raised);
        recheckBtn.setColour(juce::TextButton::textColourOffId, Cua::ink);
        recheckBtn.onClick = [this] { refresh(true); };

        addAndMakeVisible(activateBtn);
        addAndMakeVisible(trialBtn);
        addAndMakeVisible(recheckBtn);
        refresh(true);
#if CHAINEDUP_ENABLE_LICENSING
        startTimer(2000);
#endif
    }

    ~LicenseOverlay() override { stopTimer(); }

    bool isUnlocked() const noexcept { return unlocked.load(std::memory_order_relaxed); }

    void refresh(bool force = false) {
        // either file changing (activation in the Hub, a trial started in another plug-in) re-checks
        const auto mtime = juce::jmax(licenseFile().getLastModificationTime(), trialFile().getLastModificationTime());
        if (!force && mtime == lastSeen) return;
        lastSeen = mtime;
        state = checkLicenseOffline(productId);
        unlocked.store(state.isUnlocked(), std::memory_order_relaxed);
        trialBtn.setVisible(state.status == LicenseStatus::Locked && trialStartedMs() == 0);
        setVisible(!state.isUnlocked());
        resized();
        repaint();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(Cua::well.withAlpha(0.90f));
        const auto card = getLocalBounds().toFloat().withSizeKeepingCentre(500.0f, 196.0f);
        Cua::paintCard(g, card, true);

        g.setColour(Cua::ink);
        g.setFont(Cua::display(28.0f));
        g.drawText(displayName.toUpperCase() + (state.status == LicenseStatus::Expired ? " — TRIAL ENDED" : " — LOCKED"),
                   card.reduced(24.0f, 20.0f).removeFromTop(34.0f),
                   juce::Justification::centredLeft);

        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(13.5f));
        g.drawFittedText(state.detail,
                         card.reduced(24.0f, 20.0f).withTrimmedTop(46.0f).removeFromTop(44.0f).toNearestInt(),
                         juce::Justification::topLeft, 2);
    }

    void resized() override {
        const auto card = getLocalBounds().withSizeKeepingCentre(500, 196).reduced(24, 22);
        auto row = card.withTop(card.getBottom() - 36);
        activateBtn.setBounds(row.removeFromLeft(150));
        row.removeFromLeft(10);
        if (trialBtn.isVisible()) {
            trialBtn.setBounds(row.removeFromLeft(186));
            row.removeFromLeft(10);
        }
        recheckBtn.setBounds(row.removeFromLeft(96));
    }

private:
    void timerCallback() override { refresh(false); }

    juce::String productId;
    juce::String displayName;
    LicenseCheckResult state;
    std::atomic<bool> unlocked { true };
    juce::Time lastSeen;
    juce::TextButton activateBtn, trialBtn, recheckBtn;
};

} // namespace cua
