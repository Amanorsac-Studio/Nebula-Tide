/*
  ==============================================================================
    Nebula Tide X - setlists.

    A set is an ordered list of songs. A song remembers everything that should
    be ready when it comes up: pad, key, blended pad, loop, tempo, texture.

    Kept as JSON beside the person's presets, in a file of X's own: Nebula
    Tide 2 reads Setlists.json and would drop the extra fields on saving.
  ==============================================================================
*/
#pragma once

#include "../Setlist.h"

namespace xset
{

struct Song
{
    juce::String title;
    juce::String pad, blendPad;    // by name; empty = none
    float blend = 0.35f;
    int   key = 0;
    juce::String loop;             // by name; empty = none
    bool  loopPlays = true;        // start it, or just have it ready
    bool  tempoLock = false;
    double bpm = 0.0;              // 0 = the loop's own
    juce::String texture;
};

struct Set
{
    juce::String name;
    juce::Array<Song> songs;
};

inline juce::var toVar (const Song& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("title", s.title);
    o->setProperty ("pad", s.pad);
    o->setProperty ("blendPad", s.blendPad);
    o->setProperty ("blend", s.blend);
    o->setProperty ("key", s.key);
    o->setProperty ("loop", s.loop);
    o->setProperty ("loopPlays", s.loopPlays);
    o->setProperty ("tempoLock", s.tempoLock);
    o->setProperty ("bpm", s.bpm);
    o->setProperty ("texture", s.texture);
    return juce::var (o);
}

inline Song songFromVar (const juce::var& v)
{
    Song s;
    s.title     = v.getProperty ("title", "").toString();
    s.pad       = v.getProperty ("pad", "").toString();
    s.blendPad  = v.getProperty ("blendPad", "").toString();
    s.blend     = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("blend", 0.35));
    s.key       = juce::jlimit (0, 11, (int) v.getProperty ("key", 0));
    s.loop      = v.getProperty ("loop", "").toString();
    s.loopPlays = (bool) v.getProperty ("loopPlays", true);
    s.tempoLock = (bool) v.getProperty ("tempoLock", false);
    s.bpm       = (double) v.getProperty ("bpm", 0.0);
    if (s.bpm != 0.0) s.bpm = juce::jlimit (40.0, 240.0, s.bpm);
    s.texture   = v.getProperty ("texture", "").toString();
    return s;
}

inline bool save (const juce::File& file, const juce::Array<Set>& sets)
{
    juce::Array<juce::var> all;
    for (const auto& l : sets)
    {
        juce::Array<juce::var> songs;
        for (const auto& s : l.songs) songs.add (toVar (s));
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", l.name);
        o->setProperty ("songs", songs);
        all.add (juce::var (o));
    }
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (juce::JSON::toString (juce::var (all)));
}

inline juce::Array<Set> load (const juce::File& file)
{
    juce::Array<Set> out;
    const auto root = juce::JSON::parse (file);
    if (auto* arr = root.getArray())
        for (const auto& v : *arr)
        {
            Set l;
            l.name = v.getProperty ("name", "").toString();
            if (auto* songs = v.getProperty ("songs", {}).getArray())
                for (const auto& s : *songs) l.songs.add (songFromVar (s));
            out.add (l);
        }
    return out;
}

// Sets made in Nebula Tide 2: pads, keys and blends, no loops.
inline juce::Array<Set> fromV2 (const juce::File& file)
{
    juce::Array<Set> out;
    for (const auto& l : setlist::load (file))
    {
        Set x;
        x.name = l.name;
        for (const auto& s : l.songs)
        {
            Song y;
            y.title = s.title; y.pad = s.presetA; y.blendPad = s.presetB; y.blend = s.blend; y.key = s.key;
            x.songs.add (y);
        }
        out.add (x);
    }
    return out;
}

} // namespace xset
