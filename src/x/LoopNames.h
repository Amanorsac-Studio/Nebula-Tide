// Built-in loops that were renamed on 17 December 2026: they had carried song titles.
// Setlists, MIDI notes and saved sessions made before then still name the old ones.
#pragma once
#include <juce_core/juce_core.h>

namespace ntx
{
inline juce::String currentLoopName (const juce::String& name)
{
    static const char* const renamed[][2] = {
        { "6-8 Praise - Ga Shi Nan", "6-8 Praise - Loop 01" },
        { "6-8 Praise - God Will Work It Out", "6-8 Praise - Loop 02" },
        { "6-8 Praise - Great And Mighty", "6-8 Praise - Loop 03" },
        { "6-8 Praise - He's Able", "6-8 Praise - Loop 04" },
        { "6-8 Praise - I Call You Faithful", "6-8 Praise - Loop 05" },
        { "6-8 Praise - I Call You Faithful (Var 2)", "6-8 Praise - Loop 06" },
        { "6-8 Praise - Indescribable", "6-8 Praise - Loop 07" },
        { "6-8 Praise - Promises", "6-8 Praise - Loop 08" },
        { "6-8 Praise - Stand", "6-8 Praise - Loop 09" },
        { "Contemporary Praise - Bless The Lord", "Contemporary Praise - Loop 01" },
        { "Contemporary Praise - Chasing After You", "Contemporary Praise - Loop 02" },
        { "Contemporary Praise - Come A Little Closer", "Contemporary Praise - Loop 03" },
        { "Contemporary Praise - Friend Of God", "Contemporary Praise - Loop 04" },
        { "Contemporary Praise - Funky", "Contemporary Praise - Loop 05" },
        { "Contemporary Praise - Great Jehovah", "Contemporary Praise - Loop 06" },
        { "Contemporary Praise - Lord You're Worthy", "Contemporary Praise - Loop 07" },
        { "Contemporary Praise - Lord You're Worthy (Var 2)", "Contemporary Praise - Loop 08" },
        { "Contemporary Praise - Open The Eyes Of My Heart", "Contemporary Praise - Loop 09" },
        { "Contemporary Praise - Praise", "Contemporary Praise - Loop 10" },
        { "Contemporary Praise - Shabach", "Contemporary Praise - Loop 11" },
        { "Contemporary Praise - The Best Day Of My Life", "Contemporary Praise - Loop 12" },
        { "Contemporary Praise - The Best Day Of My Life (Var 2)", "Contemporary Praise - Loop 13" },
        { "Contemporary Praise - This Is The Day", "Contemporary Praise - Loop 14" },
        { "Reggae - Caribbean Medley", "Reggae - Loop 01" },
        { "Reggae - Greater Tomorrow", "Reggae - Loop 02" },
        { "Reggae - Mma Mma", "Reggae - Loop 03" },
        { "Reggae - Reggae Straight", "Reggae - Loop 04" },
        { "Reggae - Surely Goodness", "Reggae - Loop 05" },
    };
    for (auto& r : renamed) if (name.equalsIgnoreCase (r[0])) return r[1];
    return name;
}
}
