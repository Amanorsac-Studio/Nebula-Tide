/*
  ==============================================================================
    Nebula Tide X - the "To your DAW" sheet: what is playing, what was just
    played, and what leaves the window when something is dragged out of it.
  ==============================================================================
*/
#include "XPages.h"

namespace ntxui
{
namespace
{
using P = NebulaTideXProcessor;

// Something to take hold of. Any part of it will do.
class Handle : public juce::Component, public juce::SettableTooltipClient
{
public:
    Handle()
    {
        addChildComponent (file);
        file.setTooltip ("Make the file and show it in its folder");
        file.onClick = [this] { if (onFile) onFile(); };
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    void set (const juce::String& n, const juce::String& d, juce::Colour c, bool on, bool withFile)
    {
        if (name == n && detail == d && colour == c && isEnabled() == on) return;
        name = n; detail = d; colour = c;
        setEnabled (on);
        file.setVisible (withFile && on);
        setMouseCursor (on ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
    std::function<void()> onDrag, onFile;
    void resized() override { file.setBounds (getLocalBounds().removeFromRight (file.idealWidth() + 12).withSizeKeepingCentre (file.idealWidth(), 30)); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float fade = isEnabled() ? 1.0f : 0.45f;
        g.setColour ((isMouseOver (true) && isEnabled() ? col::tileHi : col::tile).withAlpha (0.9f));
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (colour.withAlpha (0.55f * fade));
        g.drawRoundedRectangle (r.reduced (0.75f), 14.0f, 1.2f);
        r.reduce (detail.isEmpty() ? 9.0f : 12.0f, 6.0f);
        drawIcon (g, Icon::grip, r.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f), colour.withAlpha (fade));
        r.removeFromLeft (detail.isEmpty() ? 5.0f : 10.0f);
        if (file.isVisible()) r.setRight ((float) file.getX() - 6.0f);
        g.setColour (col::text.withAlpha (fade));
        g.setFont (font (detail.isEmpty() ? 14.0f : 15.0f, Weight::semibold));
        g.drawText (name, detail.isEmpty() ? r : r.removeFromTop (r.getHeight() * 0.5f), juce::Justification::centredLeft, true);
        if (detail.isEmpty()) return;
        g.setColour (col::dim.withAlpha (fade));
        g.setFont (font (13.0f));
        g.drawText (detail, r, juce::Justification::centredLeft, true);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDown (const juce::MouseEvent&) override  { gone = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (gone || ! isEnabled() || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 4) return;
        gone = true;
        if (onDrag) onDrag();
    }

private:
    juce::String name, detail;
    juce::Colour colour { col::accent };
    Btn file { "Show file", Btn::Look::onTile };
    bool gone = false;
};

class DawView : public juce::Component, private juce::Timer
{
public:
    DawView (P& p, Host& h) : proc (p), host (h)
    {
        for (auto* c : { &format, &bars }) { c->segmented = true; c->back = juce::Colours::black.withAlpha (0.30f); addAndMakeVisible (*c); }
        format.setChips ({ { "MIDI" }, { "Audio" } });
        format.selected = proc.dragAudio ? 1 : 0;
        format.onChoose = [this] (int i) { proc.dragAudio = i == 1; resized(); update(); };
        bars.pad = 20.0f;
        bars.setChips ({ { "1" }, { "2" }, { "4" }, { "8" }, { "16" } });
        bars.selected = 2;
        for (int i = 0; i < 5; ++i) if ((1 << i) == proc.dragBars) bars.selected = i;
        bars.onChoose = [this] (int i) { proc.dragBars = 1 << i; update(); };

        addAndMakeVisible (now);
        now.onDrag = [this] { host.dragClip (xline::clipOfNow (proc), "now", false, now, false); };
        now.onFile = [this] { host.dragClip (xline::clipOfNow (proc), "now", false, now, true); };
        for (int i = 0; i < numParts; ++i)
        {
            addChildComponent (part[i]);
            auto go = [this, i] (bool file) { host.dragClip (clip (i), "played" + juce::String (i), i == separate, part[i], file); };
            part[i].onDrag = [go] { go (false); };
            part[i].onFile = [go] { go (true); };
        }
        again.setTooltip ("Forget what was played and listen afresh");
        again.onClick = [this] { proc.forgetPlayed(); update(); };
        addAndMakeVisible (again);
        update();
        startTimerHz (4);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const bool slim = r.getHeight() < 318;
        const int gap = slim ? 5 : 10, card = slim ? 42 : 54, label = slim ? 18 : 26;
        auto top = r.removeFromTop (slim ? 32 : 36);
        formatArea = top.removeFromLeft (64);
        format.setBounds (top.removeFromLeft (format.idealWidth()));
        bars.setBounds (top.removeFromRight (juce::jmin (top.getWidth() - 60, bars.idealWidth())));
        barsArea = top.removeFromRight (54);
        r.removeFromTop (slim ? 4 : 12);
        nowArea = r.removeFromTop (label);
        now.setBounds (r.removeFromTop (card));
        r.removeFromTop (slim ? 4 : 12);
        playedArea = r.removeFromTop (juce::jmax (label, 28));
        again.setBounds (playedArea.removeFromRight (again.idealWidth()));
        part[0].setBounds (r.removeFromTop (card));
        r.removeFromTop (gap);
        auto row = r.removeFromTop (slim ? 34 : 40);
        // as wide as their words need
        const float share[numParts] = { 0.0f, 1.0f, 1.05f, 1.6f, 1.35f, proc.dragAudio ? 1.1f : 0.0f };
        float all = 0.0f;
        for (float s : share) all += s;
        const float room = (float) (row.getWidth() - gap * (proc.dragAudio ? 4 : 3));
        part[whole].setVisible (true);
        for (int i = 1; i < numParts; ++i)
        {
            part[i].setVisible (share[i] > 0.0f);
            part[i].setBounds (row.removeFromLeft ((int) (room * share[i] / all)));
            row.removeFromLeft (gap);
        }
        r.removeFromTop (gap);
        noteArea = r;
    }

    void paint (juce::Graphics& g) override
    {
        auto words = [&g] (const juce::String& s, juce::Rectangle<int> a, float size, juce::Colour c, int lines = 1)
        { g.setColour (c); g.setFont (font (size, lines == 1 ? Weight::medium : Weight::regular)); g.drawFittedText (s, a, lines == 1 ? juce::Justification::centredLeft : juce::Justification::topLeft, lines, 0.85f); };
        words ("Drag as", formatArea, 14.0f, col::dim);
        words ("Bars", barsArea, 14.0f, col::dim);
        words ("Playing now", nowArea, 14.0f, col::dim);
        words ("What you just played", playedArea, 14.0f, col::dim);
        words (proc.dragAudio ? "Drop it on any audio track. The files stay in Documents, in Amanorsac Studio > Nebula Tide > X Audio."
                              : "Drop it on the track that has Nebula Tide X on it. Every sound has its own note, so the clip plays it all back.",
               noteArea, 13.0f, col::dim, 3);
    }

private:
    enum { whole = 0, padsOnly, loopsOnly, transitionsOnly, texturesOnly, separate = 5, numParts };

    xline::Clip clip (int i)
    {
        const int kinds[] = { xline::everything, xline::just (xnotes::pad), xline::just (xnotes::loop), xline::just (xnotes::transition), xline::just (xnotes::texture), xline::everything };
        static const char* const names[] = { "", " - Pads", " - Loops", " - Transitions", " - Textures", "" };
        auto c = xline::clipOfPlayed (proc, kinds[i]);
        c.name << names[i];
        return c;
    }
    void timerCallback() override { update(); }
    void update()
    {
        juce::StringArray sounds;
        if (const int i = proc.getCurrentPadIndex(); i >= 0) sounds.add (P::cleanPresetName (proc.getPresets()[i].name) + " in " + keynames::display[proc.getCurrentKey()]);
        if (const int i = proc.getPlayingLoop(); i >= 0) sounds.add (proc.getLoops()[i].name);
        if (proc.isAuxPlaying (1)) sounds.add (tidyName (proc.soundName (xnotes::texture, proc.getAuxIndex (1))));
        now.set (sounds.isEmpty() ? "Nothing is playing" : sounds.joinIntoString (" + "),
                 sounds.isEmpty() ? "Start a pad, a loop or a texture" : "Everything you can hear, as one clip", col::accent, ! sounds.isEmpty(), true);

        const auto& played = proc.getPlayed();
        bool has[xnotes::numMapped] {};
        int starts = 0;
        for (auto& e : played) if (e.on) { has[e.kind] = true; ++starts; }
        const int s = played.empty() ? 0 : (int) ((proc.isSounding() ? proc.playedUntil() : played.back().at) - played.front().at);
        part[whole].set (played.empty() ? "Nothing yet" : "Everything",
                         played.empty() ? "Play something. It is always listening."
                                        : juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + ", " + juce::String (starts) + (starts == 1 ? " sound" : " sounds"),
                         col::cyan, ! played.empty(), true);
        part[padsOnly].set ("Pads", {}, col::violet, has[xnotes::pad], false);
        part[loopsOnly].set ("Loops", {}, col::orange, has[xnotes::loop], false);
        part[transitionsOnly].set ("Transitions", {}, col::cyan, has[xnotes::transition], false);
        part[texturesOnly].set ("Textures", {}, col::green, has[xnotes::texture], false);
        part[separate].set ("Stems", {}, col::accent, ! played.empty(), false);
        part[separate].setTooltip ("One audio file for each kind of sound");
        again.setEnabled (! played.empty());
        repaint (noteArea);
    }

    P& proc;
    Host& host;
    Chips format, bars;
    Handle now, part[numParts];
    Btn again { "Start afresh", Btn::Look::plain };
    juce::Rectangle<int> formatArea, barsArea, nowArea, playedArea, noteArea;
};
}

std::unique_ptr<juce::Component> makeDawView (NebulaTideXProcessor& p, Host& h) { return std::make_unique<DawView> (p, h); }
} // namespace ntxui
