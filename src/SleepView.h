#pragma once
#include "PluginProcessor.h"
#include "FirstRun.h"
#include "Reminders.h"

namespace colours { extern const juce::Colour bgDeep, foam, textDim; extern juce::Colour bgMid, sea, seaBright; }
namespace ui
{
    void drawBloom (juce::Graphics&, juce::Point<float>, float, juce::Colour, float intensity);
    juce::Font titleFont (float);
    juce::Font labelFont (float);
    juce::Font bodyFont  (float);
}

//==============================================================================
// ── Sleep mode ────────────────────────────────────────────────────────────
//
// Covers the whole window. A near-black screen, one slow breathing bloom in
// the preset's colour, the time, and the time left. One tap shows a thin row
// of controls for a few seconds: timer, wake-up, night volume, texture,
// breathing guide, play/stop, and the way out. Then it fades again.
//
// Night volume is its own level, kept apart from the day one: opening this
// screen never blasts, and leaving it puts the day level back.
#if NEBULA_X
 #define NEBULA_SLEEP_COLOUR(tide2, x) x
#else
 #define NEBULA_SLEEP_COLOUR(tide2, x) tide2
#endif
class SleepView : public juce::Component, private juce::Timer
{
public:
    explicit SleepView (NebulaTideProcessor& p) : processor (p)
    {
        setInterceptsMouseClicks (true, true);

        for (auto* b : { &timerBtn, &wakeBtn, &texBtn, &breatheBtn, &playBtn, &exitBtn })
        {
            b->setColour (juce::TextButton::textColourOffId, colours::textDim);
            b->setColour (juce::TextButton::textColourOnId, colours::seaBright);
            b->addMouseListener (this, false);   // a press on a control keeps the row up
            addChildComponent (*b);
        }
        volSlider.addMouseListener (this, false);
        texBtn.setClickingTogglesState (true);
        breatheBtn.setClickingTogglesState (true);

        volSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        volSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volSlider.setRange (0.0, 1.0, 0.01);
        volSlider.setTooltip ("Night volume");
        volSlider.onValueChange = [this]
        {
            nightVolume = (float) volSlider.getValue();
            setVolume (nightVolume);
            firstrun::setInt ("nightVolume", juce::roundToInt (nightVolume * 100.0f));
            keepControls();
        };
        addChildComponent (volSlider);

        timerBtn.onClick   = [this] { chooseTimer(); };
        wakeBtn.onClick    = [this] { chooseWake(); };
        texBtn.onClick     = [this] { processor.toggleAux (1); keepControls(); };
        breatheBtn.onClick = [this] { breathing = breatheBtn.getToggleState(); breathT = 0.0; firstrun::set ("breathe", breathing); keepControls(); };
        playBtn.onClick    = [this]
        {
            if (processor.getCurrentPadIndex() >= 0) processor.stopAll();
            else { processor.startLastPad(); processor.startFadeIn (10.0f); }
            keepControls();
        };
        exitBtn.onClick = [this] { if (onExit) onExit(); };
    }

    std::function<void()> onExit;

    // Called by the editor when the screen opens and closes.
    void enter()
    {
        dayVolume   = getVolume();
        nightVolume = (float) firstrun::getInt ("nightVolume", 35) / 100.0f;
        setVolume (nightVolume);
        volSlider.setValue (nightVolume, juce::dontSendNotification);
        breathing = firstrun::get ("breathe");
        breatheBtn.setToggleState (breathing, juce::dontSendNotification);
        breathT = 0.0;
        quoteT  = 0.0f;
        quoteIndex = juce::Random::getSystemRandom().nextInt ((int) lines().size());
        controlsUntil = juce::Time::getMillisecondCounter() + 5000;   // a first glimpse, then they go
        startTimerHz (30);
        resized();
        repaint();
    }

    void leave()
    {
        stopTimer();
        setVolume (dayVolume);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (NEBULA_SLEEP_COLOUR (0xff02070c, 0xff07060a)));

        const auto area = getLocalBounds().toFloat();
        const float base = juce::jmin (area.getWidth(), area.getHeight()) * 0.34f;

        // The bloom: a slow breath on its own, or the guided 4-7-8 when on.
        float scale = 0.8f + 0.12f * std::sin (idleT * juce::MathConstants<float>::twoPi / 10.0f);
        juce::String cue;
        if (breathing)
        {
            const double t = std::fmod (breathT, 19.0);          // 4 in, 7 hold, 8 out
            if (t < 4.0)       { const float p = (float) (t / 4.0);        scale = 0.55f + 0.45f * ease (p); cue = "BREATHE IN"; }
            else if (t < 11.0) { scale = 1.0f;                                                                   cue = "HOLD"; }
            else               { const float p = (float) ((t - 11.0) / 8.0); scale = 1.0f - 0.45f * ease (p);  cue = "BREATHE OUT"; }
        }
        const auto tint = colours::seaBright;

        // ── One centred stack under the bloom, on an 8 px rhythm ──
        // clock / status / cue / quote / source. Every slot is reserved even
        // when empty, so nothing jumps when a line appears or goes away.
        const auto now = juce::Time::getCurrentTime();
        const int   W         = getWidth();
        const float clockSize = juce::jlimit (44.0f, 72.0f, W / 11.0f);
        const int   clockH    = (int) (clockSize * 1.05f);
        const int   lineH     = 16;
        const int   colW      = juce::jmin (W - 2 * juce::jmax (24, W / 8), 560);

        juce::String line;
        const double rem = processor.sleepRemainingMs();
        if (rem > 0.0) line = "SLEEP IN " + countdown (rem);
        else if (processor.getCurrentPadIndex() < 0 && ! controlsShowing()) line = "TAP FOR CONTROLS";
        const double wake = processor.wakeAtMs.load();
        if (wake > 0.0)
            line += (line.isEmpty() ? "" : "      ") + juce::String ("WAKE ")
                  + juce::Time ((juce::int64) wake).formatted ("%H:%M");

        // Measure the quote so the source sits a fixed distance under it.
        juce::TextLayout quoteLayout;
        float quoteH = 0.0f;
        const bool showQuote = getHeight() >= 420 && ! lines().empty();
        const auto& q = lines()[(size_t) quoteIndex % lines().size()];
        float quoteAlpha = 1.0f;
        if (showQuote)
        {
            const float slot = 45.0f;
            if (quoteT < 3.0f)             quoteAlpha = quoteT / 3.0f;
            else if (quoteT > slot - 3.0f) quoteAlpha = juce::jmax (0.0f, (slot - quoteT) / 3.0f);
            quoteAlpha = ease (quoteAlpha);
            juce::AttributedString as;
            as.setJustification (juce::Justification::centred);
            as.append (juce::String (q.text), ui::bodyFont (juce::jlimit (15.0f, 18.0f, W / 50.0f)),
                       colours::foam.withAlpha (0.50f * quoteAlpha));
            as.setLineSpacing (4.0f);
            quoteLayout.createLayout (as, (float) colW);
            quoteH = quoteLayout.getHeight();
        }

        const int stackH = clockH + 12 + lineH + 4 + lineH + (showQuote ? 32 + (int) quoteH + 10 + lineH : 0);

        // Where the stack starts: just under the bloom, but never into the controls.
        auto centre = juce::Point<float> (area.getCentreX(), area.getCentreY() - base * 0.25f);
        const int limit = controlRow().getY() - 24;
        int top = (int) (centre.y + base * 0.5f) + 20;
        if (top + stackH > limit) { const int lift = top + stackH - limit; top -= lift; centre.y -= (float) lift; }

        ui::drawBloom (g, centre, base * scale * 1.6f, tint, 0.16f);
        ui::drawBloom (g, centre, base * scale * 0.9f, tint, 0.22f);
        g.setColour (tint.withAlpha (0.10f + 0.06f * scale));
        g.fillEllipse (centre.x - base * scale * 0.5f, centre.y - base * scale * 0.5f, base * scale, base * scale);

        auto col = juce::Rectangle<int> (0, top, W, stackH).withSizeKeepingCentre (colW, stackH);

        g.setColour (colours::foam.withAlpha (0.60f));
        g.setFont (ui::titleFont (clockSize).withExtraKerningFactor (0.08f));
        g.drawText (now.formatted ("%H:%M"), col.removeFromTop (clockH), juce::Justification::centred);
        col.removeFromTop (12);

        g.setFont (ui::labelFont (11.0f));
        g.setColour (colours::textDim.withAlpha (0.85f));
        g.drawText (wording (line), col.removeFromTop (lineH), juce::Justification::centred);
        col.removeFromTop (4);

        g.setColour (tint.withAlpha (0.65f));
        g.drawText (wording (cue), col.removeFromTop (lineH), juce::Justification::centred);

        if (showQuote)
        {
            col.removeFromTop (32);
            quoteLayout.draw (g, col.removeFromTop ((int) quoteH).toFloat());
            col.removeFromTop (10);
            g.setColour (colours::textDim.withAlpha (0.70f * quoteAlpha));
            g.setFont (ui::labelFont (9.5f));
            g.drawText (wording (juce::String (q.source).toUpperCase()), col.removeFromTop (lineH), juce::Justification::centred);
        }

        if (controlsShowing())
        {
            auto row = controlRow().toFloat();
            g.setColour (juce::Colour (NEBULA_SLEEP_COLOUR (0xff04121c, 0xff1a1822)).withAlpha (0.9f));
            g.fillRoundedRectangle (row, 12.0f);
            g.setColour (colours::seaBright.withAlpha (0.18f));
            g.drawRoundedRectangle (row.reduced (0.5f), 12.0f, 1.0f);
            g.setColour (colours::textDim);
            g.setFont (ui::labelFont (9.0f));
            if (! volLabelArea.isEmpty())
                g.drawText (wording ("NIGHT VOLUME"), volLabelArea, juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto row = controlRow().reduced (12, 10);
        const bool compact = getWidth() < 700;
        exitBtn.setBounds (row.removeFromRight (34));
        row.removeFromRight (8);
        playBtn.setBounds (row.removeFromRight (compact ? 60 : 72));
        row.removeFromRight (8);
        breatheBtn.setBounds (row.removeFromRight (compact ? 78 : 92));
        row.removeFromRight (8);
        texBtn.setBounds (row.removeFromRight (compact ? 74 : 88));
        row.removeFromRight (8);
        timerBtn.setBounds (row.removeFromLeft (compact ? 110 : 130));
        row.removeFromLeft (8);
        wakeBtn.setBounds (row.removeFromLeft (compact ? 96 : 110));
        row.removeFromLeft (16);
        // "NIGHT VOLUME" label and the slider share the buttons' centre line.
        const int labelW = compact ? 0 : 96;
        const int sliderW = juce::jmin (row.getWidth() - labelW, 180);
        auto group = row.withSizeKeepingCentre (labelW + sliderW, row.getHeight());
        volLabelArea = group.removeFromLeft (labelW);
        volSlider.setBounds (group.withSizeKeepingCentre (sliderW, 24));
    }

    // Also hears the controls' presses (see the constructor): a press on a
    // control keeps the row up, a press on the dark toggles it.
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this) { keepControls(); return; }
        if (controlsShowing()) controlsUntil = 0;
        else keepControls();
        repaint();
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this && controlsShowing()) keepControls();
    }

private:
    static juce::String wording (const juce::String& s)
    {
       #if NEBULA_X
        return ntxui::calm (s);
       #else
        return s;
       #endif
    }
    static float ease (float p) { return 0.5f - 0.5f * std::cos (p * juce::MathConstants<float>::pi); }

    bool controlsShowing() const { return juce::Time::getMillisecondCounter() < controlsUntil; }

    // A quiet line that changes every so often: a thought on sleep, or something true about it.
    struct Line { const char* text; const char* source; };
    static const std::vector<Line>& lines()
    {
        static const std::vector<Line> v {
            { "Sleep is the best meditation.", "Dalai Lama" },
            { "A well-spent day brings happy sleep.", "Leonardo da Vinci" },
            { "Sleep is the sweet balm that soothes and restores after the long day.", "Irish proverb" },
            { "Tomorrow is a new day. Rest now.", "Nebula Tide" },
            { "Sleep is the golden chain that ties health and our bodies together.", "Thomas Dekker" },
            { "There is a time for many words, and there is also a time for sleep.", "Homer" },
            { "Let her sleep, for when she wakes she will shake the world.", "Attributed to Napoleon" },
            { "Finish each day before you begin the next, and interpose a solid wall of sleep between the two.", "Ralph Waldo Emerson" },
            { "Silence is the sleep that nourishes wisdom.", "Francis Bacon" },
            { "Rest is not idleness.", "John Lubbock" },
            { "You spend about a third of your life asleep.", "Sleep fact" },
            { "A full night of sleep runs through four to six cycles of about ninety minutes each.", "Sleep fact" },
            { "Deep sleep comes mostly in the first half of the night. Dreams come mostly in the second.", "Sleep fact" },
            { "Body temperature drops by about one degree as you fall asleep. A cool room helps.", "Sleep fact" },
            { "Slow, steady sound masks sudden noise, which is why drones help people drift off.", "Sleep fact" },
            { "Breathing slowly tells the nervous system the day is over.", "Sleep fact" },
            { "Most people take ten to twenty minutes to fall asleep. Longer is normal after a bright evening.", "Sleep fact" },
            { "The brain clears waste while you sleep, through channels that open wider at night.", "Sleep fact" },
            { "Memories are sorted and stored during sleep. A night of rest helps learning stick.", "Sleep fact" },
            { "Sea otters hold hands while they sleep so they do not drift apart.", "Sleep fact" },
            { "Dolphins sleep with one half of the brain at a time, one eye open.", "Sleep fact" },
            { "Giraffes sleep for only a few hours a day, often in short naps.", "Sleep fact" },
            { "Blue light from screens delays melatonin. Dim the room an hour before bed.", "Sleep fact" },
            { "A regular wake time matters more than a regular bedtime.", "Sleep fact" },
            { "Yawning is contagious even among dogs.", "Sleep fact" },
        };
        return v;
    }

    void keepControls() { controlsUntil = juce::Time::getMillisecondCounter() + 6000; }

    juce::Rectangle<int> controlRow() const
    {
        return getLocalBounds().removeFromBottom (74).reduced (juce::jmax (16, (getWidth() - 920) / 2), 14);
    }

    static juce::String countdown (double ms)
    {
        const int s = (int) std::ceil (ms / 1000.0);
        const int h = s / 3600, mm = (s / 60) % 60, ss = s % 60;
        return (h > 0 ? juce::String (h) + ":" + juce::String (mm).paddedLeft ('0', 2) : juce::String (mm))
             + ":" + juce::String (ss).paddedLeft ('0', 2);
    }

    float getVolume() const { return processor.apvts.getRawParameterValue ("volume")->load(); }
    void  setVolume (float v)
    {
        if (auto* p = processor.apvts.getParameter ("volume"))
            p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
    }

    void chooseTimer()
    {
        static const int minutesFor[] = { 0, 15, 30, 45, 60, 90, 120 };
        static const char* const labelFor[] = { "Off", "15 min", "30 min", "45 min", "60 min", "90 min", "2 hours" };
        const bool running = processor.sleepRemainingMs() > 0.0;
        const int  last    = running ? processor.getSleepMinutes() : firstrun::getInt ("sleepMinutes", 0);

        juce::PopupMenu m;
        m.addSectionHeader ("SLEEP TIMER");
        for (int i = 0; i < 7; ++i)
            m.addItem (i + 1, labelFor[i], true, minutesFor[i] == last);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (timerBtn),
                         [safe = juce::Component::SafePointer<SleepView> (this)] (int id)
        {
            if (safe == nullptr || id == 0) return;
            const int mins = minutesFor[id - 1];
            safe->processor.setSleepTimer (mins);
            firstrun::setInt ("sleepMinutes", mins);
            safe->keepControls();
        });
    }

    void chooseWake()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("WAKE-UP");
        m.addItem (1, "Off", true, processor.wakeAtMs.load() <= 0.0);
        const int last = firstrun::getInt ("wakeMinutes", -1);
        for (int mins = 5 * 60; mins <= 9 * 60; mins += 30)
            m.addItem (2 + mins, reminders::clockText (mins), true, mins == last && processor.wakeAtMs.load() > 0.0);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (wakeBtn),
                         [safe = juce::Component::SafePointer<SleepView> (this)] (int id)
        {
            if (safe == nullptr || id == 0) return;
            if (id == 1)
            {
                safe->processor.wakeAtMs.store (0.0);
                reminders::cancel ("wake");
            }
            else
            {
                const int mins = id - 2;
                const double secs = reminders::secondsUntil (mins);
                safe->processor.wakeAtMs.store ((double) juce::Time::currentTimeMillis() + secs * 1000.0);
                firstrun::setInt ("wakeMinutes", mins);
                reminders::schedule ("wake", "Good morning", "Nebula Tide is fading your pad back in.", secs);
            }
            safe->keepControls();
        });
    }

    void timerCallback() override
    {
        idleT   += 1.0f / 30.0f;
        breathT += 1.0 / 30.0;
        quoteT  += 1.0f / 30.0f;
        if (quoteT >= 45.0f) { quoteT = 0.0f; ++quoteIndex; }

        const bool showing = controlsShowing();
        for (auto* c : std::initializer_list<juce::Component*> { &timerBtn, &wakeBtn, &volSlider, &texBtn, &breatheBtn, &playBtn, &exitBtn })
            c->setVisible (showing);
        if (showing)
        {
            const double rem = processor.sleepRemainingMs();
            timerBtn.setButtonText (rem > 0.0 ? "TIMER " + countdown (rem) : "TIMER OFF");
            timerBtn.setColour (juce::TextButton::textColourOffId, rem > 0.0 ? colours::seaBright : colours::textDim);
            const double wake = processor.wakeAtMs.load();
            wakeBtn.setButtonText (wake > 0.0 ? "WAKE " + juce::Time ((juce::int64) wake).formatted ("%H:%M") : "WAKE OFF");
            wakeBtn.setColour (juce::TextButton::textColourOffId, wake > 0.0 ? colours::seaBright : colours::textDim);
            texBtn.setToggleState (processor.isAuxPlaying (1), juce::dontSendNotification);
            playBtn.setButtonText (processor.getCurrentPadIndex() >= 0 ? "STOP" : "PLAY");
        }
        repaint();
    }

    NebulaTideProcessor& processor;
    juce::TextButton timerBtn { "TIMER OFF" }, wakeBtn { "WAKE OFF" }, texBtn { "TEXTURE" },
                     breatheBtn { "BREATHE" }, playBtn { "PLAY" }, exitBtn { juce::String::fromUTF8 ("\xc3\x97") };
    juce::Slider volSlider;
    float dayVolume = 0.5f, nightVolume = 0.35f;
    bool  breathing = false;
    float idleT = 0.0f;
    double breathT = 0.0;
    int    quoteIndex = 0;
    float  quoteT = 0.0f;           // seconds the current line has been up
    juce::uint32 controlsUntil = 0;
    juce::Rectangle<int> volLabelArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SleepView)
};
