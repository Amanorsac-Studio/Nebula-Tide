/*
  ==============================================================================
    Nebula Tide X - the Audio page in Settings (the app only; in a DAW the host
    owns the interface).

    Says in plain words what is open, how long a press takes to be heard, and
    what to do when a driver will not open. ASIO drivers, ASIO4ALL included,
    are chosen here like any other.
  ==============================================================================
*/
#pragma once

#include "XProcessor.h"
#include "XTheme.h"

namespace ntxui
{
// Notices when the sound device has gone - a driver that restarted and did not
// come back, an interface unplugged - and gets the sound going again.
// Ask it about twice a second; what it returns is for the person to read.
class AudioGuard
{
public:
    juce::String check (juce::AudioDeviceManager&);
private:
    int missed = 0;
    juce::AudioDeviceManager::AudioDeviceSetup wanted;
};

class AudioPage : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    AudioPage (NebulaTideXProcessor&, juce::AudioDeviceManager&, std::function<void()> save);
    ~AudioPage() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    // Keyboards, pads and pedals are listened to unless switched off here; ports
    // that only carry MIDI between programs wait to be switched on. Call now and
    // then: it opens whatever has been plugged in since.
    static bool listensTo (const NebulaTideXProcessor&, const juce::MidiDeviceInfo&);
    static void followMidi (NebulaTideXProcessor&, juce::AudioDeviceManager&, juce::Array<juce::MidiDeviceInfo>& known);
    // If nothing is open, the ordinary Windows output. True if it had to step in.
    static bool rescue (juce::AudioDeviceManager&);
    static juce::String explain (const juce::String& error, const juce::String& device, const juce::String& type);

    // Both return what went wrong, in words, or nothing.
    juce::String chooseType (const juce::String&);
    juce::String chooseDevice (const juce::String&);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
    void timerCallback() override;
    void rebuild();
    juce::String apply (juce::AudioDeviceManager::AudioDeviceSetup);
    void done (const juce::String& error, const juce::String& name = {});
    void quicken();
    NebulaTideXProcessor& proc;
    juce::AudioDeviceManager& dm;
    std::function<void()> save;
    juce::ComboBox type, device, rate, size;
    juce::StringArray typeNames;
    Btn testBtn { "Play a test sound", Btn::Look::onTile, Icon::speaker }, panelBtn { "Driver settings", Btn::Look::onTile }, scanBtn { "Look again", Btn::Look::onTile };
    juce::OwnedArray<juce::ToggleButton> outs, midi;
    juce::Array<juce::MidiDeviceInfo> inputs;
    struct Words { juce::String text; juce::Rectangle<int> area; int kind; };      // 0 label, 1 heading, 2 note, 3 problem
    std::vector<Words> words;
    juce::String status, problem, hint, heard;
    juce::Rectangle<int> heardArea;
    juce::AudioDeviceManager::AudioDeviceSetup goodSetup;
    juce::String goodType;
    bool building = false;
};
} // namespace ntxui
