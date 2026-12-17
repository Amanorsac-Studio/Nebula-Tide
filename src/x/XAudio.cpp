/*
  ==============================================================================
    Nebula Tide X - the Audio page in Settings. See XAudio.h.
  ==============================================================================
*/
#include "XAudio.h"

namespace ntxui
{
static juce::String typeTitle (const juce::String& t)
{
    if (t == "ASIO") return "ASIO (fastest; interface driver or ASIO4ALL)";
    if (t == "Windows Audio") return "Windows Audio (works with everything)";
    if (t == "Windows Audio (Low Latency Mode)") return "Windows Audio, low latency";
    if (t == "Windows Audio (Exclusive Mode)") return "Windows Audio, exclusive";
    return t;
}

AudioPage::AudioPage (NebulaTideXProcessor& p, juce::AudioDeviceManager& m, std::function<void()> s) : proc (p), dm (m), save (std::move (s))
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &type, &device, &rate, &size, &testBtn, &panelBtn, &scanBtn }) addAndMakeVisible (c);
    type.setTitle ("Driver"); device.setTitle ("Output"); rate.setTitle ("Sample rate"); size.setTitle ("Buffer");
    if (dm.getCurrentAudioDevice() != nullptr) { goodSetup = dm.getAudioDeviceSetup(); goodType = dm.getCurrentAudioDeviceType(); }

    type.onChange = [this] { if (! building) chooseType (typeNames[type.getSelectedId() - 1]); };
    device.onChange = [this] { if (! building) chooseDevice (device.getText()); };
    rate.onChange = [this] { if (building) return; auto x = dm.getAudioDeviceSetup(); x.sampleRate = rate.getSelectedId(); done (apply (x)); };
    size.onChange = [this] { if (building) return; auto x = dm.getAudioDeviceSetup(); x.bufferSize = size.getSelectedId(); done (apply (x)); };
    testBtn.iconSize = 16.0f;
    testBtn.onClick = [this] { dm.playTestSound(); };
    panelBtn.onClick = [this]
    {
        auto* d = dm.getCurrentAudioDevice();
        if (d != nullptr && d->showControlPanel()) { dm.closeAudioDevice(); dm.restartLastAudioDevice(); }
        rebuild();
    };
    scanBtn.setTooltip ("Look for interfaces and controllers plugged in since");
    scanBtn.onClick = [this]
    {
        if (auto* t = dm.getCurrentDeviceTypeObject()) t->scanForDevices();
        if (dm.getCurrentAudioDevice() == nullptr) dm.restartLastAudioDevice();
        rebuild();
    };
    dm.addChangeListener (this);
    rebuild();
    startTimerHz (10);
}

AudioPage::~AudioPage()
{
    dm.removeChangeListener (this);
    // Never leave Settings silent: go back to what last worked.
    if (dm.getCurrentAudioDevice() == nullptr && goodType.isNotEmpty())
    {
        dm.setCurrentAudioDeviceType (goodType, true);
        dm.setAudioDeviceSetup (goodSetup, true);
        if (save) save();
    }
}

juce::String AudioPage::explain (const juce::String& error, const juce::String& name, const juce::String& kind)
{
    const auto said = error.trim().trimCharactersAtEnd (".");
    const auto detail = said.isEmpty() ? juce::String() : " The driver says: " + said + ".";
    const auto what = name.isEmpty() ? juce::String ("That driver") : name;
    if (name.containsIgnoreCase ("ASIO4ALL"))
        return "ASIO4ALL did not open. Close other programs that are using the sound card, then choose it again. If it stays silent, "
               "open ASIO4ALL's own panel from the Windows tray and switch on the output you want." + detail;
    if (kind == "ASIO")
        return what + " did not open. Check that it is plugged in and switched on, and that no other program is using it." + detail;
    return what + " did not open." + detail;
}

juce::String AudioPage::apply (juce::AudioDeviceManager::AudioDeviceSetup s)
{
    auto e = dm.setAudioDeviceSetup (s, true);
    if (e.isEmpty() && dm.getCurrentAudioDevice() == nullptr) e = "no device";
    return e;
}

// Some drivers start at a very long buffer, 1024 samples or more, which is felt
// as a delay on every press. Take a shorter one if it will have it.
void AudioPage::quicken()
{
    auto* d = dm.getCurrentAudioDevice();
    if (d == nullptr || d->getCurrentBufferSizeSamples() <= 512) return;
    const auto before = dm.getAudioDeviceSetup();
    int best = 0;
    for (int b : d->getAvailableBufferSizes()) if (b >= 192 && b <= 512 && (best == 0 || std::abs (b - 256) < std::abs (best - 256))) best = b;
    if (best == 0) return;
    auto s = before;
    s.bufferSize = best;
    if (apply (s).isNotEmpty()) apply (before);
}

void AudioPage::done (const juce::String& error, const juce::String& name)
{
    if (error.isEmpty() && dm.getCurrentAudioDevice() != nullptr)
    {
        problem = {};
        goodSetup = dm.getAudioDeviceSetup();
        goodType = dm.getCurrentAudioDeviceType();
    }
    else problem = explain (error == "no device" ? juce::String() : error, name.isNotEmpty() ? name : dm.getAudioDeviceSetup().outputDeviceName, dm.getCurrentAudioDeviceType());
    if (save) save();
    rebuild();
}

juce::String AudioPage::chooseType (const juce::String& t)
{
    if (t.isEmpty() || t == dm.getCurrentAudioDeviceType()) return {};
    dm.setCurrentAudioDeviceType (t, true);
    juce::String e, name;
    if (dm.getCurrentAudioDevice() == nullptr)
    {
        // its usual device would not open: say why
        auto s = dm.getAudioDeviceSetup();
        if (s.outputDeviceName.isEmpty())
            if (auto* o = dm.getCurrentDeviceTypeObject()) s.outputDeviceName = o->getDeviceNames (false)[juce::jmax (0, o->getDefaultDeviceIndex (false))];
        name = s.outputDeviceName;
        e = s.outputDeviceName.isEmpty() ? juce::String ("nothing found") : apply (s);
    }
    else quicken();
    done (e, name);
    return problem;
}

juce::String AudioPage::chooseDevice (const juce::String& name)
{
    auto s = dm.getAudioDeviceSetup();
    s.outputDeviceName = name;
    s.inputDeviceName = {};
    s.useDefaultOutputChannels = true;
    s.bufferSize = 0;                               // whatever this one likes best
    s.sampleRate = 0;
    const auto e = apply (s);
    if (e.isEmpty()) quicken();
    done (e, name);
    return problem;
}

void AudioPage::rebuild()
{
    const juce::ScopedValueSetter<bool> keep (building, true);
    for (auto* b : { &type, &device, &rate, &size }) b->clear (juce::dontSendNotification);
    typeNames.clear();
    for (auto* t : dm.getAvailableDeviceTypes()) { typeNames.add (t->getTypeName()); type.addItem (typeTitle (t->getTypeName()), typeNames.size()); }
    const auto kind = dm.getCurrentAudioDeviceType();
    type.setSelectedId (typeNames.indexOf (kind) + 1, juce::dontSendNotification);

    if (auto* t = dm.getCurrentDeviceTypeObject())
    {
        const auto names = t->getDeviceNames (false);
        for (int i = 0; i < names.size(); ++i) device.addItem (names[i], i + 1);
        device.setTextWhenNothingSelected (names.isEmpty() ? "None found" : "Choose an output");
        device.setSelectedId (names.indexOf (dm.getAudioDeviceSetup().outputDeviceName) + 1, juce::dontSendNotification);
    }

    outs.clear(); midi.clear();
    hint = {};
    auto* d = dm.getCurrentAudioDevice();
    for (juce::Component* c : std::initializer_list<juce::Component*> { &rate, &size, &testBtn }) c->setEnabled (d != nullptr);
    panelBtn.setVisible (d != nullptr && d->hasControlPanel());
    status = "Nothing is open, so nothing will be heard.";
    if (d != nullptr)
    {
        const double sr = d->getCurrentSampleRate();
        const int bs = d->getCurrentBufferSizeSamples();
        for (double r : d->getAvailableSampleRates())
            rate.addItem ((std::fmod (r, 1000.0) == 0.0 ? juce::String (juce::roundToInt (r / 1000.0)) : juce::String (r / 1000.0, 1)) + " kHz", juce::roundToInt (r));
        rate.setSelectedId (juce::roundToInt (sr), juce::dontSendNotification);
        auto sizes = d->getAvailableBufferSizes();
        sizes.addIfNotAlreadyThere (bs);
        sizes.sort();
        for (int b : sizes) if (b > 0) size.addItem (juce::String (b) + " samples, " + juce::String (1000.0 * b / juce::jmax (1.0, sr), 1) + " ms", b);
        size.setSelectedId (bs, juce::dontSendNotification);
        const double late = 1000.0 * (bs + d->getOutputLatencyInSamples()) / juce::jmax (1.0, sr);
        status = "Open. A press is heard about " + juce::String (late, 1) + " ms later.";
        if (d->getName().containsIgnoreCase ("ASIO4ALL"))
            hint = "ASIO4ALL takes the sound card for itself, so other programs go quiet. Driver settings chooses which output it uses. If you hear crackles, choose a larger buffer.";
        else if (kind != "ASIO" && late > 15.0)
            hint = "For a quicker response choose ASIO, or Windows Audio, low latency.";

        const auto channels = d->getOutputChannelNames();
        const auto active = d->getActiveOutputChannels();
        if (channels.size() > 2)
            for (int c = 0; c + 1 < juce::jmin (channels.size(), 16); c += 2)
            {
                auto* b = outs.add (new juce::ToggleButton (juce::String (c + 1) + " + " + juce::String (c + 2)));
                b->setToggleState (active[c], juce::dontSendNotification);
                b->onClick = [this, c]
                {
                    auto* now = dm.getCurrentAudioDevice();
                    if (now == nullptr) return;
                    auto on = now->getActiveOutputChannels();
                    on.setRange (c, 2, ! on[c]);
                    // later: this replaces the button that was clicked
                    juce::Component::SafePointer<AudioPage> safe (this);
                    juce::MessageManager::callAsync ([safe, on]
                    {
                        if (safe == nullptr) return;
                        if (on.isZero()) { safe->rebuild(); return; }           // one pair has to stay
                        auto s = safe->dm.getAudioDeviceSetup();
                        s.useDefaultOutputChannels = false;
                        s.outputChannels = on;
                        safe->done (safe->apply (s));
                    });
                };
                addAndMakeVisible (b);
            }
    }

    inputs = juce::MidiInput::getAvailableDevices();
    auto listed = inputs;
    std::stable_sort (listed.begin(), listed.end(), [this] (auto& a, auto& b) { return listensTo (proc, a) && ! listensTo (proc, b); });
    for (auto& i : listed)
    {
        const bool wanted = listensTo (proc, i), open = dm.isMidiInputDeviceEnabled (i.identifier);
        auto* b = midi.add (new juce::ToggleButton (i.name + (wanted && ! open ? " (another program is using it)" : "")));
        b->setToggleState (wanted, juce::dontSendNotification);
        b->onClick = [this, b, id = i.identifier]
        {
            const bool on = b->getToggleState();
            proc.midiOn.removeString (id); proc.midiOff.removeString (id);
            (on ? proc.midiOn : proc.midiOff).add (id);
            dm.setMidiInputDeviceEnabled (id, b->getToggleState());
        };
        addAndMakeVisible (b);
    }
    resized();
    repaint();
}

void AudioPage::timerCallback()
{
    const int m = proc.lastMidi.load();
    juce::String now = "Press something on your controller to see it arrive.";
    if (m != 0)
    {
        const int a = (m >> 16) & 0xff, b = (m >> 8) & 0xff;
        now = "Last received: " + ((a & 0xf0) == 0xb0 ? "CC " + juce::String (b) + " at " + juce::String (m & 0xff)
                                                      : "note " + juce::MidiMessage::getMidiNoteName (b, true, true, 4))
                + ", channel " + juce::String ((a & 0x0f) + 1);
    }
    if (now != heard) { heard = now; repaint (heardArea); }
    if (juce::MidiInput::getAvailableDevices() != inputs) rebuild();
}

void AudioPage::resized()
{
    words.clear();
    auto r = juce::Rectangle<int> (0, 0, getWidth(), 4000);
    const int lw = juce::jlimit (84, 110, getWidth() / 5), h = 32;
    auto note = [&] (const juce::String& t, int kind)
    {
        if (t.isEmpty()) return;
        const int lines = juce::jmax (1, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (13.5f), t) / (float) juce::jmax (60, r.getWidth() - lw - 40)));
        words.push_back ({ t, r.removeFromTop (lines * 18 + 8).withTrimmedLeft (lw), kind });
    };
    auto row = [&] (const juce::String& name, juce::Component& c)
    {
        auto x = r.removeFromTop (h);
        words.push_back ({ name, x.removeFromLeft (lw), 0 });
        c.setBounds (x.withTrimmedRight (6));
        r.removeFromTop (6);
    };
    row ("Driver", type);
    row ("Output", device);
    {
        auto x = r.removeFromTop (h).withTrimmedRight (6);
        words.push_back ({ "Rate, buffer", x.removeFromLeft (lw), 0 });
        rate.setBounds (x.removeFromLeft (x.getWidth() * 2 / 5 - 4));
        x.removeFromLeft (8);
        size.setBounds (x);
        r.removeFromTop (4);
    }
    if (problem.isNotEmpty()) note (problem, 3); else { note (status, 2); note (hint, 2); }
    r.removeFromTop (2);
    {
        auto x = r.removeFromTop (h).withTrimmedLeft (lw);
        for (auto* b : { &testBtn, &panelBtn, &scanBtn })
        {
            if (! b->isVisible()) continue;
            b->textSize = getWidth() < 520 ? 13.0f : 14.0f;
            b->setBounds (x.removeFromLeft (juce::jmin (x.getWidth(), b->idealWidth())));
            x.removeFromLeft (8);
        }
        r.removeFromTop (10);
    }
    if (! outs.isEmpty())
    {
        const int each = 92, across = juce::jmax (1, (r.getWidth() - lw) / each);
        for (int i = 0; i < outs.size(); ++i)
            outs[i]->setBounds (lw + (i % across) * each, r.getY() + (i / across) * 30, each, 28);
        words.push_back ({ "Outputs on", r.withHeight (28).withWidth (lw), 0 });
        r.removeFromTop (((outs.size() + across - 1) / across) * 30 + 8);
    }
    words.push_back ({ "Controllers", r.removeFromTop (26), 1 });
    if (midi.isEmpty()) words.push_back ({ "None found. Plug one in and it appears here.", r.removeFromTop (26), 2 });
    for (auto* b : midi) b->setBounds (r.removeFromTop (30));
    heardArea = r.removeFromTop (26);
    if (getHeight() != r.getY() && getWidth() > 0) setSize (getWidth(), r.getY());
}

void AudioPage::paint (juce::Graphics& g)
{
    for (auto& w : words)
    {
        g.setColour (w.kind == 1 ? col::text : w.kind == 3 ? juce::Colour (0xffffb3bf) : col::dim);
        g.setFont (w.kind == 1 ? font (15.0f, Weight::semibold) : font (w.kind == 0 ? 14.0f : 13.5f));
        g.drawFittedText (w.text, w.area, juce::Justification::centredLeft, 6, 1.0f);
    }
    g.setColour (col::dim);
    g.setFont (font (13.5f));
    if (! midi.isEmpty()) g.drawText (heard, heardArea, juce::Justification::centredLeft, true);
}

//==============================================================================
bool AudioPage::listensTo (const NebulaTideXProcessor& p, const juce::MidiDeviceInfo& i)
{
    if (p.midiOn.contains (i.identifier))  return true;
    if (p.midiOff.contains (i.identifier)) return false;
    for (auto* w : { "loopMIDI", "loopback", "passthrough", "to DAW", "DAW to", "MCU", "HUI", "StudioRack", "SG Device", "virtual", "MIDI Receive" })
        if (i.name.containsIgnoreCase (w)) return false;
    return true;
}

void AudioPage::followMidi (NebulaTideXProcessor& p, juce::AudioDeviceManager& dm, juce::Array<juce::MidiDeviceInfo>& known)
{
    const auto now = juce::MidiInput::getAvailableDevices();
    if (now == known) return;
    for (auto& i : known) if (! now.contains (i)) dm.setMidiInputDeviceEnabled (i.identifier, false);
    for (auto& i : now) if (! known.contains (i)) dm.setMidiInputDeviceEnabled (i.identifier, listensTo (p, i));
    known = now;
}

juce::String AudioGuard::check (juce::AudioDeviceManager& dm)
{
    auto* d = dm.getCurrentAudioDevice();
    if (missed == 0)
    {
        if (d == nullptr || d->isOpen()) return {};          // none at all is somebody's choice, or rescue's business
        wanted = dm.getAudioDeviceSetup();
        wanted.outputDeviceName = d->getName();
        if (d->getTypeName() == "ASIO") wanted.inputDeviceName = wanted.outputDeviceName;
        missed = 1;
        return wanted.outputDeviceName + " stopped. Trying to get it back...";
    }
    if (d != nullptr && d->isOpen()) { missed = 0; return {}; }       // somebody chose another meanwhile

    dm.closeAudioDevice();
    if (dm.setAudioDeviceSetup (wanted, true).isEmpty())
        if (auto* now = dm.getCurrentAudioDevice(); now != nullptr && now->isOpen())
        {
            missed = 0;
            return wanted.outputDeviceName + " is back.";
        }
    if (++missed < 8) return {};
    missed = 0;
    AudioPage::rescue (dm);
    return dm.getCurrentAudioDevice() == nullptr ? wanted.outputDeviceName + " is gone, and no other output would open. Choose one in Settings, Audio."
                                                 : wanted.outputDeviceName + " is gone. Using the usual Windows output. Choose it again in Settings, Audio when it is back.";
}

bool AudioPage::rescue (juce::AudioDeviceManager& dm)
{
    if (dm.getCurrentAudioDevice() != nullptr) return false;
   #if JUCE_WINDOWS
    dm.setCurrentAudioDeviceType ("Windows Audio", false);
   #endif
    if (dm.getCurrentAudioDevice() == nullptr) dm.initialiseWithDefaultDevices (0, 2);
    return true;
}
} // namespace ntxui
