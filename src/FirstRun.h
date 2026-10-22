#pragma once
#include "PluginProcessor.h"

// ── First-run flags ────────────────────────────────────────────────────────
//
// Small facts about what the person has already seen: whether the tour has
// run, whether SETLIST has been opened. Kept beside their presets rather than
// in the plugin state, because they are about the person, not any session.

namespace firstrun
{

inline juce::File file()
{
    return NebulaTideProcessor::userContentDir().getParentDirectory().getChildFile ("firstrun.json");
}

inline bool get (const juce::String& key)
{
    const auto v = juce::JSON::parse (file());
    return v.isObject() && (bool) v.getProperty (key, false);
}

inline void set (const juce::String& key, bool value)
{
    auto v = juce::JSON::parse (file());
    if (! v.isObject())
        v = juce::var (new juce::DynamicObject());
    v.getDynamicObject()->setProperty (key, value);
    file().getParentDirectory().createDirectory();
    file().replaceWithText (juce::JSON::toString (v));
}

} // namespace firstrun
