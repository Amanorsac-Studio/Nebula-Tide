#pragma once
#include <juce_core/juce_core.h>

// The audio thread's side of a lock the others hold for a moment only: it waits
// a few microseconds rather than skip a block, which would be heard as a gap.
struct BriefLock
{
    explicit BriefLock (juce::SpinLock& l) noexcept : lock (l)
    {
        for (int i = 0; i < 4000 && ! held; ++i) held = lock.tryEnter();
    }
    ~BriefLock() noexcept { if (held) lock.exit(); }
    juce::SpinLock& lock;
    bool held = false;
    JUCE_DECLARE_NON_COPYABLE (BriefLock)
};
