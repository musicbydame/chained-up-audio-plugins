// licence-check: what a Chained Up plug-in decides about this Mac's licence, plus a self-test of
// the Ed25519 check against a freshly issued code (tampered email / signature must fail).
//   Usage: licence-check [email code] | --start-trial   (code = a CUA2-... from issue_friend_key)
#include "ChainedUpLicense.h"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc > 1 && juce::String(argv[1]) == "--start-trial") // test hook: what the overlay's trial button does
        std::printf("trial %s\n", cua::startTrial() ? "started" : "not started (one already exists)");
    const auto r = cua::checkLicenseOffline("velvet");
    std::printf("this Mac: %s (%s)\n", r.isUnlocked() ? "UNLOCKED" : "LOCKED", r.detail.toRawUTF8());

    // trial seal: stable for one start time, different for any other (so an edited date fails)
    const auto tag = cua::trialTag(1764600000000);
    if (tag.length() != 64 || tag != cua::trialTag(1764600000000) || tag == cua::trialTag(1764600000001)) {
        std::printf("FAIL trial seal\n");
        return 1;
    }
    std::printf("ok   trial seal\n");
    if (argc < 3) return 0;

    const juce::String email(argv[1]), code(argv[2]);
    juce::MemoryOutputStream raw;
    juce::String b64 = code.fromFirstOccurrenceOf("CUA2-", false, true).replaceCharacters("-_", "+/");
    while (b64.length() % 4 != 0) b64 << "=";
    if (!juce::Base64::convertFromBase64(raw, b64) || raw.getDataSize() != 64) { std::printf("not a CUA2 code\n"); return 2; }
    const auto sig = juce::Base64::toBase64(raw.getData(), raw.getDataSize());

    int fails = 0;
    auto expect = [&](bool got, bool want, const char* what) {
        std::printf("%s %s\n", got == want ? "ok  " : "FAIL", what);
        fails += got != want;
    };
    expect(cua::verifyEmailLifetime(email, sig), true, "genuine code verifies");
    expect(cua::verifyEmailLifetime("  " + email.toUpperCase() + " ", sig), true, "email case/spaces ignored like the Hub");
    expect(cua::verifyEmailLifetime("x" + email, sig), false, "different email rejected");
    auto bent = raw.getMemoryBlock();
    static_cast<char*>(bent.getData())[10] ^= 1;
    expect(cua::verifyEmailLifetime(email, juce::Base64::toBase64(bent.getData(), bent.getSize())), false, "flipped signature bit rejected");
    expect(cua::verifyEmailLifetime(email, "AAAA"), false, "short signature rejected");
    return fails;
}
