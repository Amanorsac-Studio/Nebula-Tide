// NebulaXUiTest <folder> --lock: the app without a key. The license client has
// a test of its own (tools/xlicence); this one is about what the lock does.
#pragma once
static int lockTest()
{
   #if ! NEBULA_REQUIRE_LICENSE
    // Windows and Android: there is no lock to test, so make sure there is none.
    auto free = std::make_unique<P>();
    free->setRateAndBufferSizeDetails (48000.0, block); free->prepareToPlay (48000.0, block); pump (2500);
    check (! free->isLocked(), "this build has no lock");
    free->selectLoop (9); pump (2000); free->playLoop(); pump (300);
    check (render (*free, 2.0).getMagnitude (0, 48000) > 0.01f, "it plays straight away, without a key");
    std::unique_ptr<juce::AudioProcessorEditor> w (free->createEditor());
    w->setVisible (true); w->setSize (1280, 760); pump (1500);
    check (find<ntxui::KeyScreen> (*w, [] (auto&) { return true; }) == nullptr, "no key screen");
    shot (*w, "open-window");
    w.reset(); free->editorBeingDeleted (nullptr);
    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
   #else
    check (NEBULA_REQUIRE_LICENSE != 0, "this build asks for a key");
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
    auto own = std::make_unique<P>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    auto& p = *own;
    if (p.license.isLicensed()) { std::cout << "  This computer has a real license; the lock can't be tested here." << std::endl; return 2; }
    p.setRateAndBufferSizeDetails (48000.0, block); p.prepareToPlay (48000.0, block); pump (2500);
    auto loud = [&] (double s) { return render (p, s).getMagnitude (0, (int) (s * 48000) / block * block); };

    std::cout << "Locked" << std::endl;
    check (p.needsKey.load() && p.isLocked(), "a new copy is locked");
    p.selectLoop (9); pump (2000); p.playLoop(); p.triggerAux (0, 0); p.selectPad (0);
    check (loud (2.0) == 0.0f, "nothing can be heard, whatever is started");
    p.stopAll();
    {
        juce::AudioBuffer<float> b (2, block);
        juce::MidiBuffer m;
        float top = 0.0f;
        for (int n = 0; n < 128; ++n) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 110), 0);
        for (int i = 0; i < 100; ++i) { b.clear(); b.setSample (0, 0, 0.5f); p.processBlock (b, m); top = juce::jmax (top, b.getMagnitude (0, block)); }
        render (p, 15.0);
        check (top == 0.0f, "nor by playing notes into it, nor is the input let through");
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto& e = *dynamic_cast<NebulaTideXEditor*> (ed.get());
    e.setVisible (true); e.setSize (1280, 760); pump (900);
    auto* screen = find<ntxui::KeyScreen> (e, [] (auto&) { return true; });
    check (screen != nullptr && screen->getBounds() == e.getLocalBounds(), "the key screen covers the window");
    shot (e, "key-screen");
    if (screen == nullptr) return 1;
    for (int x = 20; x < e.getWidth(); x += 60)
        for (int y = 20; y < e.getHeight(); y += 40)
            if (auto* c = e.getComponentAt (x, y); c != nullptr && c != screen && ! screen->isParentOf (c)) { check (false, "something under it can be clicked", juce::String (typeid (*c).name()) + " " + c->getBounds().toString() + " at " + juce::String (x) + "," + juce::String (y)); x = y = 99999; }
    e.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)); pump (200);
    check (! p.isLoopPlaying(), "the space bar does nothing");
    check (! e.isInterestedInFileDrag ({ "C:\\a\\loop.wav" }), "files can't be dropped");

    auto* go = find<ntxui::Btn> (*screen, [] (auto& b) { return b.getButtonText() == "Activate"; });
    go->triggerClick(); pump (300);
    shot (e, "key-empty");
    e.setSize (640, 340); pump (500); shot (e, "key-small");
    e.setSize (1100, 680); pump (400);

    std::cout << "Open" << std::endl;
    p.needsKey.store (false); pump (500);
    check (find<ntxui::KeyScreen> (e, [] (auto&) { return true; }) == nullptr, "the screen goes by itself when the key is accepted");
    check (loud (0.5) < 0.0001f, "and nothing that was started before bursts out");
    p.playLoop(); pump (300);
    check (loud (2.0) > 0.01f, "then it plays");

    std::cout << "Running out while playing" << std::endl;
    p.needsKey.store (true);
    check (loud (3.0) > 0.01f && ! p.isLocked(), "what is playing plays on");
    p.stopAll();
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    int blocksLeft = 48000 / block * 60;
    while (! p.isLocked() && --blocksLeft > 0) render (p, 0.01);
    check (p.isLocked(), "and it locks once that has ended", juce::String (60.0 - blocksLeft * 0.01, 1) + " s");
    juce::ignoreUnused (t0);
    pump (400);
    check (find<ntxui::KeyScreen> (e, [] (auto&) { return true; }) != nullptr, "with the key screen back");

    p.needsKey.store (false); pump (400);
    for (auto* c : e.getChildren())
        if (auto* b = dynamic_cast<ntxui::Btn*> (c); b != nullptr && b->getTooltip() == "Your license") b->onClick();
    pump (900);
    check (find<ntxui::LicencePanel> (e, [] (auto&) { return true; }) != nullptr, "the license panel opens");
    shot (e, "license-panel");
    if (auto* b = find<ntxui::Btn> (e, [] (auto& x) { return x.getButtonText() == "Deactivate this computer"; })) b->triggerClick();
    pump (900);
    check (find<ntxui::Btn> (e, [] (auto& x) { return x.getButtonText() == "Deactivate"; }) != nullptr, "deactivating asks first");
    shot (e, "license-sure");

    std::cout << "Files that are too big" << std::endl;
    auto big = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("toobig", ".wav");
    {
        HANDLE h = CreateFileW (big.getFullPathName().toWideCharPointer(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        DWORD n; DeviceIoControl (h, 0x900c4 /* sparse: takes no room */, nullptr, 0, nullptr, 0, &n, nullptr);
        LARGE_INTEGER l; l.QuadPart = P::maxImportBytes + 1; SetFilePointerEx (h, l, nullptr, FILE_BEGIN); SetEndOfFile (h); CloseHandle (h);
    }
    check (p.importLoop (big).getErrorMessage().contains ("too big") && p.importSound (0, big).getErrorMessage().contains ("too big"), "are refused");
    big.deleteFile();
    ed.reset(); own->editorBeingDeleted (nullptr);
    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
   #endif
}
