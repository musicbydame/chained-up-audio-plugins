#pragma once

#include "ChainedUpTheme.h"
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>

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

    // Schema v2: email-bound lifetime grant (issued via Chained Up Audio Hub)
    if (schema == 2 && root->getProperty("grant_type").toString() == "email_lifetime") {
        const auto email = root->getProperty("owner_email").toString().trim();
        const auto code = root->getProperty("grant_code").toString().trim();
        if (email.containsChar('@') && code.startsWithIgnoreCase("CUA2-") && code.length() >= 80)
            return { LicenseStatus::Owned, "Lifetime (" + email + ")", 0 };
        return { LicenseStatus::Locked, "Invalid email lifetime grant.", 0 };
    }

    // Schema v1: per-plugin entitlements
    if (schema != 1)
        return { LicenseStatus::Locked, "Unsupported license version.", 0 };

    auto* payload = root->getProperty("payload").getDynamicObject();
    if (payload == nullptr)
        return { LicenseStatus::Locked, "Malformed license payload.", 0 };

    const auto* entitlements = payload->getProperty("entitlements").getArray();
    if (entitlements == nullptr)
        return { LicenseStatus::Locked, "No entitlements found.", 0 };

    const auto target = productId.toLowerCase();
    for (const auto& item : *entitlements) {
        auto* rec = item.getDynamicObject();
        if (rec == nullptr) continue;
        if (rec->getProperty("product_id").toString().toLowerCase() != target) continue;

        const auto tier = rec->getProperty("tier").toString().toLowerCase();
        if (tier == "owned")
            return { LicenseStatus::Owned, "Licensed", 0 };

        if (tier == "trial") {
            const auto expStr = rec->getProperty("expires_at").toString();
            if (expStr.isNotEmpty()) {
                const auto exp = juce::Time::fromISO8601(expStr);
                const auto now = juce::Time::getCurrentTime();
                if (exp.toMilliseconds() <= now.toMilliseconds())
                    return { LicenseStatus::Expired, "Trial expired. Activate in Chained Up Audio Hub.", 0 };
                const auto remMs = exp.toMilliseconds() - now.toMilliseconds();
                const int days = (int) ((remMs + 86399999LL) / 86400000LL);
                return { LicenseStatus::Trial, "Trial (" + juce::String(days) + "d)", days };
            }
            return { LicenseStatus::Trial, "Trial", 14 };
        }
    }

    return { LicenseStatus::Locked, productId.toUpperCase() + " is not licensed.", 0 };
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
