// NebulaXUiTest <folder> --shots: pictures for the website and the stores, at
// twice the size, with a made-up set and no real song titles on the screen.
#pragma once
static void big (juce::Component& c, const juce::String& name, float scale = 2.0f)
{
    pump (500);
    c.createComponentSnapshot (c.getLocalBounds(), true, scale); pump (600);
    auto f = out.getChildFile (name + ".png"); f.deleteFile();
    juce::FileOutputStream s (f);
    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, scale), s);
    std::cout << "  " << name << std::endl;
}

static int shots()
{
    const auto setFile = P::setlistFile();
    const bool had = setFile.existsAsFile();
    const auto keep = had ? setFile.loadFileAsString() : juce::String();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
    auto own = unlocked();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    auto& p = *own;
    p.setRateAndBufferSizeDetails (48000.0, block); p.prepareToPlay (48000.0, block); pump (2000);
    for (int i = 0; i < p.getPresets().size(); ++i) std::cout << "pad " << i << " " << p.getPresets()[i].name << std::endl;
    for (int i = 0; i < p.getAuxSounds (1).size(); ++i) std::cout << "texture " << i << " " << p.getAuxSounds (1)[i].name << std::endl;
    for (int i : { 9, 23, 61, 67, 68, 69 }) std::cout << "loop " << i << " " << p.getLoops()[i].name << std::endl;

    // Only what ships: pads somebody made on this computer stay off the pictures.
    auto& pads = const_cast<std::remove_const_t<std::remove_reference_t<decltype (p.getPresets())>>&> (p.getPresets());
    while (pads.size() > 7) pads.remove (pads.size() - 1);
    p.addSet ("Sunday morning");
    auto add = [&p] (const char* title, int pad, int key, int loop, int texture, double bpm)
    {
        xset::Song s; s.title = title; s.key = key;
        s.pad = p.getPresets()[pad % p.getPresets().size()].name;
        if (loop >= 0) s.loop = p.getLoops()[loop].name;
        if (texture >= 0 && texture < p.getAuxSounds (1).size()) s.texture = p.getAuxSounds (1)[texture].name;
        if (bpm > 0) { s.bpm = bpm; s.tempoLock = true; }
        p.addSong (s);
    };
    add ("Walk in", 4, 2, -1, 2, 0);
    add ("Opening praise", 3, 4, 10, -1, 0);
    add ("Praise medley", 6, 4, 18, -1, 0);
    add ("Worship", 0, 9, 68, 3, 72);
    add ("Message", 5, 9, -1, -1, 0);
    add ("Altar call", 1, 2, 69, 2, 0);
    add ("Closing praise", 3, 7, 61, -1, 0);

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* e = dynamic_cast<NebulaTideXEditor*> (ed.get());
    e->setSize (1440, 900); e->setVisible (true); pump (5000);
    auto tip = [&] (const juce::String& t) { return find<juce::Button> (*e, [&] (juce::Button& b) { return b.getTooltip().startsWith (t); }); };
    auto only = [&] (const juce::String& kind)
    {
        auto* c = find<ntxui::Chips> (*e, [&] (ntxui::Chips& x) { for (auto& i : x.getChips()) if (i.text == kind) return x.isShowing() || x.getWidth() > 0; return false; });
        if (c == nullptr) { check (false, "there is a chip called " + kind); return; }
        for (int i = 0; i < c->getChips().size(); ++i) if (c->getChips()[i].text == kind) { c->selected = i; if (c->onChoose) c->onChoose (i); c->repaint(); }
        pump (300);
    };
    auto music = [&]
    {
        p.stopAll(); render (p, 1.0);
        p.selectPad (3); p.selectLoop (10); pump (1500); p.playLoop(); render (p, 2.3);
        p.triggerAux (0, 0); p.triggerAux (0, 6); p.triggerAux (0, 14); pump (500); render (p, 0.9);
        p.selectLoop (15); pump (900);
    };
    music();
    for (auto [w, h, tag] : { std::tuple<int, int, const char*> { 1440, 900, "desktop" } })
    {
        const float scale = w > 1000 ? 2.0f : 3.0f;
        const juce::String t (tag);
        e->setSize (w, h); pump (400);
        e->showPage (0); big (*e, t + "-transitions", scale);
        e->showPage (1); only ("African Praise"); big (*e, t + "-loops", scale);
        e->showPage (2); big (*e, t + "-pads", scale);
        e->showPage (5); big (*e, t + "-mixer", scale);
    }
    e->setSize (1440, 900);
    e->showPage (0);
    if (auto* k = tip ("On-screen keyboard")) { k->triggerClick(); big (*e, "desktop-keyboard"); k->triggerClick(); pump (200); }
    e->showPage (1); only ("African Praise");
    if (auto* k = tip ("To your DAW")) { p.dragAudio = false; k->triggerClick(); big (*e, "desktop-to-your-daw"); e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (400); }
    e->showPage (4); p.stopAll(); render (p, 2.0); p.playSong (1); pump (3000); render (p, 2.2);
    big (*e, "desktop-setlist");
    p.stopAll(); ed.reset(); p.editorBeingDeleted (nullptr); own.reset();
    if (had) setFile.replaceWithText (keep); else setFile.deleteFile();
    return failures;
}
