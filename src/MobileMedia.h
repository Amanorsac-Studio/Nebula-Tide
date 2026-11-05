#pragma once
#include <juce_core/juce_core.h>
#include <functional>

// ── Phone integration ─────────────────────────────────────────────────────
//
// The parts of a sleep app that live outside the window: the lock-screen
// player (title, play/stop, earbud buttons), a headphone-pull signal, and the
// screen brightness. iOS and Android have their own files; everywhere else
// these are no-ops, so the editor can call them without thinking about it.

namespace mobilemedia
{
    struct Callbacks
    {
        std::function<void()> onPlay, onStop, onHeadphonesPulled;
    };

    // Called once from the editor on the message thread.
    void init (const Callbacks&);
    void shutdown();

    // What the lock screen shows. Cheap to call often; only changes are sent.
    void setNowPlaying (const juce::String& title, const juce::String& subtitle, bool playing);

    // 0..1 dims the screen for the night; a negative value restores the
    // system setting. No-op on desktop.
    void setScreenBrightness (float level);

   #if ! (JUCE_IOS || JUCE_ANDROID)
    inline void init (const Callbacks&) {}
    inline void shutdown() {}
    inline void setNowPlaying (const juce::String&, const juce::String&, bool) {}
    inline void setScreenBrightness (float) {}
   #endif
}
