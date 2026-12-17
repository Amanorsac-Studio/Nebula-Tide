#pragma once
#include "PluginProcessor.h"
#include "MidiDrag.h"
#include "PresetStudio.h"
#include "ActivationView.h"
#include "AboutView.h"
#include <juce_opengl/juce_opengl.h>
#include "SetlistPanel.h"
#include "Tour.h"
#include "FirstRun.h"
#include "SleepView.h"
#include "MobileMedia.h"

// Defined in PluginEditor.cpp; declared here so components written inline in
// this header can use the theme colours too.
namespace colours
{
    extern const juce::Colour bgDeep, foam, textDim;
    extern juce::Colour bgMid, sea, seaBright;
}

//==============================================================================
// HD rendering helpers: true Gaussian bloom (cached sprite, cheap to draw) and
// per-platform premium fonts (no bundled files needed).
namespace ui
{
    // soft light bloom centred at c with the given radius, colour and strength
    void drawBloom (juce::Graphics& g, juce::Point<float> c, float radius,
                    juce::Colour colour, float intensity = 1.0f);

    juce::Font titleFont (float size);      // wide-tracked display face
    juce::Font labelFont (float size);      // small caps labels
    juce::Font bodyFont  (float size);
}

//==============================================================================
// "Falling through space": stars fly past the viewer with z-depth projection,
// plus slow aurora arcs. Energy from the audio level speeds up the fall.
class NebulaBackground : public juce::Component, private juce::Timer
{
public:
    explicit NebulaBackground (NebulaTideProcessor& p) : processor (p)
    {
        setInterceptsMouseClicks (false, false);
        for (auto& s : stars)
            respawn (s, true);
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override;

private:
    struct Star { float x, y, z, size, warmth; };   // x,y in [-1,1] around centre, z depth

    void respawn (Star& s, bool anywhere)
    {
        s.x = rnd.nextFloat() * 2.0f - 1.0f;
        s.y = rnd.nextFloat() * 2.0f - 1.0f;
        s.z = anywhere ? (0.15f + rnd.nextFloat() * 0.85f) : 1.0f;
        s.size = 0.6f + rnd.nextFloat() * 1.6f;
        s.warmth = rnd.nextFloat();            // colour temperature + twinkle phase
    }

    void timerCallback() override
    {
        const float level = processor.outputLevel.load();
        smoothedLevel += (level - smoothedLevel) * 0.08f;
        const float speed = 0.0035f + juce::jlimit (0.0f, 1.0f, smoothedLevel * 1.8f) * 0.012f;

        for (auto& s : stars)
        {
            s.z -= speed * (0.5f + s.size * 0.4f);
            if (s.z <= 0.03f)
                respawn (s, false);
        }
        phase += 0.016f;
        repaint();
    }

    NebulaTideProcessor& processor;
    std::array<Star, 170> stars;
    juce::Random rnd;
    float phase = 0.0f;
    float smoothedLevel = 0.0f;
};

//==============================================================================
class NebulaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NebulaLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle,
                           juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

//==============================================================================
class PadButton : public juce::TextButton
{
public:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    bool isActivePad = false;
    float glowPhase = 0.0f;
    juce::Colour tint { 0xff4fe3ff };   // authored per-preset in Nebula Forge
    // A second preset blended under this one shows as its colour creeping in
    // from one corner and its name under the pad's own.
    bool hasBlend = false;
    juce::Colour blendTint { 0xffa88cff };
    juce::String blendName;
};

//==============================================================================
// The 12 keys as floating planets on a gentle orbit. Available keys for the
// current pad glow sea-blue; the selected key burns bright; missing keys dim.
class KeyPlanets : public juce::Component, private juce::Timer
{
public:
    explicit KeyPlanets (NebulaTideProcessor& p) : processor (p)
    {
        for (int i = 0; i < 12; ++i)
        {
            wobblePhase[i] = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
            hue[i] = rnd.nextFloat();
        }
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hovered = -1; }

private:
    void timerCallback() override { phase += 0.016f; repaint(); }
    juce::Point<float> planetCentre (int i) const;

    NebulaTideProcessor& processor;
    juce::Random rnd;
    float phase = 0.0f;
    float wobblePhase[12] {};
    float hue[12] {};
    int hovered = -1;
};

//==============================================================================
// Buttons with no background or outline at all — just their text/symbol.
class BareLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool, bool) override {}
};

//==============================================================================
// A glowing star that triggers FX (cat 0) or textures (cat 1). Click = play /
// stop, arrows cycle sounds, ∞ toggles loop. Independent of the preset.
class StarPlayer : public juce::Component, private juce::Timer
{
public:
    StarPlayer (NebulaTideProcessor& p, int category, juce::Colour starColour)
        : processor (p), cat (category), colour (starColour)
    {
        for (auto* b : { &prev, &next, &loopBtn })
            b->setLookAndFeel (&bareLnf);
        addAndMakeVisible (prev);
        addAndMakeVisible (next);
        addAndMakeVisible (loopBtn);
        prev.setButtonText ("<");
        next.setButtonText (">");
        loopBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x88\x9e"));   // ∞ = loop
        prev.onClick = [this] { cycle (-1); };
        next.onClick = [this] { cycle (1); };
        loopBtn.onClick = [this]
        {
            processor.setAuxLoop (cat, ! processor.getAuxLoop (cat));
        };
        startTimerHz (60);
    }

    ~StarPlayer() override
    {
        for (auto* b : { &prev, &next, &loopBtn })
            b->setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    float dragStartVolume = 0.5f;
    bool  dragging = false;
    void cycle (int dir)
    {
        const int n = processor.getAuxSounds (cat).size();
        if (n == 0) return;
        const int next = (processor.getAuxIndex (cat) + dir + n) % n;
        if (processor.isAuxPlaying (cat))
            processor.triggerAux (cat, next);      // hot-swap to the new sound
        else
            processor.setAuxIndex (cat, next);
        repaint();
    }

    NebulaTideProcessor& processor;
    int cat;
    juce::Colour colour;
    BareLookAndFeel bareLnf;
    juce::TextButton prev, next, loopBtn;
    juce::Rectangle<float> starArea;
    float phase = 0.0f;
};

//==============================================================================
// Kontakt-style keyboard strip: C1..C7, key zones tinted (FX gold, KEYS preset
// colour, TEXTURES ice), held notes lit, zone labels above. Clickable.
class ZoneKeyboard : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit ZoneKeyboard (NebulaTideProcessor& p) : processor (p) { startTimerHz (60); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    int firstNote = 24, lastNote = 96;   // C1..C7
    juce::String getTooltip() override
    {
        const int n = noteAt (getMouseXYRelative().toFloat());
        return n >= 0 ? processor.noteLabel (n) : juce::String();
    }
   #if NEBULA_X
    // every note there is, when there is room to hit them
    void resized() override { const bool all = getWidth() > 1000; firstNote = all ? 0 : 24; lastNote = all ? 127 : 96; }
   #endif

private:
    void timerCallback() override { repaint(); }
    int noteAt (juce::Point<float>) const;
    juce::Rectangle<float> whiteKeyRect (int note) const;
    juce::Rectangle<float> blackKeyRect (int note) const;
    static bool isBlack (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    int whiteIndex (int n) const;     // count of white keys from firstNote

    NebulaTideProcessor& processor;
    int mouseNote = -1;
};

//==============================================================================
// Right-click any mapped control → "MIDI Learn" context menu.
class MidiLearnListener : public juce::MouseListener
{
public:
    MidiLearnListener (NebulaTideProcessor& p, std::function<juce::Array<int>()> actionsFn)
        : processor (p), getActions (std::move (actionsFn)) {}

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        juce::PopupMenu m;
        for (const int action : getActions())
        {
            if (action < 0 || action >= NebulaTideProcessor::numMidiActions) continue;
            m.addItem ("MIDI Learn: " + juce::String (NebulaTideProcessor::midiActionName (action)),
                       [this, action] { processor.startLearn (action); });
            const auto bound = processor.bindingText (action);
            if (bound != "-")
                m.addItem ("Clear " + juce::String (NebulaTideProcessor::midiActionName (action))
                             + " (" + bound + ")",
                           [this, action] { processor.clearBinding (action); });
        }
        m.showMenuAsync ({});
    }

private:
    NebulaTideProcessor& processor;
    std::function<juce::Array<int>()> getActions;
};

//==============================================================================
// Shown when no sound library is found. On Android it installs the library
// that ships inside the APK (first launch, with progress). Elsewhere it simply
// explains that the install is incomplete — nothing is ever downloaded.
class LibraryDownloader : public juce::Component, private juce::Timer
{
public:
    LibraryDownloader (NebulaTideProcessor& p, std::function<void()> onReady);
    ~LibraryDownloader() override;
    void paint (juce::Graphics&) override;
    void resized() override {}

private:
    void timerCallback() override { repaint(); }

    NebulaTideProcessor& processor;
    std::function<void()> onReady;
    std::atomic<double> fraction { 0.0 };
    std::atomic<int> state { 0 };    // 2 installing, 3 message only
    juce::String messageText, diagnosticText;
    juce::ThreadPool pool { 1 };
};

//==============================================================================
// Settings overlay: control map reference + MIDI learn per action.
class SettingsPanel : public juce::Component, private juce::Timer
{
public:
    explicit SettingsPanel (NebulaTideProcessor& p) : processor (p)
    {
        for (int i = 0; i < NebulaTideProcessor::numMidiActions; ++i)
        {
            auto* row = rows.add (new Row());
            row->name.setText (NebulaTideProcessor::midiActionName (i), juce::dontSendNotification);
            row->learn.setButtonText ("LEARN");
            row->clear.setButtonText ("X");
            row->learn.onClick = [this, i]
            {
                if (processor.learningAction() == i) processor.cancelLearn();
                else processor.startLearn (i);
            };
            row->clear.onClick = [this, i] { processor.clearBinding (i); };
            rowsHolder.addAndMakeVisible (row->name);
            rowsHolder.addAndMakeVisible (row->bind);
            rowsHolder.addAndMakeVisible (row->learn);
            rowsHolder.addAndMakeVisible (row->clear);
        }
        viewport.setViewedComponent (&rowsHolder, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
        devicesBtn.setButtonText ("AUDIO / MIDI DEVICES...");
        addAndMakeVisible (devicesBtn);
        gateBtn.setClickingTogglesState (true);
        gateBtn.setToggleState (processor.noteGate.load(), juce::dontSendNotification);
        gateBtn.onClick = [this] { processor.noteGate.store (gateBtn.getToggleState()); };
        addAndMakeVisible (gateBtn);

        // For players whose keyboard is also playing its own sounds: stop the
        // notes reaching the zones, and pick which channel is listened to.
        ignoreNotesBtn.setClickingTogglesState (true);
        ignoreNotesBtn.setToggleState (processor.ignoreNotes.load(), juce::dontSendNotification);
        ignoreNotesBtn.onClick = [this]
        {
            processor.ignoreNotes.store (ignoreNotesBtn.getToggleState());
        };
        addAndMakeVisible (ignoreNotesBtn);

        // NIGHT page
        headphoneStopBtn.setClickingTogglesState (true);
        processor.stopOnHeadphonePull.store (firstrun::get ("stopOnHeadphonePull"));
        headphoneStopBtn.setToggleState (processor.stopOnHeadphonePull.load(), juce::dontSendNotification);
        headphoneStopBtn.onClick = [this]
        {
            processor.stopOnHeadphonePull.store (headphoneStopBtn.getToggleState());
            firstrun::set ("stopOnHeadphonePull", headphoneStopBtn.getToggleState());
        };
        addAndMakeVisible (headphoneStopBtn);

        bedtimeLabel.setText ("REMIND AT", juce::dontSendNotification);
        bedtimeLabel.setFont (ui::labelFont (9.5f));
        bedtimeLabel.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (bedtimeLabel);
        for (int mins = 20 * 60; mins <= 24 * 60; mins += 30)
            bedtimeBox.addItem (reminders::clockText (mins % (24 * 60)), mins + 1);
        {
            const int saved = firstrun::getInt ("bedtimeMinutes", -1);
            bedtimeBox.setSelectedId ((saved >= 0 ? saved : 22 * 60) + 1, juce::dontSendNotification);
            bedtimeBtn.setToggleState (saved >= 0, juce::dontSendNotification);
        }
        bedtimeBtn.setClickingTogglesState (true);
        bedtimeBtn.onClick = [this] { armBedtime(); };
        bedtimeBox.onChange = [this] { if (bedtimeBtn.getToggleState()) armBedtime(); };
        addAndMakeVisible (bedtimeBtn);
        addAndMakeVisible (bedtimeBox);

        nightNote.setText (
           #if NEBULA_X
            "Sleep mode is in the menu at the top right: timer, wake-up, night volume and a breathing guide.",
           #elif JUCE_IOS || JUCE_ANDROID
            "SLEEP in the top bar opens the night screen: timer, wake-up, night volume, breathing guide. "
            "The lock screen and earbuds can play and stop the pad.",
           #else
            "SLEEP in the top bar opens the night screen: timer, wake-up, night volume, breathing guide. "
            "Reminders and lock-screen controls are on the phone apps.",
           #endif
            juce::dontSendNotification);
        nightNote.setFont (ui::bodyFont (11.0f));
        nightNote.setColour (juce::Label::textColourId, colours::textDim);
        nightNote.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (nightNote);

        channelLabel.setText ("MIDI CHANNEL", juce::dontSendNotification);
        channelLabel.setFont (juce::Font (juce::FontOptions (10.0f)).withExtraKerningFactor (0.3f));
        addAndMakeVisible (channelLabel);
        channelBox.addItem ("All channels", 1);
        for (int c = 1; c <= 16; ++c)
            channelBox.addItem ("Channel " + juce::String (c), c + 1);
        channelBox.setSelectedId (processor.listenChannel.load() + 1, juce::dontSendNotification);
        channelBox.onChange = [this]
        {
            processor.listenChannel.store (juce::jmax (0, channelBox.getSelectedId() - 1));
        };
        addAndMakeVisible (channelBox);

        // One channel per zone, for a keyboard split three ways. "Same as
        // above" follows the channel chosen for everything else.
        auto zoneChannel = [this] (juce::Label& l, const juce::String& text, juce::ComboBox& box, std::atomic<int>& target)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (juce::Font (juce::FontOptions (10.0f)).withExtraKerningFactor (0.3f));
            addAndMakeVisible (l);
            box.addItem ("Same as above", 1);
            for (int c = 1; c <= 16; ++c) box.addItem ("Channel " + juce::String (c), c + 1);
            box.setSelectedId (target.load() + 1, juce::dontSendNotification);
            box.onChange = [&box, &target] { target.store (juce::jmax (0, box.getSelectedId() - 1)); };
            addAndMakeVisible (box);
        };
        zoneChannel (keysChLabel, "KEYS C3-B4",     keysChBox, processor.keysChannel);
       #if NEBULA_X
        zoneChannel (fxChLabel,   "Transitions", fxChBox, processor.fxChannel);
       #else
        zoneChannel (fxChLabel,   "FX C2-B2",       fxChBox,   processor.fxChannel);
       #endif
       #if NEBULA_X
        keysChLabel.setText ("Pads and keys", juce::dontSendNotification);
        zoneChannel (texChLabel,  "Textures",       texChBox,  processor.texChannel);
       #else
        zoneChannel (texChLabel,  "TEXTURES C5-B5", texChBox,  processor.texChannel);
       #endif

        blendLabel.setText ("LOOP BLEND", juce::dontSendNotification);
        blendLabel.setFont (juce::Font (juce::FontOptions (10.0f)).withExtraKerningFactor (0.3f));
        addAndMakeVisible (blendLabel);
        blendSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        blendSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        blendSlider.setRange (0.1, 6.0, 0.1);
        blendSlider.setTextValueSuffix (" s");
        blendSlider.setValue (gLoopBlendSeconds.load(), juce::dontSendNotification);
        blendSlider.onValueChange = [this] { gLoopBlendSeconds.store ((float) blendSlider.getValue()); };
        addAndMakeVisible (blendSlider);

        // ── v2 shimmer shaping ──
        auto smallCaps = [this] (juce::Label& l, const juce::String& text)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (juce::Font (juce::FontOptions (10.0f)).withExtraKerningFactor (0.3f));
            addAndMakeVisible (l);
        };
        smallCaps (shimHeading, "SHIMMER");
        smallCaps (bloomLabel,  "BLOOM");
        smallCaps (toneLabel,   "TONE");
        smallCaps (sizeLabel,   "SIZE");
        smallCaps (pitchLabel,  "PITCH");
        smallCaps (densityLabel,"DENSITY");

        for (auto* s : { &bloomSlider, &toneSlider, &sizeSlider, &densitySlider })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            addAndMakeVisible (*s);
        }
        bloomAtt = std::make_unique<SlAtt> (processor.apvts, "shimbloom", bloomSlider);
        toneAtt  = std::make_unique<SlAtt> (processor.apvts, "shimtone",  toneSlider);
        sizeAtt  = std::make_unique<SlAtt> (processor.apvts, "shimsize",  sizeSlider);
        densityAtt = std::make_unique<SlAtt> (processor.apvts, "shimdensity", densitySlider);

        pitchBox.addItemList ({ "Octave", "Fifth", "Octave + Fifth", "High", "Sub + Octave" }, 1);
        addAndMakeVisible (pitchBox);
        pitchAtt = std::make_unique<CbAtt> (processor.apvts, "shimpitch", pitchBox);
        addAndMakeVisible (manualBtn);

        manualAtt = std::make_unique<BtAtt> (processor.apvts, "shimmanual", manualBtn);


       #if NEBULA_REQUIRE_LICENSE && ! NEBULA_X      // X has a panel of its own, in the menu
        // Only where a licence exists. The App Store build is sold through the
        // store and has no key, so this section would read "Not activated" to
        // every buyer and to the reviewer.
        smallCaps (licenseHeading, "LICENSE");
        licenseStatus.setFont (ui::bodyFont (10.5f));
        licenseStatus.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (licenseStatus);
        deactivateBtn.onClick = [this]
        {
            deactivateBtn.setEnabled (false);
            processor.license.deactivateThisDevice ([this] (amanorsacstudio::LicenseResult r)
            {
                deactivateBtn.setEnabled (true);
                licenseStatus.setText (r.ok ? "Deactivated. Restart to enter a key."
                                            : r.message, juce::dontSendNotification);
            });
        };
        addAndMakeVisible (deactivateBtn);
       #endif

        smallCaps (soundsHeading, "SOUND LIBRARY");
        soundsPath.setFont (ui::bodyFont (10.5f));
        soundsPath.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (soundsPath);
        locateBtn.onClick = [this] { chooseLibraryFolder(); };
        resetLocationBtn.onClick = [this]
        {
            NebulaTideProcessor::setUserChosenLibraryDir ({});
            processor.reloadLibrary();
            refreshLibraryPath();
        };
        addAndMakeVisible (locateBtn);
        addAndMakeVisible (resetLocationBtn);
        refreshLibraryPath();

        // FX and texture levels. They were only reachable by MIDI before, which
        // is no use to someone balancing a texture against the pad by ear.
        smallCaps (fxVolLabel,  "FX LEVEL");
        smallCaps (texVolLabel, "TEXTURE LEVEL");
        for (auto* s : { &fxVolSlider, &texVolSlider })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setRange (0.0, 1.0, 0.01);
            s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            s->setNumDecimalPlacesToDisplay (0);
            s->textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
            s->valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 100.0; };
            addAndMakeVisible (*s);
        }
        fxVolSlider.setValue (processor.getAuxVolume (0), juce::dontSendNotification);
        texVolSlider.setValue (processor.getAuxVolume (1), juce::dontSendNotification);
        fxVolSlider.onValueChange  = [this] { processor.setAuxVolume (0, (float) fxVolSlider.getValue()); };
        texVolSlider.onValueChange = [this] { processor.setAuxVolume (1, (float) texVolSlider.getValue()); };

        aboutBtn.onClick = [this] { aboutView.setVisible (true); aboutView.toFront (true); };
        addAndMakeVisible (aboutBtn);
        addChildComponent (aboutView);

        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);

        helpText.setMultiLine (true);
        helpText.setReadOnly (true);
        helpText.setCaretVisible (false);
        helpText.setScrollbarsShown (true);
        helpText.setFont (ui::bodyFont (12.5f));
        helpText.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        helpText.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        helpText.setText (
           #if NEBULA_X
            "Transitions\n"
            "Tap to fire, tap again to stop. Start on Beat or Bar makes a tap wait for the loop. Keys 1 to 0 fire the first ten. "
            "A tile's menu can keep it looping.\n"
            "Import brings in your own sounds, or drop files on the page. Arrange lets you drag them into any order; the number keys and MIDI follow it.\n\n"
            "Loops and tempo\n"
            "Every loop plays at its own tempo. Turn Tempo lock on and they all follow one tempo, or your DAW's. "
            "Choosing another loop while one plays brings it in on the next bar.\n\n"
            "Pads\n"
            "Tap a pad, then a key. A pad's menu adds it to favourites or blends it with the one playing.\n\n"
            "Setlist\n"
            "Set up a song, then choose Add what is playing. Tap a song to bring everything back. "
            "Footswitches on CC 80 and CC 81 go to the next song and back.\n\n"
            "Mixer\n"
            "Each sound has its own level and output. Outputs 3 to 10 need an interface that has them, switched on under Audio.\n\n"
            "Audio and ASIO\n"
            "Under Audio, choose ASIO and then your interface's driver, or ASIO4ALL if it has none. Smaller buffers respond quicker; "
            "if you hear crackles, go one size up. ASIO4ALL needs the sound card to itself.\n\n"
            "Window\n"
            "The menu at the top right has window sizes, a size for everything on screen, and full screen (F11). "
            "Stage look darkens the glass; Reduce effects keeps the light still and saves power.\n\n"
            "Sleep mode\n"
            "Open it from the menu at the top right. The timer fades out over the last two minutes, and night volume is kept apart from the day's.\n\n"
            "MIDI notes\n"
            "Every sound plays from its own note, on any channel. Open a card's menu, or rest the mouse on the on-screen keyboard, to see which. "
            "Keys are C3 to B4, transitions start at C2, textures at C5, loops at C-1 and pads at C8. "
            "Middle C is C4 here; Studio One calls it C3, so subtract one there.\n\n"
            "To your DAW\n"
            "Take a card by the six dots in its corner and drag it to a track. The two-clips button at the top right has the rest: "
            "MIDI or audio, how many bars, everything playing now, and what you just played. "
            "MIDI goes on the track with Nebula Tide X on it; audio goes on any track. If a DAW won't take the drop, "
            "a card's menu makes the file instead.\n\n"
            "MIDI learn\n"
            "Right-click a button or a fader and choose MIDI learn, then press or move the control you want. The full list is under MIDI. "
            "Every controller you plug in is used unless you switch it off under Audio.\n",
           #else
            "SETLISTS\n"
            "1.  SETLIST, then + NEW SET. Name the set.\n"
            "2.  + ADD SONG for each song. On the main screen, choose the preset, blend and key, then CAPTURE CURRENT.\n"
            "3.  UP and DOWN set the order.\n"
            "4.  START SET. The window becomes the live screen.\n"
            "5.  NEXT and BACK step the set. A footswitch on CC 80 (next) and CC 81 (back) does the same.\n"
            "6.  END SET stops the pad and closes the live screen.\n"
            "\n"
            "BLENDING TWO PRESETS\n"
            "1.  + BLEND under the pad, then choose a second preset.\n"
            "2.  The slider sets how much of it is heard. The x beside it removes it.\n"
            "3.  A key the second preset does not have plays the first preset alone (marked A).\n"
            "\n"
            "SLEEP MODE\n"
            "1.  SLEEP in the top bar opens the night screen. Tap anywhere for the controls.\n"
            "2.  TIMER: 15 minutes to 2 hours. The last two minutes fade out, then the pad stops.\n"
            "3.  WAKE: a time in the morning when the pad fades back in.\n"
            "4.  Night volume is separate from the day volume. BREATHE shows a 4-7-8 breathing guide.\n"
            "5.  The timer keeps counting with the screen locked or during a call.\n"
            "6.  NIGHT in Settings: stop on headphone pull, and a bedtime reminder.\n"
            "\n"
            "MIDI LEARN\n"
            "1.  Right-click any control, or use LEARN in MIDI / INPUT.\n"
            "2.  Move the knob or press the key on the controller.\n"
            "3.  A controller drives one thing at a time; learning it again moves it.\n"
            "\n"
            "ZONES\n"
            "FX  C2-B2      KEYS  C3-B4      TEXTURES  C5-B5\n"
            "Each zone can listen on its own MIDI channel.\n",
           #endif
            false);
        addAndMakeVisible (helpText);
        tourBtn.onClick = [this] { setVisible (false); if (onShowTour) onShowTour(); };
        addAndMakeVisible (tourBtn);

       #if NEBULA_X
        softBtn.setToggleState (! processor.quickStops.load(), juce::dontSendNotification);
        softBtn.setClickingTogglesState (true);
        softBtn.onClick = [this] { processor.quickStops.store (! softBtn.getToggleState()); };
        addAndMakeVisible (softBtn);
       #endif
        setPage (0);
        startTimerHz (10);
    }

    // ── Pages ────────────────────────────────────────────────────────
    // Everything used to be one long column, which meant hunting past the
    // shimmer controls to reach the sound library. Four pages, chosen down the
    // left, each holding only what belongs together.
   #if NEBULA_X
    enum { pageSystem = 0, pageMidi, pageSound, pageLibrary, pageNight, pageHelp, numPages };
   #else
    enum { pageMidi = 0, pageSound, pageLibrary, pageSystem, pageNight, pageHelp, numPages };
   #endif
    std::function<void()> onShowTour;   // set by the editor

    void setPage (int p)
    {
        page = juce::jlimit (0, (int) numPages - 1, p);

        const bool midi = (page == pageMidi), snd = (page == pageSound),
                   lib  = (page == pageLibrary), sys = (page == pageSystem);

        // Spelled with a fixed parameter type: a braced list of mixed component
        // kinds cannot be deduced, only converted.
        auto show = [] (bool visible, std::initializer_list<juce::Component*> cs)
        {
            for (auto* c : cs) c->setVisible (visible);
        };

        show (midi, { &gateBtn, &ignoreNotesBtn, &channelLabel, &channelBox, &viewport,
                      &keysChLabel, &keysChBox, &fxChLabel, &fxChBox, &texChLabel, &texChBox });

        show (snd, { &blendLabel, &blendSlider, &shimHeading,
                     &bloomLabel, &bloomSlider, &toneLabel, &toneSlider,
                     &sizeLabel, &sizeSlider, &densityLabel, &densitySlider,
                     &pitchLabel, &pitchBox, &manualBtn,
                     &fxVolLabel, &fxVolSlider, &texVolLabel, &texVolSlider });

        show (lib, { &soundsHeading, &soundsPath, &locateBtn, &resetLocationBtn });

        show (sys, { &licenseHeading, &licenseStatus, &deactivateBtn, &aboutBtn });
        show (page == pageHelp, { &helpText, &tourBtn });
       #if NEBULA_X
        show (snd, { &softBtn });
        aboutBtn.setVisible (false);                                       // in the menu at the top right
        tourBtn.setVisible (false);                                        // the tour is of Nebula Tide 2's screen
        for (juce::Component* c : std::initializer_list<juce::Component*> { &fxVolLabel, &fxVolSlider, &texVolLabel, &texVolSlider })
            c->setVisible (false);                                         // the mixer has these
       #endif
        show (page == pageNight, { &headphoneStopBtn, &bedtimeBtn, &bedtimeLabel, &bedtimeBox, &nightNote });
       #if ! NEBULA_REQUIRE_LICENSE || NEBULA_X
        licenseHeading.setVisible (false);
        licenseStatus.setVisible (false);
        deactivateBtn.setVisible (false);
       #endif
        devicesBtn.setVisible (sys && standaloneDevices);
        deviceView.setVisible (sys && deviceSelector != nullptr);

        resized();
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < numPages; ++i)
            if (navBounds[i].contains (e.getPosition()))
            {
                setPage (i);
                return;
            }
    }

    juce::TextButton devicesBtn;   // wired by the editor (standalone only)
    juce::TextButton closeBtn { juce::String::fromUTF8 ("\xc3\x97") };

    // HELP: the steps, in the same words the tour uses.
    juce::TextEditor helpText;
    juce::TextButton tourBtn { "SHOW TOUR" };

    // NIGHT: what happens around sleep mode.
    juce::ToggleButton headphoneStopBtn { "Headphones removed: stop the pad" };
    juce::ToggleButton bedtimeBtn { "Bedtime reminder" };
    juce::Label bedtimeLabel, nightNote;
    juce::ComboBox bedtimeBox;
    void armBedtime()
    {
        const bool on = bedtimeBtn.getToggleState();
        const int mins = bedtimeBox.getSelectedId() > 0 ? bedtimeBox.getSelectedId() - 1 : 22 * 60;
        firstrun::setInt ("bedtimeMinutes", on ? mins : -1);
        if (on) reminders::schedule ("bedtime", "Bedtime", "Open Nebula Tide and set the sleep timer.", reminders::secondsUntil (mins));
        else    reminders::cancel ("bedtime");
    }
    // Buyers move machines; without this they have to email support to free
    // a seat (standard R10).
    juce::Label licenseHeading, licenseStatus;
    juce::TextButton deactivateBtn { "DEACTIVATE DEVICE" };

    // Where the sounds are. Shown always, not just when something is broken,
    // so people can move the library to another drive on purpose rather than
    // only discovering the setting exists after an install has gone wrong.
    juce::Label soundsHeading, soundsPath;
    juce::TextButton locateBtn { "CHOOSE FOLDER..." }, resetLocationBtn { "USE DEFAULT" };
    std::unique_ptr<juce::FileChooser> folderChooser;

    // Version, credits and the legal links. Overlays the settings panel rather
    // than opening a window, so it behaves the same inside a plugin host, where
    // a second top-level window is at the mercy of the host.
    juce::TextButton aboutBtn { "ABOUT" };
    AboutView aboutView;
    void chooseLibraryFolder();
    void refreshLibraryPath();
   #if NEBULA_X
    juce::ToggleButton gateBtn { "Sounds last as long as their note (off: a note starts a sound and it stays)" };
   #else
    juce::ToggleButton gateBtn { "Note gate: release fades the pad" };
   #endif
    juce::ToggleButton ignoreNotesBtn { "Ignore incoming notes" };
    juce::Label    channelLabel;   // which MIDI channel Nebula Tide answers on
    juce::ComboBox channelBox;
    juce::Label    keysChLabel, fxChLabel, texChLabel;   // one channel per zone
    juce::ComboBox keysChBox, fxChBox, texChBox;

    juce::Label blendLabel;        // loop crossfade length (pads, FX, textures)
    juce::Slider blendSlider;

    // v2 — the shimmer's shaping controls; the amount itself lives on the main
    // panel, since that is the one you reach for while playing.
    juce::Label shimHeading, bloomLabel, toneLabel, sizeLabel, pitchLabel, densityLabel;
    juce::Slider bloomSlider, toneSlider, sizeSlider, densitySlider;
    juce::ComboBox pitchBox;
    // MANUAL frees the four destinations from the macro curve, the way turning
    // an assign off on a Montage hands the parameter back to you.
    juce::ToggleButton manualBtn { "Manual shimmer controls" };
    using SlAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CbAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SlAtt> bloomAtt, toneAtt, sizeAtt, densityAtt;
    std::unique_ptr<CbAtt> pitchAtt;
    using BtAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<BtAtt> manualAtt;

    // Levels for the two aux voices, and MIDI-learnable like everything else
    // (right-click, or the mapping list under MIDI / INPUT).
    juce::Label  fxVolLabel, texVolLabel;
    juce::Slider fxVolSlider, texVolSlider;

    // The editor hides this in a plugin; remembered so page changes do not
    // bring it back where the host owns the devices.
    bool standaloneDevices = true;

    // Audio and MIDI device choice, inside the app rather than in the stock
    // pop-up window it used to open. Standalone only: in a plugin the host
    // owns the devices and there is nothing to choose.
    void setDeviceManager (juce::AudioDeviceManager& dm)
    {
        auto stock = std::make_unique<juce::AudioDeviceSelectorComponent> (
            dm, 0, 0,          // no audio input: this is an instrument
            1, 2,              // mono or stereo out
            true,              // MIDI inputs, with their enable switches
            false,             // no MIDI output
            true,              // outputs as stereo pairs
            false);            // advanced options always shown
        stock->setItemHeight (24);
        setDevicePage (std::move (stock));
    }
    void setDevicePage (std::unique_ptr<juce::Component> c)
    {
        deviceSelector = std::move (c);
        deviceView.setViewedComponent (deviceSelector.get(), false);
        deviceView.setScrollBarsShown (true, false);
        deviceView.setScrollBarThickness (8);
        addChildComponent (deviceView);
        devicesBtn.setVisible (false);   // the pop-up has nothing left to offer
        standaloneDevices = false;
        setPage (page);
    }
    std::unique_ptr<juce::Component> deviceSelector;
    juce::Viewport deviceView;
   #if NEBULA_X
    juce::ToggleButton softBtn { "Fade pads in and out slowly when starting and stopping" };
    juce::String heard;
   #endif

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { if (! isVisible()) processor.cancelLearn(); }

private:
    void timerCallback() override;

    struct Row { juce::Label name, bind; juce::TextButton learn, clear; };
    NebulaTideProcessor& processor;
    juce::OwnedArray<Row> rows;
    juce::Viewport viewport;
    juce::Component rowsHolder;

    int page = 0;
    juce::Rectangle<int> navBounds[numPages], cardBounds, footerBounds;   // filled in resized()
};

//==============================================================================
// Drag this onto a DAW track and you get a MIDI clip that plays the instrument
// back exactly as it stands — current key, plus whichever FX and texture are
// running. Stylus RMX works the same way, and for the same reason: once the
// part is in the timeline you can edit it like any other MIDI.
class MidiDragHandle : public juce::Component
{
public:
    explicit MidiDragHandle (NebulaTideProcessor& p) : processor (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Drag to a DAW track to create a MIDI clip");
    }

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override { armed = true; repaint(); }
    void mouseUp (const juce::MouseEvent&) override   { armed = false; repaint(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 6) return;
        dragging = true;

        mididrag::Clip clip;
        clip.key = processor.getCurrentKey();
        clip.bpm = processor.hostBpm.load();
        clip.auxChannel = NebulaTideProcessor::auxMidiChannel;
        if (processor.isAuxPlaying (0))
            clip.fxNote = NebulaTideProcessor::fxZoneLo + processor.getAuxIndex (0);
        if (processor.isAuxPlaying (1))
            clip.texNote = NebulaTideProcessor::texZoneLo + processor.getAuxIndex (1);

        const auto& presets = processor.getPresets();
        const int pad = processor.getCurrentPadIndex();
        if (pad >= 0 && pad < presets.size())
            clip.name = presets.getReference (pad).name;

        mididrag::startDrag (this, clip);
        dragging = false;
        armed = false;
        repaint();
    }

    void setTooltip (const juce::String& t) { tip = t; }
    juce::String getTooltip() const { return tip; }

    // Shows the preset name, so it reads as the thing itself rather than as a
    // button labelled with a file format. Nothing announces it — you find it.
    void setLabel (const juce::String& t) { if (t != label) { label = t; repaint(); } }

private:
    NebulaTideProcessor& processor;
    juce::String tip, label;
    bool armed = false, dragging = false;
};

//==============================================================================
class NebulaTideEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NebulaTideEditor (NebulaTideProcessor&);
    ~NebulaTideEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // Nebula Tide X shows this screen inside its own window. A GPU surface on
    // a nested screen can swallow mouse clicks, so X turns it off there.
    // Nebula Tide 2's own window never calls this.
    void stopGpuRendering()
    {
       #if JUCE_WINDOWS || JUCE_MAC || JUCE_LINUX
        openGL.detach();
       #endif
    }

private:
    void timerCallback() override;
    void rebuildPads();
    void updatePadStates();
    void updateReverbButtons();
    void browse (int dir);          // move the single-preset view left/right

    int viewIndex = 0;              // which preset the UI is showing

    NebulaTideProcessor& processor;
    NebulaLookAndFeel lnf;
    NebulaBackground background { processor };
    KeyPlanets keyPlanets { processor };
    StarPlayer fxStar  { processor, 0, juce::Colour (0xffffd27b) };   // warm gold star
    StarPlayer texStar { processor, 1, juce::Colour (0xffff5a6e) };   // coral-red star

    juce::Label title, presetLabel, statusLabel;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    juce::TextButton updateBtn { "UPDATE AVAILABLE" };   // hidden unless one exists
    juce::String updatePageUrl;
    juce::ThreadPool updatePool { 1 };
    void checkForUpdate();

    // The part of the screen controls may occupy. On phones and iPads that
    // excludes the Dynamic Island, notch and home indicator; the background
    // still draws edge to edge. On desktop it is simply the whole editor.
    juce::Rectangle<int> contentBounds() const;
    juce::BorderSize<int> appliedSafeArea;   // last insets laid out for

    juce::TextButton settingsBtn { "SETTINGS" };
    juce::TextButton studioBtn { "STUDIO" };   // the preset dashboard
    SettingsPanel settingsPanel { processor };

    // Sleep mode: the header button opens the night screen and shows the
    // time left while a timer runs.
    juce::TextButton sleepBtn { "SLEEP" };
    std::unique_ptr<SleepView> sleepView;
    void showSleep (bool);
    bool audioReleased = false;   // phones: device closed after the timer ends

    // First launch: the tour, and a dot on SETLIST until it has been opened.
    std::unique_ptr<TourOverlay> tour;
    void startTour();
    bool tourChecked = false;
    bool setlistSeen = true;

    // ── 2.1 ──
    // Setlists, and the live screen a set turns the window into.
    juce::TextButton setlistBtn { "SETLIST" };
    std::unique_ptr<SetlistPanel> setlistPanel;
    std::unique_ptr<LiveView> liveView;
    juce::Label setChip;                        // "Sunday 9 AM  2 / 6  Next: ..." under the preset name
    void liveStateChanged();
    // A second preset under the pad: one small button to add it, a short
    // slider and a clear once it is there.
    juce::TextButton blendBtn { "+ BLEND" }, blendClearBtn { juce::String::fromUTF8 ("\xc3\x97") };
    juce::Slider blendSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> blendAtt;
    void chooseBlendPreset();
    // A click anywhere outside an open panel closes it.
    void mouseDown (const juce::MouseEvent&) override;
    std::unique_ptr<PresetStudio> studio;
    // Covers the whole window until a proof has verified. Removed, not hidden,
    // the instant isLicensed() turns true.
    std::unique_ptr<ActivationView> activation;
    void showMainViewIfLicensed();
    std::unique_ptr<LibraryDownloader> downloader;   // only while the library is missing
    juce::OwnedArray<PadButton> pads;

    juce::Slider volumeKnob, panKnob, fadeSlider;
    juce::Slider rMixSlider, rSizeSlider, rDampSlider, shimSlider;
    juce::Label volumeLabel, panLabel, fadeLabel;
    juce::Label rMixLabel, rSizeLabel, rDampLabel, shimLabel, reverbTitle;
    juce::TextButton roomBtn { "ROOM" }, plateBtn { "PLATE" }, hallBtn { "HALL" };

    // v2
    MidiDragHandle midiDrag { processor };     // drag a MIDI clip to the timeline

    using Attachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<Attachment> volumeAtt, panAtt, fadeAtt, rMixAtt, rSizeAtt, rDampAtt, shimAtt;

    juce::OwnedArray<MidiLearnListener> learnListeners;

#if JUCE_WINDOWS || JUCE_MAC || JUCE_LINUX
    juce::OpenGLContext openGL;   // GPU-accelerated rendering on desktop
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaTideEditor)
};
