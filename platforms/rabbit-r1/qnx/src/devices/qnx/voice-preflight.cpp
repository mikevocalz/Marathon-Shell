#include "VoiceAudio.h"
#include "voice-config.h"
#include <cstdio>

// Inspect metadata only. Opening the modem could take ownership of a live call.
int main() {
    int  failed = 0;
    auto check  = [&](const char *label, const char *path) {
        bool ok = voiceDeviceReady(path);
        std::printf("%s %s %s\n", label, path, ok ? "accessible" : "unavailable or unsafe");
        failed += !ok;
    };
    check("AT", R1_VOICE_AT);
#ifdef R1_VOICE_PCM
    check("handset", R1_VOICE_HANDSET);
    check("radio", R1_VOICE_RADIO);
#else
    std::puts("Board-managed audio required");
#endif
    std::puts("Metadata only. Registration and calls untested.");
    return failed ? 1 : 0;
}
