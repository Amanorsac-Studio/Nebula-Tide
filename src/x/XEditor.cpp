/*
  ==============================================================================
    Nebula Tide X - the window. See XEditor.h.
  ==============================================================================
*/
#include "XEditor.h"
#include "XAudio.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

using namespace ntxui;

namespace
{
    constexpr const char* audioPatterns = "*.wav;*.aif;*.aiff;*.ogg;*.mp3;*.flac";
    constexpr const char* audioExtensions = "wav;aif;aiff;ogg;mp3;flac";

    bool isMobile()
    {
       #if JUCE_IOS || JUCE_ANDROID
        return true;
       #else
        return false;
       #endif
    }

    // A question with one answer: a name, or yes.
    struct Question : public juce::Component
    {
        Question (const juce::String& detailText, const juce::String& value, const juce::String& action, bool typed, bool danger)
            : detail (detailText), go (action, danger ? Btn::Look::danger : Btn::Look::accent), withText (typed)
        {
            if (typed)
            {
                input.setFont (font (17.0f));
                input.setIndents (12, 0);
                input.setJustification (juce::Justification::centredLeft);
                input.setText (value, false);
                input.setInputRestrictions (60);
                input.setSelectAllWhenFocused (true);
                input.onTextChange = [this] { go.setEnabled (input.getText().trim().isNotEmpty()); };
                input.onReturnKey = [this] { go.triggerClick(); };
                input.onEscapeKey = [this] { cancel.triggerClick(); };
                go.setEnabled (value.isNotEmpty());
                addAndMakeVisible (input);
            }
            addAndMakeVisible (go);
            addAndMakeVisible (cancel);
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::dim);
            g.setFont (font (15.0f));
            if (! withText) g.drawFittedText (detail, getLocalBounds().withTrimmedBottom (54), juce::Justification::topLeft, 4, 1.0f);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            auto foot = r.removeFromBottom (40);
            go.setBounds (foot.removeFromRight (juce::jmax (110, go.idealWidth())));
            foot.removeFromRight (8);
            cancel.setBounds (foot.removeFromRight (90));
            input.setBounds (r.removeFromTop (44));
        }
        juce::String detail;
        juce::TextEditor input;
        Btn go, cancel { "Cancel", Btn::Look::onTile };
        bool withText;
    };
}

//==============================================================================
namespace ntxui
{
Sheet::Sheet (const juce::String& t, std::unique_ptr<juce::Component> c, int width, int height, bool own, std::function<juce::Image()> copy)
    : content (std::move (c)), title (t), w (width), h (height), ownCard (own), takeCopy (std::move (copy))
{
    addAndMakeVisible (*content);
    if (! ownCard)
    {
        addAndMakeVisible (closeBtn);
        closeBtn.setTooltip ("Close (Esc)");
        closeBtn.onClick = [this] { if (onClose) onClose(); };
    }
}

void Sheet::resized()
{
    card = getLocalBounds().withSizeKeepingCentre (juce::jmin (w, getWidth() - 20), juce::jmin (h, getHeight() - 16));
    remake();
    if (ownCard) { content->setBounds (card); return; }
    auto r = card.reduced (getHeight() < 540 ? 16 : 24, getHeight() < 540 ? 10 : 20);
    auto top = r.removeFromTop (30);
    closeBtn.setBounds (top.removeFromRight (34).withSizeKeepingCentre (34, 34).translated (6, 0));
    r.removeFromTop (getHeight() < 540 ? 6 : 14);
    content->setBounds (r);
}

void Sheet::remake()
{
    lens.setShape (card.getWidth(), card.getHeight(), 26.0f);
    if (! style().calm && takeCopy) lens.update (takeCopy(), {}, card.getPosition(), style().stage ? 0.88f : 0.72f);
    repaint();
}

void Sheet::growFrom (juce::Point<int> p)
{
    if (style().calm) return;
    origin = p;
    grow.set (0.0f);
    growing();
    grow.to (1.0f);
}

juce::AffineTransform Sheet::shape() const
{
    const float s = 0.80f + 0.20f * grow.get();
    return juce::AffineTransform::scale (s, s, (float) origin.x, (float) origin.y);
}

void Sheet::growing()
{
    const auto t = grow.moving() || grow.get() < 1.0f ? shape() : juce::AffineTransform();
    const float a = juce::jlimit (0.0f, 1.0f, grow.get() * 1.6f);
    for (auto* c : { content.get(), static_cast<juce::Component*> (&closeBtn) }) { c->setTransform (t); c->setAlpha (a); }
    repaint();
}

void Sheet::paint (juce::Graphics& g)
{
    const float a = juce::jlimit (0.0f, 1.0f, grow.get() * 1.6f);
    g.fillAll (juce::Colour (0xff050408).withAlpha (0.50f * a));
    juce::Graphics::ScopedSaveState keep (g);
    if (grow.get() != 1.0f) { g.addTransform (shape()); g.setOpacity (a); }
    if (a < 1.0f) g.beginTransparencyLayer (a);
    lens.paint (g, card.toFloat());
    if (a < 1.0f) g.endTransparencyLayer();
    if (ownCard) return;
    g.setColour (col::text.withAlpha (a));
    g.setFont (font (20.0f, Weight::semibold));
    g.drawText (title, card.reduced (getHeight() < 540 ? 16 : 24, getHeight() < 540 ? 10 : 20).removeFromTop (30).withTrimmedRight (40),
                juce::Justification::centredLeft, true);
}

void Sheet::mouseUp (const juce::MouseEvent& e)
{
    if (! card.contains (e.getPosition()) && ! card.contains (e.getMouseDownPosition()) && onClose) onClose();
}

//==============================================================================
SongForm::SongForm (NebulaTideXProcessor& p, xset::Song s, bool isNew)
    : proc (p), song (std::move (s)), save (isNew ? "Add song" : "Save", Btn::Look::accent)
{
    title.setFont (font (17.0f));
    title.setIndents (12, 0);
    title.setJustification (juce::Justification::centredLeft);
    title.setInputRestrictions (80);
    title.setText (song.title, false);
    title.setSelectAllWhenFocused (true);
    title.setTextToShowWhenEmpty ("Song title", col::dim);
    title.onTextChange = [this] { save.setEnabled (title.getText().trim().isNotEmpty()); };
    title.onReturnKey = [this] { save.triggerClick(); };
    title.onEscapeKey = [this] { if (onCancel) onCancel(); };
    save.setEnabled (song.title.isNotEmpty());

    // A song may name something that is not here any more. It stays chosen
    // and says so, rather than quietly becoming "none".
    auto fill = [] (juce::ComboBox& b, const juce::StringArray& names, const juce::String& none, const juce::String& chosen, auto label)
    {
        b.addItem (none, 1);
        for (int i = 0; i < names.size(); ++i) b.addItem (label (i), i + 2);
        b.setSelectedId (chosen.isEmpty() ? 1 : names.indexOf (chosen, true) + 2, juce::dontSendNotification);
    };
    for (auto& x : p.getPresets()) padNames.add (x.name);
    const int havePads = padNames.size();
    for (auto& n : { song.pad, song.blendPad }) if (n.isNotEmpty()) padNames.addIfNotAlreadyThere (n, true);
    auto padLabel = [&] (int i) { return NebulaTideProcessor::cleanPresetName (padNames[i]) + (i >= havePads ? " (missing)" : ""); };
    fill (pad, padNames, "No pad", song.pad, padLabel);
    fill (blendPad, padNames, "No second pad", song.blendPad, padLabel);
    for (auto& x : p.getLoops()) loopNames.add (x.name);
    const int haveLoops = loopNames.size();
    if (song.loop.isNotEmpty()) loopNames.addIfNotAlreadyThere (song.loop, true);
    fill (loop, loopNames, "No loop", song.loop, [&] (int i) { return loopNames[i] + (i >= haveLoops ? juce::String (" (missing)") : "   " + bpmText (p.getLoops()[i].bpm)); });
    for (auto& x : p.getAuxSounds (1)) textureNames.add (x.name);
    const int haveTextures = textureNames.size();
    if (song.texture.isNotEmpty()) textureNames.addIfNotAlreadyThere (song.texture, true);
    fill (texture, textureNames, "No texture", song.texture, [&] (int i) { return tidyName (textureNames[i]) + (i >= haveTextures ? " (missing)" : ""); });
    for (int k = 0; k < 12; ++k) key.addItem (keynames::display[k], k + 1);
    key.setSelectedId (song.key + 1, juce::dontSendNotification);

    tempo.segmented = true;
    tempo.back = juce::Colours::black.withAlpha (0.30f);
    tempo.setChips ({ { "Loop's own" }, { "Set" }, { "Set and lock" } });
    tempo.selected = song.bpm <= 0.0 ? 0 : (song.tempoLock ? 2 : 1);
    tempo.onChoose = [this] (int i)
    {
        if (i > 0 && bpm.getText().getDoubleValue() < 20.0)
        {
            const int l = loop.getSelectedId() - 2;
            bpm.setText (bpmText (juce::isPositiveAndBelow (l, proc.getLoops().size()) ? proc.getLoops()[l].bpm : proc.getTempo()), false);
        }
        update();
    };
    bpm.setFont (font (16.0f));
    bpm.setIndents (4, 0);
    bpm.setJustification (juce::Justification::centred);
    bpm.setInputRestrictions (5, "0123456789.");
    if (song.bpm > 0.0) bpm.setText (bpmText (song.bpm), false);
    starts.setToggleState (song.loopPlays, juce::dontSendNotification);

    for (auto* b : { &pad, &loop }) b->onChange = [this] { update(); };
    save.onClick = [this] { if (onSave) onSave (read()); };
    cancel.onClick = [this] { if (onCancel) onCancel(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &pad, &key, &blendPad, &loop, &tempo, &bpm, &starts, &texture, &save, &cancel })
        addAndMakeVisible (*c);
    update();
}

void SongForm::update()
{
    const bool hasPad = pad.getSelectedId() > 1, hasLoop = loop.getSelectedId() > 1;
    key.setEnabled (hasPad);
    blendPad.setEnabled (hasPad);
    tempo.setEnabled (hasLoop);
    tempo.setAlpha (hasLoop ? 1.0f : 0.4f);
    starts.setEnabled (hasLoop);
    bpm.setVisible (hasLoop && tempo.selected > 0);
}

xset::Song SongForm::read() const
{
    auto s = song;                                    // keeps the blend amount
    s.title = title.getText().trim();
    auto name = [] (const juce::StringArray& names, const juce::ComboBox& b) { return names[b.getSelectedId() - 2]; };
    s.pad = name (padNames, pad);
    s.blendPad = s.pad.isEmpty() || name (padNames, blendPad) == s.pad ? juce::String() : name (padNames, blendPad);
    s.key = juce::jlimit (0, 11, key.getSelectedId() - 1);
    s.loop = name (loopNames, loop);
    s.loopPlays = starts.getToggleState();
    const double v = bpm.getText().getDoubleValue();
    s.bpm = s.loop.isEmpty() || tempo.selected == 0 || v < 20.0 ? 0.0 : juce::jlimit (40.0, 240.0, v);
    s.tempoLock = s.bpm > 0.0 && tempo.selected == 2;
    s.texture = name (textureNames, texture);
    return s;
}

void SongForm::resized()
{
    auto r = getLocalBounds();
    const int foot = 40, n = 6;
    auto f = r.removeFromBottom (foot);
    save.setBounds (f.removeFromRight (juce::jmax (110, save.idealWidth())));
    f.removeFromRight (8);
    cancel.setBounds (f.removeFromRight (90));
    rows.clear();
    // Two columns when there is no height for one.
    const bool two = r.getHeight() < n * 44 && r.getWidth() > 520;
    const int each = two ? (n + 1) / 2 : n, h = juce::jlimit (30, 40, r.getHeight() / each - 10), step = juce::jmin (h + 14, r.getHeight() / each);
    const int cw = two ? (r.getWidth() - 20) / 2 : r.getWidth();
    auto row = [&] (int i, const juce::String& name)
    {
        auto c = juce::Rectangle<int> (r.getX() + (two && i >= each ? cw + 20 : 0), r.getY() + (two ? i % each : i) * step, cw, h);
        rows.push_back ({ name, c.removeFromLeft (two ? 68 : 92) });
        return c;
    };
    if (two != (tempo.getChips()[0].text == "Own"))
        tempo.setChips (two ? std::initializer_list<Chips::Chip> { { "Own" }, { "Set" }, { "Lock" } } : std::initializer_list<Chips::Chip> { { "Loop's own" }, { "Set" }, { "Set and lock" } });
    title.setBounds (row (0, "Title"));
    auto c = row (1, "Pad");
    key.setBounds (c.removeFromRight (84)); c.removeFromRight (8);
    pad.setBounds (c);
    blendPad.setBounds (row (2, two ? "Blend" : "Blend with"));
    loop.setBounds (row (3, "Loop"));
    c = row (4, "Tempo");
    tempo.setBounds (c.removeFromLeft (juce::jmin (c.getWidth() - (two ? 52 : 78), tempo.idealWidth())));
    c.removeFromLeft (two ? 4 : 8);
    bpm.setBounds (c.removeFromLeft (two ? 48 : 70));
    texture.setBounds (row (5, "Texture"));
    starts.setBounds (getLocalBounds().removeFromBottom (foot).withTrimmedRight (save.getWidth() + 110));
}

void SongForm::paint (juce::Graphics& g)
{
    g.setColour (col::dim);
    g.setFont (font (14.5f));
    for (auto& r : rows) g.drawFittedText (r.name, r.area, juce::Justification::centredLeft, 1, 0.8f);
}
} // namespace ntxui

//==============================================================================
NebulaTideXEditor::NebulaTideXEditor (NebulaTideXProcessor& p)
    : AudioProcessorEditor (p), proc (p), keyStrip (p, *this), dock (p, *this), keyboard (p)
{
    setLookAndFeel (&lnf);
    if (juce::JUCEApplicationBase::isStandaloneApp())
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);       // the window frame and file dialogs too
    setWantsKeyboardFocus (true);
    setOpaque (true);

    style().load (NebulaTideProcessor::userContentDir().getChildFile ("X Look.txt"));
    lnf.takeCopy = [this] { return softWindow (true, 3); };

    nav.segmented = true;
    nav.back = juce::Colours::transparentBlack;
    nav.pad = 31.0f;
    nav.setChips ({ { "Transitions" }, { "Loops" }, { "Pads" }, { "Textures" }, { "Setlist" }, { "Mixer" } });
    nav.onChoose = [this] (int i) { showPage (i); };
    for (auto* b : { &keysBtn, &gearBtn, &moreBtn, &dawBtn }) { b->iconSize = 19.0f; }
    dawBtn.setTooltip ("To your DAW: drag out what you play, as MIDI or audio");
    dawBtn.onClick = [this] { openDaw(); };
    out.say = [this] (const juce::String& s, bool bad) { say (s, bad); };
    keysBtn.setTooltip ("On-screen keyboard");
    gearBtn.setTooltip ("Settings");
    moreBtn.setTooltip ("Window size, look, pad studio, sleep mode, about");
    keysBtn.onClick = [this] { keyboard.setVisible (! keyboard.isVisible()); keysBtn.set (keyboard.isVisible()); resized(); };
    gearBtn.onClick = [this] { openSettings(); };
    moreBtn.onClick = [this] { moreMenu(); };

    for (int i = 0; i < 4; ++i) pages[i] = std::make_unique<LibraryPage> ((LibraryPage::Kind) i, proc, *this);
    pages[setlist] = std::make_unique<SetlistPage> (proc, *this);
    pages[mixer]   = std::make_unique<MixerPage> (proc, *this);
    for (auto& pg : pages) addChildComponent (*pg);

    // in front of the pages, back to front
    edges.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (edges);
    for (auto* x : { &navPane, &toolsPane, &pianoPane, &keysPane, &dockPane }) addAndMakeVisible (*x);
    addAndMakeVisible (nav);
    for (auto* b : { &keysBtn, &gearBtn, &moreBtn }) addAndMakeVisible (*b);
    addChildComponent (dawBtn);
    dawBtn.setVisible (canDragOut());
    addAndMakeVisible (keyStrip);
    addAndMakeVisible (dock);
    addChildComponent (keyboard);
    keyStrip.onPadName = [this] { showPage (pads); };
    dock.onLoopName    = [this] { showPage (loops); };

    toast.setInterceptsMouseClicks (false, false);
    addChildComponent (toast);

    // On phones the Nebula Tide 2 screen stays alive underneath: it owns the
    // lock-screen controls, and shows the first-run sound install.
    if (isMobile())
    {
        phoneView = std::make_unique<NebulaTideEditor> (proc);
        phoneView->stopGpuRendering();
        phoneView->setResizable (false, false);
        addChildComponent (*phoneView);
        phoneView->setVisible (! proc.hasLibrary());
        auto& x = proc;
        proc.onSetlistStep = [&x] (int d) { x.stepSong (d); };  // the line above took the footswitches
    }

    proc.onContentChanged = [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] { if (safe != nullptr) safe->refreshAll(); };

    if (juce::JUCEApplicationBase::isStandaloneApp())
        // The stock "Options" button: its audio settings are in ours.
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<NebulaTideXEditor> (this)]
        {
            if (safe == nullptr) return;
            if (auto* top = safe->getTopLevelComponent())
            {
                if (auto* w = dynamic_cast<juce::DocumentWindow*> (top))
                    w->setTitleBarButtonsRequired (juce::DocumentWindow::allButtons, false);
                top->addKeyListener (safe.getComponent());
                safe->listeningTo = top;
                top->sendLookAndFeelChange();
                for (int i = 0; i < top->getNumChildComponents(); ++i)
                    if (auto* btn = dynamic_cast<juce::Button*> (top->getChildComponent (i)))
                        if (btn->getButtonText() == "Options") btn->setVisible (false);
                safe->dressWindow();
            }
            if (auto* holder = juce::StandalonePluginHolder::getInstance())
            {
                const auto wanted = holder->deviceManager.getAudioDeviceSetup().outputDeviceName;
                if (AudioPage::rescue (holder->deviceManager))
                    safe->say (holder->deviceManager.getCurrentAudioDevice() == nullptr ? juce::String ("No sound output would open. Choose one in Settings, Audio.")
                                 : (wanted.isEmpty() ? juce::String ("The chosen output") : wanted) + " did not open. Using the usual Windows output instead.", true);
            }
        });

    setResizable (true, ! isMobile());
    if (isMobile()) setResizeLimits (320, 240, 4096, 4096);
    else            setResizeLimits (640, 340, 2560, 1600);
    int w = proc.windowW.load(), h = proc.windowH.load();
    if (w < 640 || h < 340) { w = 1100; h = 680; }
    if (juce::JUCEApplicationBase::isStandaloneApp() && ! isMobile())
    {
        juce::Desktop::getInstance().setGlobalScaleFactor ((float) proc.windowScale.load() * 0.01f);
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            w = juce::jlimit (640, juce::jmax (640, d->userArea.getWidth() - 20), w);
            h = juce::jlimit (340, juce::jmax (340, d->userArea.getHeight() - 50), h);
        }
    }
    setSize (w, h);
    settled = true;
    showPage (transitions);
    trial.setTooltip ("Your license");
    trial.onClick = [this] { openLicence(); };
    addChildComponent (trial);
    followLicence();
    startTimerHz (30);
}

NebulaTideXEditor::~NebulaTideXEditor()
{
    stopTimer();
    if (listeningTo != nullptr) listeningTo->removeKeyListener (this);
    if (juce::JUCEApplicationBase::isStandaloneApp())
        // The device manager lets go of what receives MIDI before it closes the
        // inputs, so a controller still sending would crash the app on its way out.
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            for (auto& i : juce::MidiInput::getAvailableDevices())
                holder->deviceManager.setMidiInputDeviceEnabled (i.identifier, false);
    proc.onContentChanged = nullptr;
    if (sleep != nullptr) sleep->leave();
    sleep.reset();
    sheet.reset();
    keyScreen.reset();
    if (phoneView != nullptr)
    {
        phoneView.reset();
        auto& x = proc;
        proc.onSetlistStep = [&x] (int d) { x.stepSong (d); };
    }
    if (juce::JUCEApplicationBase::isStandaloneApp()) juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

//==============================================================================
void NebulaTideXEditor::showPage (int p)
{
    if (p == page) return;
    page = p;
    nav.selected = p;
    nav.reveal();
    nav.repaint();
    for (int i = 0; i < numPages; ++i) pages[i]->setVisible (i == p);
    resized();
    pages[p]->refresh();
    shine (true);
    if (isShowing()) grabKeyboardFocus();
}

void NebulaTideXEditor::refreshAll()
{
    padCount = proc.getPresets().size();
    if (page >= 0) pages[page]->refresh();
}

void NebulaTideXEditor::resized()
{
    auto area = getLocalBounds();
    const bool was = compact;
    compact = area.getHeight() < 540 || area.getWidth() < 760;
    if (settled && ! isMobile() && ! isFull()) { proc.windowW.store (getWidth()); proc.windowH.store (getHeight()); }
    if (phoneView != nullptr) phoneView->setBounds (area);
    if (sheet != nullptr) sheet->setBounds (area);
    if (sleep != nullptr) sleep->setBounds (area);
    backdrop.setSize (getWidth(), getHeight());
    edges.setBounds (area);
   #if JUCE_IOS || JUCE_ANDROID
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->safeAreaInsets.subtractedFrom (area);
   #endif

    // Everything on glass floats a little way in from the edges.
    const int side = compact ? 10 : 18, barH = compact ? 36 : 48;
    auto header = area.removeFromTop (compact ? 42 : 66).withTrimmedTop (compact ? 6 : 14).withHeight (barH).reduced (side, 0);
    const int b = compact ? 32 : 40;
    edges.logoX = header.getX() + 2; edges.logoHeight = header.getCentreY() * 2; edges.name = getWidth() > 1020 && ! trial.isVisible();
    auto tools = header.removeFromRight (b * (dawBtn.isVisible() ? 4 : 3) + (compact ? (dawBtn.isVisible() ? 10 : 8) : (dawBtn.isVisible() ? 20 : 16)));
    toolsPane.place (tools, (float) barH * 0.5f);
    auto t = tools.reduced (compact ? 2 : 4, 0);
    for (auto* x : { &moreBtn, &gearBtn, &keysBtn, &dawBtn }) { if (! x->isVisible()) continue; x->setBounds (t.removeFromRight (b).withSizeKeepingCentre (b, b)); t.removeFromRight (compact ? 2 : 4); }
    nav.tight = area.getWidth() < 900;
    header.removeFromRight (compact ? 8 : 14);
    header.removeFromLeft (edges.name ? 180 : 40);
    if (trial.isVisible()) trial.setBounds (getWidth() > 1020 ? header.removeFromLeft (trial.idealWidth()).withSizeKeepingCentre (trial.idealWidth(), 32) : juce::Rectangle<int>());
    const int want = nav.idealWidth() + 8;
    auto n = juce::Rectangle<int> (juce::jmin (want, header.getWidth()), barH).withCentre ({ getWidth() / 2, header.getCentreY() });
    n.setX (juce::jmax (header.getX(), juce::jmin (n.getX(), header.getRight() - n.getWidth())));
    navPane.place (n, (float) barH * 0.5f);
    nav.setBounds (n.reduced (4));

    if (compact)
    {
        // one piece of glass for both
        auto both = area.removeFromBottom (98).withTrimmedBottom (6).reduced (side, 0);
        dockPane.place (both, 24.0f);
        keysPane.setVisible (false);
        keyStrip.setBounds (both.removeFromTop (42));
        dock.setBounds (both);
    }
    else
    {
        dock.setBounds (area.removeFromBottom (88).withTrimmedBottom (14).reduced (side, 0));
        dockPane.place (dock.getBounds(), 37.0f);
        area.removeFromBottom (10);
        keyStrip.setBounds (area.removeFromBottom (56).reduced (side, 0));
        keysPane.setVisible (true);
        keysPane.place (keyStrip.getBounds(), 28.0f);
    }
    pianoPane.setVisible (keyboard.isVisible());
    if (keyboard.isVisible())
    {
        area.removeFromBottom (compact ? 5 : 10);
        const auto r = area.removeFromBottom (compact ? 84 : 132).reduced (side, 0);
        pianoPane.place (r, compact ? 14.0f : 20.0f);
        keyboard.setBounds (r.reduced (compact ? 8 : 14, compact ? 5 : 8));
    }
    area.removeFromBottom (compact ? 7 : 12);
    area.removeFromTop (compact ? 5 : 12);
    pageArea = area.reduced (side, 0);
    edges.top = pageArea.getY(); edges.bottom = pageArea.getBottom();
    if (page >= 0)
    {
        auto& pg = *pages[page];
        const bool scrolls = page <= textures;
        pg.clear = scrolls ? pageArea : juce::Rectangle<int>();
        const auto where = scrolls ? getLocalBounds() : pageArea;
        if (pg.getBounds() == where) pg.resized(); else pg.setBounds (where);
    }
    if (was != compact) { keyStrip.resized(); dock.resized(); }

    const int tw = juce::jmin (getWidth() - 40, (int) juce::GlyphArrangement::getStringWidth (font (14.5f), toast.text) + 48);
    toast.setBounds (juce::Rectangle<int> (tw, 40).withCentre ({ getWidth() / 2, pageArea.getBottom() - 26 }));
    shine (true);
    if (keyScreen != nullptr) { keyScreen->setBounds (getLocalBounds()); keyScreen->remake(); }      // after the light
}

void NebulaTideXEditor::paint (juce::Graphics& g) { backdrop.paint (g); }

void NebulaTideXEditor::Edges::paint (juce::Graphics& g)
{
    auto fade = [&g, this] (float amount, float from, float to)
    {
        if (amount <= 0.0f) return;
        juce::ColourGradient dark (col::bg.withAlpha (0.90f * amount), 0, from, col::bg.withAlpha (0.0f), 0, to, false);
        dark.addColour (0.60, col::bg.withAlpha (0.82f * amount));
        g.setGradientFill (dark);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (0, juce::jmin (from, to), (float) getWidth(), juce::jmax (from, to)));
    };
    fade (above, 0.0f, (float) top);
    fade (below, (float) getHeight(), (float) bottom);

    auto h = juce::Rectangle<int> (logoX, 0, 190, logoHeight).toFloat();
    drawLogo (g, h.removeFromLeft (28.0f).withSizeKeepingCentre (28.0f, 18.0f));
    if (! name) return;
    h.removeFromLeft (10.0f);
    g.setColour (col::text);
    g.setFont (font (16.0f, Weight::semibold));
    g.drawText ("Nebula Tide X", h, juce::Justification::centredLeft, false);
}

//==============================================================================
// Only the drawing: nothing here waits for, or holds up, the sound.
void NebulaTideXEditor::shine (bool everything)
{
    if (getWidth() < 8 || page < 0) return;
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, gone = juce::jlimit (0.0, 0.2, now - lastShine);
    lastShine = now;
    const bool calm = style().calm;
    const bool pad = proc.getCurrentPadIndex() >= 0, loop = proc.isLoopPlaying();
    const float ease = everything && ! isShowing() ? 1.0f : (float) (1.0 - std::exp (-gone * 2.4));
    auto follow = [ease] (float& v, float to) { v += (to - v) * ease; };
    follow (padLight, pad && ! calm ? 1.0f : 0.0f);
    follow (loopLight, loop && ! calm ? 1.0f : 0.0f);
    follow (level, loop && ! calm ? juce::jlimit (0.0f, 1.0f, proc.strips[NebulaTideXProcessor::loopStrip].level.load() * 1.6f) : 0.0f);
    follow (keyX, pad ? 0.30f + 0.62f * ((float) proc.getCurrentKey() + 0.5f) / 12.0f : 0.5f);
    if (! calm) tide += gone * (loop ? 1.0 : 0.6);

    const float W = (float) getWidth(), H = (float) getHeight(), big = juce::jmax (W, H * 1.4f), t = (float) tide;
    auto drift = [t] (float speed, float phase) { return std::sin (t * speed + phase); };
    juce::Array<Spot> spots;
    spots.add ({ W * (keyX + 0.05f * drift (0.21f, 0.0f)), H * (0.86f + 0.06f * drift (0.17f, 1.0f)), big * 0.42f, juce::Colour (0xff6c48e8), 0.40f + 0.28f * padLight });
    spots.add ({ W * (0.88f + 0.05f * drift (0.13f, 2.0f)), H * (0.10f + 0.10f * drift (0.19f, 0.5f)), big * 0.46f, juce::Colour (0xff1c68be), 0.46f });
    spots.add ({ W * (0.10f + 0.05f * drift (0.16f, 4.0f)), H * (0.14f + 0.10f * drift (0.12f, 3.0f)), big * 0.40f, juce::Colour (0xff842c96), 0.36f });
    spots.add ({ W * (0.10f + 0.05f * drift (0.23f, 1.6f)), H * (0.94f + 0.05f * drift (0.15f, 2.6f)), big * 0.34f, loop ? dock.playingColour() : juce::Colour (0xffeb682c), 0.18f + (0.26f + 0.34f * level) * loopLight });
    if (! calm) pages[page]->lights (*this, spots);
    backdrop.update (spots);

    const int stamp = page * 1000003 + pages[page]->stamp();
    const auto hidden = pages[page]->under();
    edges.above = hidden.x; edges.below = hidden.y;
    // glass shows the tiles passing beneath it
    auto tilesUnder = [this] (juce::Graphics& g) { if (page <= textures) pages[page]->paintEntireComponent (g, false); };
    for (auto* p : { &navPane, &toolsPane, &pianoPane, &keysPane, &dockPane }) p->update (backdrop.image(), stamp, tilesUnder);
    lastStamp = stamp;
    repaint();
}

void NebulaTideXEditor::drawBehind (juce::Graphics& g, bool withSheet)
{
    backdrop.paint (g);
    juce::Array<juce::Component*> parts { page >= 0 ? pages[page].get() : nullptr, &edges, &navPane, &toolsPane, &pianoPane, &keysPane, &dockPane, &nav,
                                          &keysBtn, &gearBtn, &moreBtn, &dawBtn, &keyStrip, &dock, &keyboard };
    if (withSheet) parts.add (sheet.get());
    for (auto* c : parts)
    {
        if (c == nullptr || ! c->isVisible()) continue;
        juce::Graphics::ScopedSaveState keep (g);
        g.setOrigin (c->getPosition());
        c->paintEntireComponent (g, false);
    }
}

juce::Image NebulaTideXEditor::softWindow (bool withSheet, int blur)
{
    return softCopy (getLocalBounds(), blur, [this, withSheet] (juce::Graphics& g) { drawBehind (g, withSheet); });
}

void NebulaTideXEditor::restyle()
{
    style().save();
    if (style().calm) { padLight = loopLight = level = 0.0f; }
    shine (true);
    if (sheet != nullptr) sheet->remake();
}

void NebulaTideXEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dragOver) return;
    g.setColour (col::bg.withAlpha (0.8f));
    g.fillRect (pageArea.expanded (20, 4));
    g.setColour (col::accent);
    g.drawRoundedRectangle (pageArea.toFloat().reduced (1.0f), 20.0f, 2.0f);
    g.setColour (col::text);
    g.setFont (font (20.0f, Weight::semibold));
    g.drawText (page == transitions ? "Drop to add transitions" : page == textures ? "Drop to add textures" : page == pads ? "Drop to open the pad studio" : "Drop to add loops",
                pageArea, juce::Justification::centred);
}

//==============================================================================
void NebulaTideXEditor::timerCallback()
{
    followLicence();
    // The panels shared with Nebula Tide 2 close by hiding themselves.
    if (sheet != nullptr && (closing || ! sheet->content->isVisible())) closeSheet();
    if (phoneView != nullptr && phoneView->isVisible() && proc.hasLibrary()) { phoneView->setVisible (false); refreshAll(); }
    if (padCount != proc.getPresets().size()) refreshAll();

    // Controllers plugged in while the app is running, and a control being learned.
    if (ticks % 45 == 0 && juce::JUCEApplicationBase::isStandaloneApp())
        if (auto* holder = juce::StandalonePluginHolder::getInstance()) AudioPage::followMidi (proc, holder->deviceManager, midiSeen);
    if (ticks % 20 == 10 && juce::JUCEApplicationBase::isStandaloneApp())
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            if (const auto news = audioGuard.check (holder->deviceManager); news.isNotEmpty()) say (news, ! news.endsWith ("back."));
    if (learning >= 0 && proc.learningAction() != learning)
    {
        if (proc.learningAction() < 0) say (juce::String (NebulaTideXProcessor::midiActionName (learning)) + " is now on " + proc.bindingText (learning) + ".", false);
        learning = -1;
    }
    else if (learning >= 0) toast.left = juce::jmax (toast.left, 30);

    if (toast.left > 0 && --toast.left == 0) juce::Desktop::getInstance().getAnimator().fadeOut (&toast, 200);
    if (sleep != nullptr || keyScreen != nullptr) { ++ticks; return; }                 // nothing else can be seen
    if (page >= 0) pages[page]->tick();
    keyStrip.tick();
    dock.tick();

    // The light drifts slowly, so it needs few steps; scrolling needs them all. Behind a sheet it rests.
    ++ticks;
    if (sheet != nullptr) return;
    if (! isShowing() && ticks % 10 != 0) return;              // minimised
    const bool moved = lastStamp != page * 1000003 + pages[juce::jmax (0, page)]->stamp();
    const bool busy = proc.isLoopPlaying() || padLight > 0.02f;
    if (style().calm ? moved : (moved || ticks % (busy ? 3 : 4) == 0)) shine (false);
}

// Only when nothing inside has the focus; otherwise the key has been offered already.
bool NebulaTideXEditor::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    auto* f = juce::Component::getCurrentlyFocusedComponent();
    return f != nullptr && (f == this || isParentOf (f)) ? false : keyPressed (k);
}

bool NebulaTideXEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey)
    {
        if (learning >= 0)         { learning = -1; proc.cancelLearn(); say ("MIDI learn cancelled.", false); }
        else if (sleep != nullptr) openSleep (false);
        else if (sheet != nullptr) closeSheet();
        else                       proc.stopAll();
        return true;
    }
    if (auto* win = window())
    {
        if (k == juce::KeyPress::F11Key) { setFullScreen (! win->isKioskMode()); return true; }
        if (k.getModifiers().isCommandDown() && ! k.getModifiers().isAltDown())
        {
            const int c = k.getKeyCode(), s = proc.windowScale.load();
            if (c == '=' || c == '+' || c == juce::KeyPress::numberPadAdd)      { scaleTo (s + 10); return true; }
            if (c == '-' || c == juce::KeyPress::numberPadSubtract)             { scaleTo (s - 10); return true; }
            if (c == '0')                                                       { scaleTo (100); return true; }
        }
    }
    if (sheet != nullptr || sleep != nullptr || keyScreen != nullptr) return false;
    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
    if (k == juce::KeyPress::spaceKey) { if (proc.isLoopPlaying()) proc.stopLoop(); else proc.playLoop(); return true; }
    if (k == juce::KeyPress::leftKey)  { keyStrip.step (-1); return true; }
    if (k == juce::KeyPress::rightKey) { keyStrip.step (+1); return true; }
    if (k == juce::KeyPress::upKey)    { proc.nudgeTempo (+1.0); return true; }
    if (k == juce::KeyPress::downKey)  { proc.nudgeTempo (-1.0); return true; }

    const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    static const juce::String keys = "awsedftgyhuj";
    if (const int i = keys.indexOfChar (c); c != 0 && i >= 0) { keyStrip.pressKey (i); return true; }
    if (c >= '0' && c <= '9' && page == transitions)
    {
        static_cast<LibraryPage*> (pages[transitions].get())->press (c == '0' ? 9 : (int) (c - '1'));
        return true;
    }
    return false;
}

//==============================================================================
void NebulaTideXEditor::Toast::paint (juce::Graphics& g)
{
    g.setColour (bad ? juce::Colour (0xff4a1f2b) : col::text);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 20.0f);
    g.setColour (bad ? juce::Colour (0xffffb3bf) : col::ink);
    g.setFont (font (14.5f));
    g.drawFittedText (text, getLocalBounds().reduced (14, 2), juce::Justification::centred, 2, 0.85f);
}

void NebulaTideXEditor::say (const juce::String& t, bool bad)
{
    toast.text = t;
    toast.bad = bad;
    toast.left = juce::jlimit (75, 210, 45 + t.length() * 2);
    juce::Desktop::getInstance().getAnimator().cancelAnimation (&toast, false);
    resized();
    toast.setAlpha (1.0f);
    toast.setVisible (true);
    toast.toFront (false);
    toast.repaint();
}

void NebulaTideXEditor::openSheet (const juce::String& title, std::unique_ptr<juce::Component> c, int w, int h, bool own)
{
    closing = false;
    sheet = std::make_unique<Sheet> (title, std::move (c), w, h, own, [this] { return softWindow (false, 7); });
    sheet->onClose = [this] { closing = true; };               // never deleted from inside its own click
    addAndMakeVisible (*sheet);
    sheet->setBounds (getLocalBounds());
    sheet->toFront (false);
    sheet->growFrom (isMouseOver (true) ? getMouseXYRelative() : getLocalBounds().getCentre());
}

void NebulaTideXEditor::closeSheet()
{
    closing = false;
    if (sheet != nullptr && isShowing() && ! style().calm) juce::Desktop::getInstance().getAnimator().fadeOut (sheet.get(), 140);
    sheet.reset();
    if (page >= 0) pages[page]->refresh();
    if (isShowing()) grabKeyboardFocus();
}

void NebulaTideXEditor::ask (const juce::String& title, const juce::String& value, const juce::String& action, std::function<void (juce::String)> done)
{
    auto q = std::make_unique<Question> (juce::String(), value, action, true, false);
    auto* x = q.get();
    x->cancel.onClick = [this] { closing = true; };
    x->go.onClick = [this, x, done] { closing = true; done (x->input.getText().trim()); };
    openSheet (title, std::move (q), 420, 178, false);
    x->input.grabKeyboardFocus();
}

void NebulaTideXEditor::confirm (const juce::String& title, const juce::String& detail, const juce::String& action, std::function<void()> done)
{
    auto q = std::make_unique<Question> (detail, juce::String(), action, false, true);
    q->cancel.onClick = [this] { closing = true; };
    q->go.onClick = [this, done] { closing = true; done(); };
    openSheet (title, std::move (q), 440, 200, false);
}

void NebulaTideXEditor::editSong (int index)
{
    const auto& set = proc.getSets().getReference (proc.getCurrentSet()).songs;
    const bool isNew = ! juce::isPositiveAndBelow (index, set.size());
    auto form = std::make_unique<SongForm> (proc, isNew ? proc.whatIsPlaying ("Song " + juce::String (set.size() + 1)) : set[index], isNew);
    auto* f = form.get();
    f->onCancel = [this] { closing = true; };
    f->onSave = [this, isNew, index] (xset::Song s)
    {
        closing = true;
        if (isNew) proc.addSong (s); else proc.updateSong (index, s);
    };
    openSheet (isNew ? "Add a song" : "Edit song", std::move (form), compact ? 900 : 540, SongForm::idealHeight, false);
    f->title.grabKeyboardFocus();
}

void NebulaTideXEditor::openStudio()
{
    openSheet ({}, std::make_unique<PresetStudio> (proc, [this] { proc.reloadLibrary(); refreshAll(); }), 1180, 760, true);
}

void NebulaTideXEditor::openSettings()
{
    auto s = std::make_unique<SettingsPanel> (proc);
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            s->setDevicePage (std::make_unique<AudioPage> (proc, holder->deviceManager, [holder] { holder->saveAudioDeviceState(); }));
    }
    else
    {
        s->standaloneDevices = false;
        s->devicesBtn.setVisible (false);
    }
    s->setPage (juce::JUCEApplicationBase::isStandaloneApp() ? (int) SettingsPanel::pageSystem : (int) SettingsPanel::pageMidi);
    openSheet ({}, std::move (s), 860, 640, true);
}

bool NebulaTideXEditor::canDragOut() const { return ! isMobile(); }

void NebulaTideXEditor::openDaw() { openSheet ("To your DAW", ntxui::makeDawView (proc, *this), 620, 450, false); }

static juce::File midiFolder (bool keep)
{
    if (keep) return xline::audioFolder();
    const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Nebula Tide X");
    for (auto& old : f.findChildFiles (juce::File::findFiles, false, "*.mid"))
        if (juce::Time::getCurrentTime() - old.getLastModificationTime() > juce::RelativeTime::days (1)) old.deleteFile();
    return f;
}

static xline::Job midiJob (const xline::Clip& c, bool keep)
{
    return [c, keep]() -> juce::StringArray
    {
        const auto f = xline::writeMidi (c, midiFolder (keep));
        return f != juce::File() ? juce::StringArray (f.getFullPathName()) : juce::StringArray();
    };
}

void NebulaTideXEditor::dragSound (xnotes::Kind k, int index, juce::Component& from, Out how)
{
    if (out.isBusy()) return;
    if (how == Out::audioFile || (how == Out::drag && proc.dragAudio))
    {
        const auto key = juce::String ((int) k) + proc.soundName (k, index);
        auto job = xline::audioOf (proc, k, index);
        if (how == Out::drag) out.begin (from, key, std::move (job), false); else out.save (key, std::move (job));
        return;
    }
    juce::String lost;
    const auto clip = xline::clipOf (proc, k, index, &lost);
    if (clip.notes.empty()) { say ("There is no MIDI note left for this. Drag it as audio instead.", true); return; }
    if (lost.isNotEmpty()) say ("All the notes are taken, so " + lost + " gave up its own.", true);
    if (how == Out::drag) out.begin (from, {}, midiJob (clip, false), true); else out.save ({}, midiJob (clip, true));
}

void NebulaTideXEditor::dragClip (const xline::Clip& clip, const juce::String& key, bool eachPart, juce::Component& from, bool file)
{
    if (out.isBusy()) return;
    if (clip.notes.empty()) { say ("There is nothing to take yet.", false); return; }
    if (! proc.dragAudio)
    {
        if (file) out.save ({}, midiJob (clip, true)); else out.begin (from, {}, midiJob (clip, false), true);
        return;
    }
    auto job = xline::audioOfClip (proc, clip, eachPart);
    if (file) out.save (key, std::move (job)); else out.begin (from, key, std::move (job), false);
}

void NebulaTideXEditor::openAbout() { openSheet ({}, std::make_unique<AboutView>(), 640, 560, true); }

void NebulaTideXEditor::openSleep (bool on)
{
    if (on == (sleep != nullptr)) return;
    if (on)
    {
        sleep = std::make_unique<SleepView> (proc);
        sleep->onExit = [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->openSleep (false); });
        };
        addAndMakeVisible (*sleep);
        sleep->setBounds (getLocalBounds());
        sleep->enter();
        sleep->resized();
        sleep->toFront (true);
    }
    else { sleep->leave(); sleep.reset(); grabKeyboardFocus(); repaint(); }
}

void NebulaTideXEditor::menu (juce::PopupMenu& m, juce::Rectangle<int> where, std::function<void (int)> done)
{
    m.setLookAndFeel (&lnf);
    juce::Component::SafePointer<NebulaTideXEditor> safe (this);
    lnf.menuOpening (this, getLocalArea (nullptr, where));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (where).withMinimumWidth (190).withStandardItemHeight (34).withParentComponent (this),
                     [safe, done] (int r) { if (safe != nullptr && r > 0) done (r); });
}

void NebulaTideXEditor::openLicence()
{
    auto p = std::make_unique<LicencePanel> (proc);
    const juce::Component::SafePointer<NebulaTideXEditor> safe (this);
    p->deactivate.onClick = [safe] { juce::MessageManager::callAsync ([safe] { if (auto* e = safe.getComponent()) e->deactivate(); }); };
    openSheet ("License", std::move (p), 460, LicencePanel::idealHeight + 70, false);
}

void NebulaTideXEditor::deactivate()
{
    confirm ("Deactivate this computer?", "The sound stops and Nebula Tide X asks for a key again. Your sounds, songs and settings stay.", "Deactivate", [this]
    {
        say ("Deactivating...", false);
        const juce::Component::SafePointer<NebulaTideXEditor> safe (this);
        proc.license.deactivateThisDevice ([safe] (amanorsacstudio::LicenseResult r)
        {
            auto* e = safe.getComponent();
            if (e == nullptr) return;
            if (r.ok) e->proc.stopAll();                       // the lock waits for silence
            else      e->say (r.message, true);
        });
    });
}

void NebulaTideXEditor::followLicence()
{
    const bool locked = proc.isLocked();
    if (locked && keyScreen == nullptr)
    {
        juce::PopupMenu::dismissAllActiveMenus();
        if (learning >= 0) { learning = -1; proc.cancelLearn(); }
        if (sleep != nullptr) openSleep (false);
        if (sheet != nullptr) closeSheet();
        proc.stopAll();                                        // nothing waits to burst out when it opens
        toast.left = 0;
        toast.setVisible (false);
        dragOver = false;
        keyScreen = std::make_unique<KeyScreen> (proc, backdrop);
        addAndMakeVisible (*keyScreen);
        keyScreen->setBounds (getLocalBounds());
        keyScreen->focusKey();
    }
    else if (! locked && keyScreen != nullptr)
    {
        keyScreen.reset();
        refreshAll();
        resized();
        if (isShowing()) grabKeyboardFocus();
        say ("Activated. Nebula Tide X is ready.", false);
    }
    if (locked || ! proc.needsKey.load() || ticks % 30 != 0) return;

    const auto left = timeLeft (proc.license);
    if (left != trial.getButtonText() || trial.isVisible() != left.isNotEmpty())
    {
        trial.setButtonText (left);
        trial.setVisible (left.isNotEmpty());
        resized();
        edges.repaint();
    }
    const int days = proc.license.daysOfOfflineAccessRemaining();
    if (! warned && left.isEmpty() && proc.license.isLicensed() && days <= 7)
    {
        warned = true;
        say ("Connect to the internet " + (days < 1 ? juce::String ("today") : "within " + juce::String (days) + (days == 1 ? " day" : " days"))
               + " so Nebula Tide X can renew your license.", true);
    }
}

void NebulaTideXEditor::moreMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Pad studio");
    m.addItem (2, "Sleep mode");
    m.addSeparator();
   #if ! JUCE_IOS
    m.addItem (3, "Get more loops");                          // not allowed on the App Store
   #endif
   #if NEBULA_REQUIRE_LICENSE
    m.addItem (8, "License");
   #endif
    m.addItem (4, "About Nebula Tide X");
    m.addSeparator();
    if (! isMobile()) m.addItem (7, "Window size...");
    m.addItem (5, "Stage look (darker glass)", true, style().stage);
    m.addItem (6, "Reduce effects", true, style().calm);
    menu (m, moreBtn.getScreenBounds(), [this] (int r)
    {
        if (r == 1) openStudio();
        if (r == 2) openSleep (true);
        if (r == 3) juce::URL (NebulaTideXProcessor::storeUrl).launchInDefaultBrowser();
        if (r == 4) openAbout();
        if (r == 8) openLicence();
        if (r == 5) { style().stage = ! style().stage; restyle(); }
        if (r == 6) { style().calm = ! style().calm; restyle(); }
        if (r == 7) sizeMenu();
    });
}

//==============================================================================
void NebulaTideXEditor::learn (juce::Array<int> actions, juce::Component& from)
{
    auto name = [] (int a) { return juce::String (NebulaTideXProcessor::midiActionName (a)); };
    juce::PopupMenu m;
    for (int a : actions) m.addItem (1 + a, "MIDI learn: " + name (a));
    bool first = true;
    for (int a : actions)
        if (proc.bindingText (a) != "-")
        {
            if (first) m.addSeparator();
            first = false;
            m.addItem (1001 + a, "Remove " + proc.bindingText (a) + " from " + name (a));
        }
    auto where = from.getScreenBounds();
    if (where.getWidth() > 400) where = juce::Rectangle<int> (1, 1).withPosition (juce::Desktop::getMousePosition());
    menu (m, where, [this, name] (int r)
    {
        if (r > 1000) { proc.clearBinding (r - 1001); say (name (r - 1001) + " has no MIDI control now.", false); }
        else listen (r - 1);
    });
}

void NebulaTideXEditor::listen (int action)
{
    proc.startLearn (action);
    learning = action;
    say ("Move or press the control for " + juce::String (NebulaTideXProcessor::midiActionName (action)) + ". Esc cancels.", false);
}

//==============================================================================
juce::DocumentWindow* NebulaTideXEditor::window() const
{
    return juce::JUCEApplicationBase::isStandaloneApp() && ! isMobile() ? dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent()) : nullptr;
}

void NebulaTideXEditor::dressWindow()
{
   #if JUCE_WINDOWS
    auto* w = window();
    if (w == nullptr || w->isKioskMode()) return;
    if (! w->isUsingNativeTitleBar())
    {
        // Windows' own frame: edges that are easy to grab, snapping, maximise.
        const int cw = getWidth(), ch = getHeight();
        w->setUsingNativeTitleBar (true);
        sizeTo (cw, ch);
    }
    if (auto* peer = w->getPeer())
    {
        static juce::DynamicLibrary dwm ("dwmapi.dll");
        using Set = long (__stdcall*) (void*, unsigned long, const void*, unsigned long);
        if (auto set = (Set) dwm.getFunction ("DwmSetWindowAttribute"))
        {
            const int dark = 1;
            const unsigned long bar = (unsigned long) (col::bg.getBlue() << 16 | col::bg.getGreen() << 8 | col::bg.getRed());
            set (peer->getNativeHandle(), 20, &dark, sizeof (dark));
            set (peer->getNativeHandle(), 35, &bar, sizeof (bar));             // Windows 11; ignored before
        }
    }
   #endif
}

bool NebulaTideXEditor::isFull() const
{
    auto* w = window();
    return w != nullptr && (w->isKioskMode() || w->isFullScreen());
}

void NebulaTideXEditor::setFullScreen (bool on)
{
    auto* w = window();
    if (w == nullptr || on == w->isKioskMode()) return;
    const int cw = proc.windowW.load(), ch = proc.windowH.load();
    juce::Desktop::getInstance().setKioskModeComponent (on ? w : nullptr, false);
    if (! on) { dressWindow(); sizeTo (cw, ch); }
    grabKeyboardFocus();
}

void NebulaTideXEditor::sizeTo (int cw, int ch)
{
    auto* w = window();
    if (w == nullptr) { setSize (cw, ch); return; }
    if (w->isKioskMode()) { juce::Desktop::getInstance().setKioskModeComponent (nullptr, false); dressWindow(); }
    if (w->isFullScreen()) w->setFullScreen (false);
    const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (w->getScreenBounds());
    if (d == nullptr) { setSize (cw, ch); return; }
    juce::BorderSize<int> frame;
    if (auto* peer = w->getPeer()) frame = peer->getFrameSize();
    const auto room = frame.subtractedFrom (d->userArea);
    const auto own = w->getContentComponentBorder();
    setSize (juce::jmin (cw, room.getWidth() - own.getLeftAndRight()), juce::jmin (ch, room.getHeight() - own.getTopAndBottom()));
    const auto all = w->getBounds().constrainedWithin (room);
    if (all.getPosition() != w->getPosition()) w->setTopLeftPosition (all.getPosition());
}

void NebulaTideXEditor::scaleTo (int percent)
{
    if (window() == nullptr) return;
    percent = juce::jlimit (70, 150, percent);
    proc.windowScale.store (percent);
    const int cw = getWidth(), ch = getHeight();
    juce::Desktop::getInstance().setGlobalScaleFactor ((float) percent * 0.01f);
    if (! isFull()) sizeTo (cw, ch);
    say ("Everything at " + juce::String (percent) + "%. Ctrl and + or - changes it, Ctrl and 0 resets it.", false);
}

void NebulaTideXEditor::sizeMenu()
{
    struct Size { const char* name; int w, h; };
    const std::array<Size, 4> sizes { { { "Small", 900, 560 }, { "Medium", 1100, 680 }, { "Large", 1280, 760 }, { "Extra large", 1600, 940 } } };
    juce::PopupMenu m;
    m.addSectionHeader ("Window");
    for (int i = 0; i < 4; ++i)
        m.addItem (1 + i, juce::String (sizes[(size_t) i].name) + ", " + juce::String (sizes[(size_t) i].w) + " x " + juce::String (sizes[(size_t) i].h), true,
                   ! isFull() && std::abs (getWidth() - sizes[(size_t) i].w) < 4 && std::abs (getHeight() - sizes[(size_t) i].h) < 4);
    if (auto* w = window())
    {
        m.addItem (5, "Full screen (F11)", true, w->isKioskMode());
        m.addSectionHeader ("Size of everything in it");
        for (int s : { 80, 90, 100, 115, 130 }) m.addItem (s, juce::String (s) + "%", true, proc.windowScale.load() == s);
    }
    menu (m, moreBtn.getScreenBounds(), [this, sizes] (int r)
    {
        if (r >= 1 && r <= 4) sizeTo (sizes[(size_t) r - 1].w, sizes[(size_t) r - 1].h);
        if (r == 5) if (auto* w = window()) setFullScreen (! w->isKioskMode());
        if (r >= 80) scaleTo (r);
    });
}

//==============================================================================
void NebulaTideXEditor::addFiles (const juce::Array<juce::File>& files, int kind)
{
    juce::StringArray failed;
    int added = 0;
    for (auto& f : files)
    {
        const auto r = kind == loops ? proc.importLoop (f) : proc.importSound (kind == textures ? 1 : 0, f);
        if (r.failed()) failed.add (f.getFileName() + ": " + r.getErrorMessage()); else ++added;
    }
    if (! failed.isEmpty())
        say (failed.size() == 1 ? failed[0] : juce::String (failed.size()) + " files were not added. " + failed[0], true);
    else if (added > 0)
    {
        const juce::String what = kind == loops ? "loop" : kind == textures ? "texture" : "transition";
        say (added == 1 ? "Added " + files[0].getFileNameWithoutExtension() + "." : "Added " + juce::String (added) + " " + what + "s.", false);
    }
    refreshAll();
}

void NebulaTideXEditor::browseFor (int kind)
{
    chooser = std::make_unique<juce::FileChooser> (kind == loops ? "Import loops" : kind == textures ? "Import textures" : "Import transitions", juce::File(), audioPatterns);
    juce::Component::SafePointer<NebulaTideXEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe, kind] (const juce::FileChooser& fc) { if (safe != nullptr && ! fc.getResults().isEmpty()) safe->addFiles (fc.getResults(), kind); });
}

bool NebulaTideXEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (sheet != nullptr || sleep != nullptr || keyScreen != nullptr || out.isDragging()) return false;      // nor what is on its way out
    for (auto& f : files) if (juce::File (f).hasFileExtension (audioExtensions)) return true;
    return false;
}

void NebulaTideXEditor::filesDropped (const juce::StringArray& paths, int, int)
{
    dragOver = false;
    repaint();
    if (page == pads) { openStudio(); return; }
    juce::Array<juce::File> files;
    for (auto& f : paths) if (juce::File (f).hasFileExtension (audioExtensions)) files.add (juce::File (f));
    if (page == setlist || page == mixer) showPage (loops);
    addFiles (files, page);
}
