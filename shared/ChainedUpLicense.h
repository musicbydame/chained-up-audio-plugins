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

/// Offline-only license check for a Chained Up Audio product ID (e.g. "umbra", "seizmic").
/// Call on processor/editor construction or UI timer only — NEVER on the audio thread.
inline LicenseCheckResult checkLicenseOffline(const juce::String& productId) {
#if !CHAINEDUP_ENABLE_LICENSING
    juce::ignoreUnused(productId);
    return { LicenseStatus::Owned, "Licensing disabled", 0 };
#else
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
    juce::ignoreUnused(productId);
    return { LicenseStatus::Locked, "Activate with a lifetime code in Chained Up Audio Hub.", 0 };
#endif
}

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

        recheckBtn.setButtonText("Re-check");
        recheckBtn.setColour(juce::TextButton::buttonColourId, Cua::raised);
        recheckBtn.setColour(juce::TextButton::textColourOffId, Cua::ink);
        recheckBtn.onClick = [this] { refresh(true); };

        addAndMakeVisible(activateBtn);
        addAndMakeVisible(recheckBtn);
        refresh(true);
#if CHAINEDUP_ENABLE_LICENSING
        startTimer(2000);
#endif
    }

    ~LicenseOverlay() override { stopTimer(); }

    bool isUnlocked() const noexcept { return unlocked.load(std::memory_order_relaxed); }

    void refresh(bool force = false) {
        const auto mtime = licenseFile().getLastModificationTime();
        if (!force && mtime == lastSeen) return;
        lastSeen = mtime;
        state = checkLicenseOffline(productId);
        unlocked.store(state.isUnlocked(), std::memory_order_relaxed);
        setVisible(!state.isUnlocked());
        repaint();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(Cua::well.withAlpha(0.90f));
        const auto card = getLocalBounds().toFloat().withSizeKeepingCentre(420.0f, 196.0f);
        Cua::paintCard(g, card, true);

        g.setColour(Cua::ink);
        g.setFont(Cua::display(28.0f));
        g.drawText(displayName.toUpperCase() + " — LOCKED",
                   card.reduced(24.0f, 20.0f).removeFromTop(34.0f),
                   juce::Justification::centredLeft);

        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(13.5f));
        g.drawFittedText(state.detail,
                         card.reduced(24.0f, 20.0f).withTrimmedTop(46.0f).removeFromTop(44.0f).toNearestInt(),
                         juce::Justification::topLeft, 2);
    }

    void resized() override {
        const auto card = getLocalBounds().withSizeKeepingCentre(420, 196).reduced(24, 22);
        auto row = card.withTop(card.getBottom() - 36);
        activateBtn.setBounds(row.removeFromLeft(190));
        row.removeFromLeft(12);
        recheckBtn.setBounds(row.removeFromLeft(110));
    }

private:
    void timerCallback() override { refresh(false); }

    juce::String productId;
    juce::String displayName;
    LicenseCheckResult state;
    std::atomic<bool> unlocked { true };
    juce::Time lastSeen;
    juce::TextButton activateBtn, recheckBtn;
};

} // namespace cua
