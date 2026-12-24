// Nebula Tide - checks that drive the real processor, without a window.
//
//   NebulaEngineTest          everything but the sleep timer (seconds)
//   NebulaEngineTest sleep    the sleep timer run to its end (just over a minute)

#include "../../src/PluginProcessor.h"
#include <iostream>
#include <new>

static int failures = 0;

static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << what;
    if (detail.isNotEmpty()) std::cout << "   [" << detail << "]";
    std::cout << std::endl;
    if (! ok) ++failures;
}

static constexpr int block = 512;

static float runBlock (NebulaTideProcessor& p, juce::MidiBuffer midi = {})
{
    juce::AudioBuffer<float> b (2, block);
    b.clear();
    p.processBlock (b, midi);
    return b.getMagnitude (0, block);
}

// Loudest level heard over a stretch of real time; stops early once over `enough`.
static float listen (NebulaTideProcessor& p, int ms, float enough = 1.0e9f)
{
    float peak = 0.0f;
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end && peak < enough)
    {
        peak = juce::jmax (peak, runBlock (p));
        juce::Thread::sleep (2);
    }
    return peak;
}

static std::unique_ptr<NebulaTideProcessor> make()
{
    auto p = std::make_unique<NebulaTideProcessor>();
    p->prepareToPlay (44100.0, block);
    return p;
}

static void pump (int ms)
{
    juce::Timer::callAfterDelay (ms, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
}

static void testStopWhileLoading()
{
    std::cout << "\nStop pressed while a sound is still loading" << std::endl;
    {
        auto p = make();
        p->selectPad (0);
        check (listen (*p, 8000, 0.001f) > 0.001f, "a pad normally sounds");
    }
    {
        auto p = make();
        p->selectPad (0);
        p->stopAll();
        const float peak = listen (*p, 4000);
        check (peak < 1.0e-5f, "STOP right after PLAY stays stopped", "peak " + juce::String (peak, 6));
    }
    if (auto p = make(); ! p->getAuxSounds (1).isEmpty())
    {
        p->triggerAux (1, 0);
        p->stopAux (1);
        const float peak = listen (*p, 4000);
        check (peak < 1.0e-5f, "a texture stopped while loading stays stopped", "peak " + juce::String (peak, 6));
    }
}

static void testAllNotesOff()
{
    std::cout << "\nAll-notes-off with note gating on" << std::endl;
    auto p = make();
    p->setNonRealtime (true);
    p->noteGate.store (true);

    juce::MidiBuffer on;
    on.addEvent (juce::MidiMessage::noteOn (1, NebulaTideProcessor::keyZoneLo, 1.0f), 0);
    runBlock (*p, on);
    check (p->getCurrentPadIndex() >= 0, "a held key starts the pad");

    juce::MidiBuffer off;
    off.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    runBlock (*p, off);
    check (p->getCurrentPadIndex() < 0, "all-notes-off releases it");

    // Tapped, not held: the message must not stop a pad the person started.
    p->selectPad (0);
    runBlock (*p, off);
    check (p->getCurrentPadIndex() >= 0, "it leaves a pad started by hand alone");
}

static void testDestroyedAfterRestore()
{
    std::cout << "\nInstance deleted straight after its state is restored" << std::endl;
    juce::MemoryBlock state;
    {
        auto p = make();
        p->selectPad (0);
        p->getStateInformation (state);
    }
    // Scribbled over once destroyed, so a late callback cannot get away with it.
    void* raw = ::operator new (sizeof (NebulaTideProcessor), std::align_val_t (64));
    auto* p = new (raw) NebulaTideProcessor();
    p->setStateInformation (state.getData(), (int) state.getSize());
    p->~NebulaTideProcessor();
    std::memset (raw, 0xdd, sizeof (NebulaTideProcessor));
    pump (300);
    ::operator delete (raw, std::align_val_t (64));
    check (true, "nothing touches the deleted instance");
}

static void testReloadWhileLoading()
{
    std::cout << "\nLibrary reloaded while sounds are loading" << std::endl;
    auto p = make();
    for (int i = 0; i < 12; ++i)
    {
        p->selectPad (i % juce::jmax (1, p->getPresets().size()));
        if (! p->getAuxSounds (0).isEmpty()) p->triggerAux (0, 0);
        juce::Thread::sleep (15);
        p->reloadLibrary();
    }
    p->selectPad (0);
    check (listen (*p, 8000, 0.001f) > 0.001f, "it still plays afterwards");
}

static void testSleep()
{
    std::cout << "\nPlaying again after the sleep timer has ended" << std::endl;
    auto p = make();
    p->setSleepTimer (1);
    p->selectPad (0);
    const auto end = juce::Time::getMillisecondCounter() + 63000;
    while (juce::Time::getMillisecondCounter() < end) { runBlock (*p); juce::Thread::sleep (10); }
    check (p->getCurrentPadIndex() < 0, "the timer stops the pad");
    p->consumeSleepFinished();
    p->stopAll();
    p->selectPad (0);
    const float peak = listen (*p, 8000, 0.001f);
    check (peak > 0.001f, "PLAY afterwards makes sound", "peak " + juce::String (peak, 6));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (make()->getPresets().isEmpty()) { std::cout << "no presets found; run it from the repo build" << std::endl; return 2; }

    if (argc > 1 && juce::String (argv[1]) == "sleep") testSleep();
    else
    {
        testStopWhileLoading();
        testAllNotesOff();
        testReloadWhileLoading();
        testDestroyedAfterRestore();   // last: a failure here is a crash
    }
    std::cout << "\n" << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED").toStdString() << std::endl;
    return failures == 0 ? 0 : 1;
}
