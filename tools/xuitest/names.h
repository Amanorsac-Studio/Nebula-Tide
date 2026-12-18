// NebulaXUiTest <folder> --names: no built-in loop carries a song title, and
// what was saved under the old names still finds the same loop.
#pragma once
static int namesTest()
{
    auto own = unlocked();
    auto& p = *own;
    const auto& loops = p.getLoops();
    check (loops.size() >= 72, "all the built-in loops are there", juce::String (loops.size()));
    int titled = 0;
    for (const char* t : { "Ga Shi Nan", "Work It Out", "Great And Mighty", "Able", "Faithful", "Indescribable", "Promises", "Stand", "Bless The Lord", "Chasing",
                           "Closer", "Friend Of God", "Jehovah", "Worthy", "Eyes Of My Heart", "Shabach", "Best Day", "This Is The Day", "Greater Tomorrow", "Mma", "Surely", "Caribbean" })
        for (auto& l : loops) if (l.name.containsIgnoreCase (t)) { ++titled; std::cout << "        " << l.name << std::endl; }
    check (titled == 0, "no loop is named after a song");
    int now = -1;
    for (int i = 0; i < loops.size(); ++i) if (loops[i].name == "Contemporary Praise - Loop 04") now = i;
    const auto setFile = P::setlistFile();
    const bool had = setFile.existsAsFile();
    const auto keep = had ? setFile.loadFileAsString() : juce::String();
    p.addSet ("names test");
    xset::Song s; s.title = "Old"; s.loop = "contemporary praise - friend of god";
    p.addSong (s);
    p.playSong (0);
    check (now >= 0 && p.getSelectedLoop() == now, "a song saved with an old name plays the renamed loop", loops[p.getSelectedLoop()].name);
    check (std::abs (loops[now].bpm - 128.0) < 0.01, "the same loop, at its own tempo", juce::String (loops[now].bpm));
    if (had) setFile.replaceWithText (keep); else setFile.deleteFile();
    xnotes::Map m;
    m.fromString ("2 5 Reggae - Mma Mma");
    check (m.find (xnotes::loop, "Reggae - Loop 03") == 5, "a MIDI note saved for an old name keeps its loop");
    bool waltz = false; for (auto& l : loops) waltz = waltz || l.name == "Odd Meter - Waltz Groove";
    check (waltz, "the loops that were not renamed are unchanged");
    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
