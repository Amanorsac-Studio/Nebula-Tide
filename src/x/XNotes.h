/*
  ==============================================================================
    Nebula Tide X - which MIDI note plays which sound.

    Every sound has a note of its own, whatever channel it arrives on: several
    DAWs drop the channel when a clip lands on a track.

        C-1..B0   loops 1-24            C5..B5   textures 1-12
        C1..E1    controls, as in V2    C6..B7   transitions 13-36
        F1..B1    loops 25-31           C8..B8   pads 1-12 (which pad the keys play)
        C2..B2    transitions 1-12      C9..F9   loops 32-37
        C3..B4    the pad's key         F#9 stops the transitions, G9 everything

    Notes are given out in page order, but a sound that has been dragged to a
    timeline or played by a note keeps its note for good, so moving things about
    or adding sounds never changes a song that is already recorded. When more
    sounds than notes exist, one without a note gets one when it is needed.

    The map is saved with the project, and in a file that the app and every new
    plug-in go by, so that they agree.
  ==============================================================================
*/
#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <vector>
#include "LoopNames.h"

namespace xnotes
{
enum Kind { none = -1, transition = 0, texture, loop, pad, numMapped, key, stopTransitions, stopEverything };
struct Place { Kind kind = none; int slot = 0; };

constexpr int slotsFor[numMapped] = { 36, 12, 37, 12 };

inline Place placeOf (int n)
{
    if (n < 0 || n > 127) return {};
    if (n < 24)  return { loop, n };
    if (n < 29)  return {};
    if (n < 36)  return { loop, n - 29 + 24 };
    if (n < 48)  return { transition, n - 36 };
    if (n < 72)  return { key, n % 12 };
    if (n < 84)  return { texture, n - 72 };
    if (n < 108) return { transition, n - 84 + 12 };
    if (n < 120) return { pad, n - 108 };
    if (n < 126) return { loop, n - 120 + 31 };
    return { n == 126 ? stopTransitions : stopEverything, 0 };
}

inline int noteFor (Kind k, int slot)
{
    switch (k)
    {
        case loop:            return slot < 24 ? slot : slot < 31 ? slot - 24 + 29 : slot - 31 + 120;
        case transition:      return slot < 12 ? slot + 36 : slot - 12 + 84;
        case key:             return 48 + slot;
        case texture:         return 72 + slot;
        case pad:             return 108 + slot;
        case stopTransitions: return 126;
        case stopEverything:  return 127;
        default:              return -1;
    }
}

// Middle C is C4 here. Studio One and several others call the same note C3.
inline juce::String noteName (int n)
{
    static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n < 0 ? juce::String() : juce::String (names[n % 12]) + juce::String (n / 12 - 1);
}

class Map
{
public:
    Map() { for (int k = 0; k < numMapped; ++k) slots[k].resize ((size_t) slotsFor[k]); }

    const juce::String& nameAt (Kind k, int slot) const { return slots[k][(size_t) slot].name; }

    int find (Kind k, const juce::String& name) const
    {
        if (name.isNotEmpty())
            for (size_t i = 0; i < slots[k].size(); ++i) if (slots[k][i].name == name) return (int) i;
        return -1;
    }

    // Everything not kept, in this order, into the notes not kept.
    void fill (Kind k, const juce::StringArray& names)
    {
        juce::StringArray left;
        for (auto& n : names)
        {
            const int at = find (k, n);
            if (n.isNotEmpty() && (at < 0 || ! slots[k][(size_t) at].kept)) left.addIfNotAlreadyThere (n);
        }
        int next = 0;
        for (auto& s : slots[k]) if (! s.kept) s.name = next < left.size() ? left[next++] : juce::String();
    }

    // Gives the sound a note for good. `lost` is a kept sound that had to give
    // its note up, which takes more sounds in one project than there are notes.
    // A note given to something else with MIDI learn is passed over.
    int keep (Kind k, const juce::String& name, const std::function<bool (int)>& learned, juce::String* lost = nullptr, int wish = -1)
    {
        if (name.isEmpty()) return -1;
        auto free = [&] (int i) { return ! learned (noteFor (k, i)); };
        int at = find (k, name);
        if (at >= 0 && ! free (at)) { slots[k][(size_t) at] = {}; at = -1; }
        if (wish >= 0 && (at < 0 || ! slots[k][(size_t) at].kept) && ! slots[k][(size_t) wish].kept && free (wish))
        {
            if (at >= 0) slots[k][(size_t) at].name = slots[k][(size_t) wish].name;
            at = wish;
        }
        if (at < 0)
            for (int i = (int) slots[k].size(); --i >= 0 && at < 0;) if (! slots[k][(size_t) i].kept && free (i)) at = i;
        if (at < 0)
        {
            for (int i = (int) slots[k].size(); --i >= 0 && at < 0;) if (free (i)) at = i;
            if (at < 0) return -1;
            if (lost != nullptr) *lost = slots[k][(size_t) at].name;
        }
        auto& s = slots[k][(size_t) at];
        s.name = name; s.kept = true;
        return at;
    }
    // Takes over what the other map has kept, where that changes nothing here.
    void merge (const Map& other)
    {
        for (int k = 0; k < numMapped; ++k)
            for (size_t i = 0; i < slots[k].size(); ++i)
            {
                const auto& o = other.slots[k][i];
                if (! o.kept || slots[k][i].kept) continue;
                if (const int at = find ((Kind) k, o.name); at >= 0 && slots[k][(size_t) at].kept) continue;
                slots[k][i] = o;
            }
    }
    bool isKept (Kind k, int slot) const { return slots[k][(size_t) slot].kept; }

    // Only what is kept is worth saving: "kind slot name" on each line.
    juce::String toString() const
    {
        juce::StringArray lines;
        for (int k = 0; k < numMapped; ++k)
            for (size_t i = 0; i < slots[k].size(); ++i)
                if (slots[k][i].kept) lines.add (juce::String (k) + " " + juce::String ((int) i) + " " + slots[k][i].name);
        return lines.joinIntoString ("\n");
    }
    void fromString (const juce::String& text)
    {
        *this = Map();
        for (auto& line : juce::StringArray::fromLines (text))
        {
            const int k = line.upToFirstOccurrenceOf (" ", false, false).getIntValue();
            const auto rest = line.fromFirstOccurrenceOf (" ", false, false);
            const int slot = rest.upToFirstOccurrenceOf (" ", false, false).getIntValue();
            const auto name = rest.fromFirstOccurrenceOf (" ", false, false);
            if (k < 0 || k >= numMapped || slot < 0 || slot >= slotsFor[k] || name.isEmpty()) continue;
            slots[k][(size_t) slot] = { k == loop ? ntx::currentLoopName (name) : name, true };
        }
    }

private:
    struct Slot { juce::String name; bool kept = false; };
    std::vector<Slot> slots[numMapped];
};
} // namespace xnotes
