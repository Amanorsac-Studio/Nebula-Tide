#pragma once
#include "PluginProcessor.h"
#include "Setlist.h"

namespace colours { extern const juce::Colour bgDeep, foam, textDim; extern juce::Colour bgMid, sea, seaBright; }
namespace ui
{
    void drawBloom (juce::Graphics&, juce::Point<float>, float, juce::Colour, float intensity);
    juce::Font titleFont (float);
    juce::Font labelFont (float);
    juce::Font bodyFont  (float);
}

//==============================================================================
// ── Setlists ──────────────────────────────────────────────────────────────
//
// Two faces of one thing. SetlistPanel is where a set is built: a list of
// setlists down the left, the chosen one's songs on the right, and an editor
// for the song that is selected. LiveView is what the window turns into once
// START SET is pressed: the current song large, the next one a tap away,
// nothing else to touch by mistake. Both read the same list, which lives in
// the person's data folder as JSON.
class SetlistPanel : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::Timer
{
public:
    SetlistPanel (NebulaTideProcessor& p, std::function<void()> onLiveChanged)
        : processor (p), liveChanged (std::move (onLiveChanged))
    {
        lists = setlist::load (storeFile());

        heading.setText ("S E T L I S T", juce::dontSendNotification);
        heading.setFont (ui::titleFont (15.0f));
        heading.setColour (juce::Label::textColourId, colours::foam);
        heading.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (heading);

        listBox.setModel (this);
        listBox.setRowHeight (30);
        listBox.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (listBox);
        songBox.setModel (&songModel);
        songBox.setRowHeight (30);
        songBox.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (songBox);

        for (auto* b : { &newListBtn, &deleteListBtn, &addSongBtn, &removeSongBtn, &upBtn, &downBtn,
                         &useCurrentBtn, &startBtn, &closeBtn })
            addAndMakeVisible (*b);
        newListBtn.onClick    = [this] { newList(); };
        deleteListBtn.onClick = [this] { deleteList(); };
        addSongBtn.onClick    = [this] { addSong(); };
        removeSongBtn.onClick = [this] { removeSong(); };
        upBtn.onClick         = [this] { moveSong (-1); };
        downBtn.onClick       = [this] { moveSong (1); };
        useCurrentBtn.onClick = [this] { useCurrent(); };
        startBtn.onClick      = [this] { startSet(); };
        closeBtn.onClick      = [this] { setVisible (false); };
        // The one button that matters on a Sunday morning reads as such.
        startBtn.setColour (juce::TextButton::textColourOffId, colours::foam);
        startBtn.setColour (juce::TextButton::buttonColourId, colours::sea.withAlpha (0.45f));
        playOnStartBtn.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (playOnStartBtn);

        auto label = [this] (juce::Label& l, const juce::String& t)
        {
            l.setText (t, juce::dontSendNotification);
            l.setFont (ui::labelFont (10.0f));
            l.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (l);
        };
        label (titleLabel, "SONG");  label (presetALabel, "PRESET"); label (presetBLabel, "BLEND WITH");
        label (blendLabel, "BLEND"); label (keyLabel, "KEY"); label (hint, "");
        hint.setFont (ui::bodyFont (11.0f));

        nameBox.setFont (ui::bodyFont (13.0f));
        nameBox.setTextToShowWhenEmpty ("Set name", colours::textDim.withAlpha (0.5f));
        nameBox.onTextChange = [this]
        {
            if (currentList >= 0 && currentList < lists.size())
            {
                lists.getReference (currentList).name = nameBox.getText();
                store(); listBox.repaintRow (currentList); repaint();
            }
        };
        addAndMakeVisible (nameBox);
        titleBox.setFont (ui::bodyFont (13.0f));
        titleBox.onTextChange = [this] { if (auto* s = selectedSong()) { s->title = titleBox.getText(); store(); songBox.repaintRow (songBox.getSelectedRow()); } };
        addAndMakeVisible (titleBox);
        for (auto* c : { &presetABox, &presetBBox, &keyBox }) addAndMakeVisible (*c);
        for (int k = 0; k < 12; ++k) keyBox.addItem (keynames::display[k], k + 1);

        presetABox.onChange = [this] { if (auto* s = selectedSong()) { s->presetA = presetABox.getText(); store(); songBox.repaintRow (songBox.getSelectedRow()); } };
        presetBBox.onChange = [this] { if (auto* s = selectedSong()) { s->presetB = presetBBox.getSelectedId() == 1 ? juce::String() : presetBBox.getText(); store(); songBox.repaintRow (songBox.getSelectedRow()); } };
        keyBox.onChange     = [this] { if (auto* s = selectedSong()) { s->key = keyBox.getSelectedId() - 1; store(); songBox.repaintRow (songBox.getSelectedRow()); } };


        for (auto* s : { &blendSlider })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 18);
            addAndMakeVisible (*s);
        }
        blendSlider.setRange (0.0, 1.0, 0.01);
        blendSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };


        blendSlider.onValueChange = [this] { if (auto* s = selectedSong()) { s->blend = (float) blendSlider.getValue(); store(); } };



        if (! lists.isEmpty()) listBox.selectRow (0);
        showSong();
        startTimerHz (4);
    }

    // The tour points at these.
    juce::Component& newSetButton()  { return newListBtn; }
    juce::Component& captureButton() { return useCurrentBtn; }
    juce::Component& startButton()   { return startBtn; }

    // ── the live set ──
    bool isLive() const { return live; }
    int  position() const { return pos; }
    const setlist::Setlist* current() const { return currentList >= 0 && currentList < lists.size() ? &lists.getReference (currentList) : nullptr; }
    const setlist::Song* songAt (int i) const { auto* l = current(); return l && i >= 0 && i < l->songs.size() ? &l->songs.getReference (i) : nullptr; }

    void startSet()
    {
        if (current() == nullptr || current()->songs.isEmpty()) return;
        live = true;
        pos = -1;
        jumpTo (0);
        setVisible (false);
        if (liveChanged) liveChanged();
    }
    // Ending the set brings the pad down too: a service is over, and a drone
    // left running under the closing words is the wrong surprise.
    void endSet()
    {
        live = false;
        processor.stopAll();
        if (liveChanged) liveChanged();
    }
    void step (int dir) { if (live) jumpTo (pos + dir); }
    void jumpTo (int i)
    {
        auto* l = current();
        if (l == nullptr) return;
        i = juce::jlimit (0, l->songs.size() - 1, i);
        if (i == pos) return;
        pos = i;
        // With "play on start" off the first song is only armed: the pad
        // waits for a key or a tap. Later songs follow whatever is already
        // happening - swap if the pad is sounding, arm if it is not.
        const bool play = playOnStartBtn.getToggleState() || processor.getCurrentPadIndex() >= 0;
        processor.applySong (l->songs.getReference (i), play);
        if (liveChanged) liveChanged();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff031420).withAlpha (0.97f));
        g.fillRoundedRectangle (b, 18.0f);
        g.setColour (colours::seaBright.withAlpha (0.25f));
        g.drawRoundedRectangle (b.reduced (0.5f), 18.0f, 1.2f);
        auto card = [&g] (juce::Rectangle<int> r)
        {
            g.setColour (juce::Colour (0xff04182a).withAlpha (0.5f));
            g.fillRoundedRectangle (r.toFloat(), 10.0f);
            g.setColour (colours::seaBright.withAlpha (0.16f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        };
        card (leftCard); card (rightCard);
        g.setColour (colours::textDim);
        g.setFont (ui::labelFont (10.5f));
        g.drawText ("SETS", leftCard.withHeight (30).reduced (12, 0), juce::Justification::centredLeft);
        g.drawText (current() ? current()->name.toUpperCase() : "NO SET CHOSEN", rightCard.withHeight (30).reduced (12, 0), juce::Justification::centredLeft);
        g.drawText ("ORDER", rightCard.withHeight (30).reduced (12, 0), juce::Justification::centredRight);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (22, 14);
        heading.setBounds (a.removeFromTop (28));
        closeBtn.setBounds (getLocalBounds().removeFromTop (44).removeFromRight (46).reduced (10, 8));
        a.removeFromTop (8);

        leftCard = a.removeFromLeft (200);
        a.removeFromLeft (14);
        rightCard = a;

        auto l = leftCard.reduced (10, 8);
        l.removeFromTop (26);
        nameBox.setBounds (l.removeFromTop (26).reduced (2, 1));
        l.removeFromTop (6);
        auto lb = l.removeFromBottom (30);
        newListBtn.setBounds (lb.removeFromLeft (lb.getWidth() / 2).reduced (2));
        deleteListBtn.setBounds (lb.reduced (2));
        listBox.setBounds (l.withTrimmedBottom (6));

        auto r = rightCard.reduced (12, 8);
        r.removeFromTop (26);
        auto rb = r.removeFromBottom (40);
        startBtn.setBounds (rb.removeFromRight (150).reduced (2, 1));
        rb.removeFromRight (8);
        playOnStartBtn.setBounds (rb.removeFromRight (110));
        useCurrentBtn.setBounds (rb.removeFromRight (150).reduced (2, 6));
        hint.setBounds (rb);
        r.removeFromBottom (6);

        // the song editor sits under the list
        auto ed = r.removeFromBottom (96);
        auto row = [&ed] (int h) { auto x = ed.removeFromTop (h); ed.removeFromTop (4); return x; };
        auto fieldRow = [] (juce::Rectangle<int> x, juce::Label& lab, juce::Component& c, int labelW)
        {
            lab.setBounds (x.removeFromLeft (labelW));
            c.setBounds (x.reduced (2, 1));
        };
        {
            auto x = row (26);
            auto half = x.removeFromLeft (x.getWidth() / 2);
            fieldRow (half, titleLabel, titleBox, 70);
            fieldRow (x, keyLabel, keyBox, 70);
        }
        {
            auto x = row (26);
            auto half = x.removeFromLeft (x.getWidth() / 2);
            fieldRow (half, presetALabel, presetABox, 70);
            fieldRow (x, presetBLabel, presetBBox, 90);
        }
        {
            auto x = row (26);
            fieldRow (x.removeFromLeft (x.getWidth() / 2), blendLabel, blendSlider, 70);
        }
        r.removeFromBottom (8);

        auto tb = r.removeFromBottom (28);
        addSongBtn.setBounds (tb.removeFromLeft (110).reduced (2));
        removeSongBtn.setBounds (tb.removeFromLeft (90).reduced (2));
        upBtn.setBounds (tb.removeFromLeft (44).reduced (2));
        downBtn.setBounds (tb.removeFromLeft (44).reduced (2));
        songBox.setBounds (r.withTrimmedBottom (4));
    }

private:
    // ── the setlist list (left) ──
    int getNumRows() override { return lists.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= lists.size()) return;
        if (selected) { g.setColour (colours::sea.withAlpha (0.22f)); g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f, 6.0f); }
        const auto& l = lists.getReference (row);
        g.setColour (selected ? colours::foam : colours::textDim);
        g.setFont (ui::bodyFont (12.5f));
        g.drawText (l.name, 10, 0, w - 70, h, juce::Justification::centredLeft);
        g.setColour (colours::textDim);
        g.setFont (ui::labelFont (10.0f));
        g.drawText (juce::String (l.songs.size()) + (l.songs.size() == 1 ? " SONG" : " SONGS"), 0, 0, w - 10, h, juce::Justification::centredRight);
    }
    void selectedRowsChanged (int row) override
    {
        currentList = row;
        nameBox.setText (row >= 0 && row < lists.size() ? lists.getReference (row).name : juce::String(), juce::dontSendNotification);
        nameBox.setEnabled (row >= 0);
        songBox.updateContent();
        songBox.selectRow (0);
        showSong();
        repaint();
    }


    // ── the song list (right) ──
    struct SongModel : public juce::ListBoxModel
    {
        SetlistPanel& p;
        explicit SongModel (SetlistPanel& panel) : p (panel) {}
        int getNumRows() override { auto* l = p.current(); return l ? l->songs.size() : 0; }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            auto* s = p.songAt (row);
            if (s == nullptr) return;
            const bool now = p.live && row == p.pos;
            if (selected || now)
            {
                g.setColour (colours::sea.withAlpha (now ? 0.30f : 0.16f));
                g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f, 6.0f);
            }
            g.setFont (ui::bodyFont (12.5f));
            g.setColour (colours::textDim);
            g.drawText (juce::String (row + 1), 8, 0, 26, h, juce::Justification::centredLeft);
            g.setColour (now ? colours::seaBright : colours::foam);
            g.drawText (s->title.isEmpty() ? "(untitled)" : s->title, 34, 0, w / 3, h, juce::Justification::centredLeft);
            g.setColour (colours::textDim);
            juce::String preset = s->presetA + (s->presetB.isNotEmpty() ? " + " + s->presetB : "");
            g.drawText (preset, 34 + w / 3, 0, w / 3, h, juce::Justification::centredLeft);
            g.setFont (ui::labelFont (11.0f));
            g.drawText (juce::String (keynames::display[juce::jlimit (0, 11, s->key)]),
                        0, 0, w - 10, h, juce::Justification::centredRight);
        }
        void selectedRowsChanged (int) override { p.showSong(); }
    } songModel { *this };

    setlist::Song* selectedSong()
    {
        if (currentList < 0 || currentList >= lists.size()) return nullptr;
        auto& songs = lists.getReference (currentList).songs;
        const int r = songBox.getSelectedRow();
        return r >= 0 && r < songs.size() ? &songs.getReference (r) : nullptr;
    }

    void showSong()
    {
        auto* s = selectedSong();
        const bool have = s != nullptr;
        for (auto* c : std::initializer_list<juce::Component*> { &titleBox, &presetABox, &presetBBox, &keyBox,
                                                                  &blendSlider, &removeSongBtn, &upBtn, &downBtn, &useCurrentBtn })
            c->setEnabled (have);
        addSongBtn.setEnabled (current() != nullptr);
        startBtn.setEnabled (current() != nullptr && ! current()->songs.isEmpty());
        deleteListBtn.setEnabled (current() != nullptr);

        // Preset menus are rebuilt each time: a preset saved in Studio while
        // this panel is open must be choosable without reopening it.
        const auto& presets = processor.getPresets();
        presetABox.clear (juce::dontSendNotification);
        presetBBox.clear (juce::dontSendNotification);
        presetBBox.addItem ("(none)", 1);
        for (int i = 0; i < presets.size(); ++i)
        {
            presetABox.addItem (presets.getReference (i).name, i + 1);
            presetBBox.addItem (presets.getReference (i).name, i + 2);
        }
        if (! have)
        {
            // Nothing selected: the fields go blank rather than keep showing
            // the last song, which read as if it belonged to the new set.
            titleBox.setText ({}, juce::dontSendNotification);
            presetABox.setSelectedId (0, juce::dontSendNotification);
            presetBBox.setSelectedId (1, juce::dontSendNotification);
            keyBox.setSelectedId (1, juce::dontSendNotification);
            blendSlider.setValue (0.35, juce::dontSendNotification);
            hint.setText (current() ? "No song selected." : "No set selected.", juce::dontSendNotification);
            return;
        }

        titleBox.setText (s->title, juce::dontSendNotification);
        presetABox.setText (s->presetA, juce::dontSendNotification);
        presetBBox.setText (s->presetB.isEmpty() ? "(none)" : s->presetB, juce::dontSendNotification);
        keyBox.setSelectedId (s->key + 1, juce::dontSendNotification);
        blendSlider.setValue (s->blend, juce::dontSendNotification);

        hint.setText ("Footswitch: CC 80 next, CC 81 back.", juce::dontSendNotification);
    }

    void newList()
    {
        setlist::Setlist l;
        l.name = "New set " + juce::String (lists.size() + 1);
        lists.add (l);
        store();
        listBox.updateContent();
        listBox.selectRow (lists.size() - 1);
    }
    void deleteList()
    {
        if (currentList < 0 || currentList >= lists.size()) return;
        if (live && currentList == this->currentList) endSet();
        lists.remove (currentList);
        store();
        listBox.updateContent();
        listBox.selectRow (juce::jmin (currentList, lists.size() - 1));
        if (lists.isEmpty()) { currentList = -1; songBox.updateContent(); showSong(); repaint(); }
    }
    void addSong()
    {
        if (currentList < 0) return;
        auto& songs = lists.getReference (currentList).songs;
        setlist::Song s = currentState();
        s.title = "Song " + juce::String (songs.size() + 1);
        songs.add (s);
        store();
        songBox.updateContent();
        songBox.selectRow (songs.size() - 1);
        listBox.repaintRow (currentList);
    }
    void removeSong()
    {
        if (currentList < 0) return;
        auto& songs = lists.getReference (currentList).songs;
        const int r = songBox.getSelectedRow();
        if (r < 0 || r >= songs.size()) return;
        songs.remove (r);
        store();
        songBox.updateContent();
        songBox.selectRow (juce::jmin (r, songs.size() - 1));
        listBox.repaintRow (currentList);
        showSong();
    }
    void moveSong (int dir)
    {
        if (currentList < 0) return;
        auto& songs = lists.getReference (currentList).songs;
        const int r = songBox.getSelectedRow(), t = r + dir;
        if (r < 0 || t < 0 || t >= songs.size()) return;
        songs.swap (r, t);
        store();
        songBox.updateContent();
        songBox.selectRow (t);
    }

    // What is playing right now, as a song: the quick way to build a set is
    // to get each song sounding right, then press this.
    setlist::Song currentState() const
    {
        setlist::Song s;
        const auto& presets = processor.getPresets();
        const int a = processor.getCurrentPadIndex() >= 0 ? processor.getCurrentPadIndex() : -1;
        const int b = processor.getBlendPadIndex();
        if (a >= 0 && a < presets.size()) s.presetA = presets.getReference (a).name;
        else if (! presets.isEmpty())     s.presetA = presets.getReference (0).name;
        if (b >= 0 && b < presets.size()) s.presetB = presets.getReference (b).name;
        s.key = processor.getCurrentKey();
        auto get = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
        s.blend = get ("blend");
        return s;
    }
    void useCurrent()
    {
        auto* s = selectedSong();
        if (s == nullptr) return;
        const auto keep = s->title;
        *s = currentState();
        s->title = keep;
        store();
        showSong();
        songBox.repaintRow (songBox.getSelectedRow());
    }

    static juce::File storeFile()
    {
        return NebulaTideProcessor::userContentDir().getParentDirectory().getChildFile ("Setlists.json");
    }
    void store() { setlist::save (storeFile(), lists); }
    void timerCallback() override { if (isVisible()) { songBox.repaint(); } }

    NebulaTideProcessor& processor;
    std::function<void()> liveChanged;
    juce::Array<setlist::Setlist> lists;
    int currentList = -1;
    int pos = -1;
    bool live = false;

    juce::Label heading, hint;
    juce::ListBox listBox, songBox;
    juce::TextButton newListBtn { "+ NEW SET" }, deleteListBtn { "DELETE" };
    juce::TextButton addSongBtn { "+ ADD SONG" }, removeSongBtn { "REMOVE" }, upBtn { "UP" }, downBtn { "DOWN" };
    juce::TextButton useCurrentBtn { "CAPTURE CURRENT" }, startBtn { "START SET" }, closeBtn { juce::String::fromUTF8 ("\xc3\x97") };
    juce::ToggleButton playOnStartBtn { "Auto-play" };
    juce::Label titleLabel, presetALabel, presetBLabel, blendLabel, keyLabel;
    juce::TextEditor titleBox, nameBox;
    juce::ComboBox presetABox, presetBBox, keyBox;
    juce::Slider blendSlider;
    juce::Rectangle<int> leftCard, rightCard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SetlistPanel)
};

//==============================================================================
// The window during a set. Covers everything above the footer, so volume, the
// space and pan stay where the hands know them.
class LiveView : public juce::Component, private juce::Timer
{
public:
    LiveView (NebulaTideProcessor& p, SetlistPanel& s) : processor (p), set (s)
    {
        nextBtn.onClick = [this] { set.step (1); flash(); };
        backBtn.onClick = [this] { set.step (-1); flash(); };
        stopBtn.onClick = [this] { processor.stopAll(); };
        endBtn.onClick  = [this] { set.endSet(); };
        for (auto* b : { &nextBtn, &backBtn, &stopBtn, &endBtn }) addAndMakeVisible (*b);
        nextBtn.setColour (juce::TextButton::textColourOffId, colours::seaBright);
        startTimerHz (10);
    }

    void flash() { led = 1.0f; }
    void refresh()
    {
        // one tile per song; rebuilt when the set changes
        tiles.clear();
        if (auto* l = set.current())
            for (int i = 0; i < l->songs.size(); ++i)
            {
                auto* t = tiles.add (new juce::TextButton (juce::String (i + 1) + "  " + l->songs.getReference (i).title));
                t->onClick = [this, i] { set.jumpTo (i); flash(); };
                addAndMakeVisible (t);
            }
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff020c14).withAlpha (0.94f));
        auto* l = set.current();
        auto* s = set.songAt (set.position());
        auto* n = set.songAt (set.position() + 1);
        if (l == nullptr || s == nullptr) return;

        auto a = getLocalBounds().reduced (30, 14);
        auto top = a.removeFromTop (30);
        g.setColour (juce::Colour (0xff3bd48a));
        g.fillEllipse (top.getX(), top.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (colours::foam);
        g.setFont (ui::labelFont (11.0f));
        g.drawText (l->name.toUpperCase(), top.withTrimmedLeft (18), juce::Justification::centredLeft);
        g.setColour (colours::textDim);
        g.drawText ("SONG " + juce::String (set.position() + 1) + " OF " + juce::String (l->songs.size()),
                    top.withTrimmedLeft (18 + 200), juce::Justification::centredLeft);
        if (led > 0.0f)
        {
            g.setColour (colours::seaBright.withAlpha (led));
            g.drawText ("MIDI", top, juce::Justification::centredRight);
        }

        auto main = a.withTrimmedBottom (tileRow.getHeight() + 50);
        auto now = main.removeFromLeft (main.getWidth() - 320).reduced (10, 0);
        ui::drawBloom (g, { (float) now.getX() + 120.0f, (float) now.getCentreY() }, 260.0f, colours::sea, 0.35f);
        auto text = now.withSizeKeepingCentre (now.getWidth(), 220);
        g.setColour (colours::seaBright);
        g.setFont (ui::labelFont (12.0f));
        g.drawText ("NOW PLAYING", text.removeFromTop (18), juce::Justification::centredLeft);
        g.setColour (colours::foam);
        g.setFont (ui::titleFont (juce::jmin (56.0f, (float) now.getWidth() / 12.0f)).withExtraKerningFactor (0.02f));
        g.drawFittedText (s->title, text.removeFromTop (80), juce::Justification::centredLeft, 2);
        text.removeFromTop (12);
        auto facts = text.removeFromTop (70);
        auto fact = [&g, &facts] (const juce::String& label, const juce::String& value, int w, bool big)
        {
            auto r = facts.removeFromLeft (w);
            facts.removeFromLeft (12);
            g.setColour (juce::Colour (0xff04182a).withAlpha (0.6f));
            g.fillRoundedRectangle (r.toFloat(), 10.0f);
            g.setColour (colours::seaBright.withAlpha (0.22f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
            auto in = r.reduced (12, 8);
            g.setColour (colours::textDim);
            g.setFont (ui::labelFont (9.5f));
            g.drawText (label, in.removeFromTop (14), juce::Justification::centredLeft);
            g.setColour (big ? colours::seaBright : colours::foam);
            g.setFont (big ? ui::titleFont (30.0f).withExtraKerningFactor (0.0f) : ui::bodyFont (15.0f));
            g.drawFittedText (value, in, juce::Justification::centredLeft, 2);
        };
        fact ("KEY", keynames::display[juce::jlimit (0, 11, s->key)], 96, true);
        fact ("PRESET", s->presetA + (s->presetB.isNotEmpty() ? "\n+ " + s->presetB : ""), 200, false);
        // the next panel's text sits over its button
        auto nb = nextBtn.getBounds().reduced (20, 16);
        g.setColour (colours::seaBright);
        g.setFont (ui::labelFont (11.0f));
        g.drawText (n ? "NEXT" : "LAST SONG", nb.removeFromTop (16), juce::Justification::centredLeft);
        g.setColour (colours::foam);
        g.setFont (ui::titleFont (26.0f).withExtraKerningFactor (0.02f));
        g.drawFittedText (n ? n->title : "End of set", nb.removeFromTop (70), juce::Justification::centredLeft, 2);
        g.setColour (colours::textDim);
        g.setFont (ui::bodyFont (13.0f));
        g.drawText (n ? n->presetA + (n->presetB.isNotEmpty() ? " + " + n->presetB : "") + "  -  " + keynames::display[juce::jlimit (0, 11, n->key)]
                      : "", nb.removeFromTop (22), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (30, 14);
        a.removeFromTop (36);
        auto bottom = a.removeFromBottom (36);
        endBtn.setBounds (bottom.removeFromRight (110));
        bottom.removeFromRight (8);
        stopBtn.setBounds (bottom.removeFromRight (110));
        a.removeFromBottom (10);
        tileRow = a.removeFromBottom (54);
        const int n = tiles.size();
        if (n > 0)
        {
            const int w = juce::jmax (60, (tileRow.getWidth() - (n - 1) * 6) / n);
            auto r = tileRow;
            for (auto* t : tiles) { t->setBounds (r.removeFromLeft (w)); r.removeFromLeft (6); }
        }
        a.removeFromBottom (14);
        auto side = a.removeFromRight (300);
        backBtn.setBounds (side.removeFromBottom (44));
        side.removeFromBottom (10);
        nextBtn.setBounds (side);
    }

private:
    void timerCallback() override
    {
        if (! isVisible()) return;
        auto* l = set.current();
        const int n = l ? l->songs.size() : 0;
        if (n != tiles.size()) refresh();
        for (int i = 0; i < tiles.size(); ++i)
        {
            const bool cur = i == set.position();
            tiles[i]->setColour (juce::TextButton::textColourOffId,
                                 cur ? colours::seaBright : (i < set.position() ? colours::textDim.withAlpha (0.45f) : colours::textDim));
        }
        auto* p = set.songAt (set.position() - 1);
        backBtn.setButtonText ("BACK");
        backBtn.setEnabled (p != nullptr);
        nextBtn.setEnabled (set.songAt (set.position() + 1) != nullptr);
        if (led > 0.0f) led = juce::jmax (0.0f, led - 0.15f);
        repaint();
    }

    NebulaTideProcessor& processor;
    SetlistPanel& set;
    juce::TextButton nextBtn { "" }, backBtn { "BACK" }, stopBtn { "STOP PAD" }, endBtn { "END SET" };
    juce::OwnedArray<juce::TextButton> tiles;
    juce::Rectangle<int> tileRow;
    float led = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveView)
};
