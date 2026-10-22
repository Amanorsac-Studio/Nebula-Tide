#pragma once
#include <juce_core/juce_core.h>

// ── Setlists ──────────────────────────────────────────────────────────────
//
// A service or a gig as an ordered list of songs. Each song remembers the
// state the player wants when it comes up: the preset, a second preset
// blended under it, and the key. Stepping through the list with a footswitch
// then sets all of that in one go, so nothing has to be found on screen
// mid-song.
//
// Kept as plain JSON in the person's own data folder, beside their presets,
// so it can be backed up and carried to another machine.

namespace setlist
{

struct Song
{
    juce::String title;
    juce::String presetA;          // by name - presets can be reinstalled or renamed
    juce::String presetB;          // empty for no blend
    float blend = 0.35f;           // how much of presetB, 0..1
    int   key = 0;                 // 0 = C .. 11 = B
};

struct Setlist
{
    juce::String name;
    juce::Array<Song> songs;
};

inline juce::var toVar (const Song& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("title", s.title);
    o->setProperty ("presetA", s.presetA);
    o->setProperty ("presetB", s.presetB);
    o->setProperty ("blend", s.blend);
    o->setProperty ("key", s.key);
    return juce::var (o);
}

inline Song songFromVar (const juce::var& v)
{
    Song s;
    if (auto* o = v.getDynamicObject())
    {
        s.title   = o->getProperty ("title").toString();
        s.presetA = o->getProperty ("presetA").toString();
        s.presetB = o->getProperty ("presetB").toString();
        s.blend   = juce::jlimit (0.0f, 1.0f, (float) (double) o->getProperty ("blend"));
        s.key     = juce::jlimit (0, 11, (int) o->getProperty ("key"));
    }
    return s;
}

inline juce::var toVar (const Setlist& l)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("name", l.name);
    juce::Array<juce::var> songs;
    for (const auto& s : l.songs) songs.add (toVar (s));
    o->setProperty ("songs", songs);
    return juce::var (o);
}

inline Setlist setlistFromVar (const juce::var& v)
{
    Setlist l;
    if (auto* o = v.getDynamicObject())
    {
        l.name = o->getProperty ("name").toString();
        if (auto* arr = o->getProperty ("songs").getArray())
            for (const auto& s : *arr) l.songs.add (songFromVar (s));
    }
    return l;
}

inline juce::Array<Setlist> load (const juce::File& file)
{
    juce::Array<Setlist> out;
    if (! file.existsAsFile()) return out;
    const auto root = juce::JSON::parse (file);
    if (auto* arr = root.getArray())
        for (const auto& v : *arr) out.add (setlistFromVar (v));
    return out;
}

inline bool save (const juce::File& file, const juce::Array<Setlist>& lists)
{
    juce::Array<juce::var> arr;
    for (const auto& l : lists) arr.add (toVar (l));
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (juce::JSON::toString (juce::var (arr)));
}

} // namespace setlist
