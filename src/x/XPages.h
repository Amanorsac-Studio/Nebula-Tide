/*
  ==============================================================================
    Nebula Tide X - the pages and the strips that stay put.

      LibraryPage   Transitions, Loops, Pads and Textures: filters above a
                    grid of tiles. One class, so they cannot drift apart.
      SetlistPage   the songs on the left, the current one large on the right
      MixerPage     a fader for each kind of sound
      KeyStrip      the pad and the twelve keys
      Dock          the loop, the tempo, the click, the master, Stop all

    Pages never talk to each other: they act on the processor, and ask the
    editor for anything that covers the window (Host).
  ==============================================================================
*/
#pragma once

#include "XTimeline.h"
#include "XTheme.h"

namespace ntxui
{
// What a page can ask of the window it is in.
struct Host
{
    virtual ~Host() = default;
    virtual void say (const juce::String&, bool bad = false) = 0;        // a short line that goes away by itself
    virtual void ask (const juce::String& title, const juce::String& value, const juce::String& action,
                      std::function<void (juce::String)>) = 0;
    virtual void confirm (const juce::String& title, const juce::String& detail, const juce::String& action, std::function<void()>) = 0;
    virtual void editSong (int index) = 0;                               // -1: what is playing, as a new song
    virtual void openStudio() = 0;
    virtual void browseFor (int kind) = 0;                               // LibraryPage::Kind
    virtual void menu (juce::PopupMenu&, juce::Rectangle<int> screenArea, std::function<void (int)>) = 0;
    virtual bool isCompact() const = 0;
    virtual void learn (juce::Array<int> actions, juce::Component& from) = 0;        // offers MIDI learn for these
    virtual void listen (int action) = 0;                                // the next control moved is given to it
    virtual bool canDragOut() const = 0;                                 // not on a phone or a tablet
    enum class Out { drag, midiFile, audioFile };
    virtual void dragSound (xnotes::Kind, int index, juce::Component& from, Out) = 0;
    virtual void dragClip (const xline::Clip&, const juce::String& key, bool eachPart, juce::Component& from, bool file) = 0;
};

std::unique_ptr<juce::Component> makeDawView (NebulaTideXProcessor&, Host&);

class Page : public juce::Component
{
public:
    virtual void tick() = 0;        // 30 times a second while showing
    virtual void refresh() = 0;     // a list or a waveform changed
    // Pages that scroll under the glass fill the window and keep their own things in here.
    juce::Rectangle<int> clear;
    virtual juce::Point<float> under() { return {}; }                 // how much is under the glass above and below, 0..1
    virtual int stamp() { return 0; }                                 // changes when what is under the glass does
    virtual void lights (juce::Component&, juce::Array<Spot>&) {}     // whatever is sounding gives off light
};

//==============================================================================
// The grid. A sounding tile fills with its colour as the sound plays.
class Tiles : public juce::Component, public juce::TooltipClient
{
public:
    struct Tile
    {
        int index = -1;                     // into the processor's list; -1 for "add"
        juce::String name, left, right, hint;
        juce::Colour colour { col::accent };
        WavePtr wave;                       // drawn as the sound really is
        bool pad = false, star = false, looped = false, unavailable = false;
        bool chosen = false;                // outlined: what Play will start
        float level = 0.0f;                 // how far the colour has risen, 0..1
        bool waiting = false;               // for the beat, the bar or loading
        bool operator== (const Tile& o) const
        {
            return index == o.index && name == o.name && left == o.left && right == o.right && colour == o.colour && wave == o.wave
                && star == o.star && looped == o.looped && chosen == o.chosen && waiting == o.waiting && hint == o.hint
                && std::abs (level - o.level) < 0.002f;
        }
    };
    void setTiles (juce::Array<Tile>);      // repaints only what changed
    const juce::Array<Tile>& get() const { return tiles; }
    void fit (int width, int viewHeight, bool compact);
    juce::Rectangle<int> boundsOf (int position) const;
    std::function<void (const Tile&)> onTap;
    std::function<void (const Tile&, juce::Rectangle<int> screenArea)> onMenu;
    bool onPress = true;                    // a mouse press acts at once; a touch may yet turn into a scroll
    std::function<void (const Tile&)> onRest;                           // the mouse has settled on one
    void arrange (bool);                    // dragging moves tiles instead of playing them
    std::function<void (const Tile&, const Tile& beside, bool after)> onMove;
    std::function<void (const Tile&)> onDragOut;                        // taken by its grip and pulled; without one there is no grip
    juce::Rectangle<int> gripOf (int position) const { return boundsOf (position).removeFromTop (36).withTrimmedRight (34).removeFromRight (26); }
    juce::String getTooltip() override { return onGrip ? "Drag to a track in your DAW" : juce::String(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void tick();                            // long press, and the swell of a playing pad
    void lights (juce::Component& window, juce::Array<Spot>&) const;
    juce::Range<int> clear;                 // what is not under the glass; changes outside it count in `stamp`
    int stamp = 0, beats = 0;
    bool soiled = false;
    void touched (juce::Rectangle<int>);    // repaints, and counts

private:
    int at (juce::Point<int>) const;
    juce::Rectangle<float> waveArea (juce::Rectangle<float> tile) const;
    void paintTile (juce::Graphics&, const Tile&, juce::Rectangle<float>, bool lit, bool over) const;
    void openMenu (int position);
    juce::Array<Tile> tiles;
    int columns = 5, tileW = 200, tileH = 110, gap = 10, hover = -1, pressed = -1;
    juce::uint32 pressedAt = 0;
    bool compact = false;
    float phase = 0.0f;
    int given = -1, rested = 0;
    bool arranging = false, after = false, onGrip = false;
    int pulled = -1;                        // held by its grip
    int moving = -1, target = -1;
    // Each tile is drawn twice, quiet and full of its colour, and kept.
    struct Kept { Tile tile; bool over = false; float scale = 0.0f; Picture quiet, full; };
    std::vector<Kept> kept;
    void paintKept (juce::Graphics&, int i, juce::Rectangle<float>, bool full);
    void paintFace (juce::Graphics&, const Tile&, juce::Rectangle<float>, bool full, bool over) const;
    Give give { [this] { if (given >= 0) repaint (boundsOf (given).expanded (3)); } };
};

class PadSound;

class LibraryPage : public Page, private juce::ScrollBar::Listener
{
public:
    enum Kind { transitions = 0, loops, pads, textures };
    xnotes::Kind noteKind() const { return kind == transitions ? xnotes::transition : kind == loops ? xnotes::loop : kind == pads ? xnotes::pad : xnotes::texture; }
    LibraryPage (Kind, NebulaTideXProcessor&, Host&);
    ~LibraryPage() override;
    void resized() override;
    void tick() override;
    void refresh() override;
    void press (int position);              // number keys
    int stamp() override { return tiles.stamp; }
    juce::Point<float> under() override
    {
        const float y = (float) view.getViewPositionY(), left = (float) (content.getHeight() - getHeight()) - y;
        return { juce::jlimit (0.0f, 1.0f, y / 30.0f), juce::jlimit (0.0f, 1.0f, left / 30.0f) };
    }
    void lights (juce::Component& w, juce::Array<Spot>& s) override { tiles.lights (w, s); }
    const Kind kind;

private:
    void build();
    void tapped (const Tiles::Tile&);
    void openMenu (const Tiles::Tile&, juce::Rectangle<int>);
    NebulaTideXProcessor& proc;
    Host& host;
    Chips filter, launch;
    juce::Label launchLabel, empty;
    Btn addBtn, arrangeBtn { "Arrange" }, sortBtn { "Sort: name" }, soundBtn { "Sound" };
    struct View : public juce::Viewport
    {
        std::function<void()> moved;
        void visibleAreaChanged (const juce::Rectangle<int>&) override { if (moved) moved(); }
    } view;
    juce::Component content;                // the filters and the tiles, which scroll together
    juce::ScrollBar bar { true };           // beside the tiles, not beside the glass
    void scrollBarMoved (juce::ScrollBar*, double to) override { view.setViewPosition (0, juce::roundToInt (to)); }
    void moved();
    Tiles tiles;
    std::unique_ptr<PadSound> sound;        // pads only
    juce::String filterName { "All" };
    bool byTempo = false, showSound = false;
};

// Reverb, shimmer and the second pad: how the pad sounds.
class PadSound : public juce::Component
{
public:
    PadSound (NebulaTideXProcessor&, Host&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void tick();

private:
    struct Row { juce::String name, param; std::unique_ptr<Fader> slider;
                 std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; juce::Rectangle<int> label; };
    NebulaTideXProcessor& proc;
    std::vector<Row> rows;
    Chips room;
    juce::ComboBox blend;
    juce::Rectangle<int> blendLabel;
};

//==============================================================================
class SetlistPage : public Page
{
public:
    SetlistPage (NebulaTideXProcessor&, Host&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick() override {}
    void refresh() override;

private:
    struct List : public juce::Component
    {
        explicit List (SetlistPage& p) : page (p) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        SetlistPage& page;
        int dragging = -1, target = -1;
    };
    static constexpr int rowH = 60;
    const juce::Array<xset::Song>& songs() const;
    void songMenu (int index, juce::Rectangle<int> screenArea);
    void setMenu();
    NebulaTideXProcessor& proc;
    Host& host;
    Btn setBtn { "" }, newSetBtn { "New set" }, addBtn { "Add what is playing", Btn::Look::solid },
        editBtn { "Edit", Btn::Look::onTile }, updateBtn { "Update to what is playing", Btn::Look::onTile },
        backBtn { "Back", Btn::Look::onTile }, nextBtn { "Next song", Btn::Look::accent };
    juce::Viewport view;
    List list { *this };
    juce::Rectangle<int> card;
};

//==============================================================================
class MixerPage : public Page
{
public:
    MixerPage (NebulaTideXProcessor&, Host&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick() override;
    void refresh() override {}

private:
    struct Strip
    {
        int id = -1;                        // -1 is the master
        juce::String name;
        Fader fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
        Btn mute { "Mute", Btn::Look::onTile }, solo { "Solo", Btn::Look::onTile };
        juce::ComboBox out;
        juce::Rectangle<int> box, meter, title;
        float shown = 0.0f, hold = 0.0f;
        int holdFor = 0, outputsSeen = -1;
    };
    void fillOutputs (Strip&);
    NebulaTideXProcessor& proc;
    juce::OwnedArray<Strip> strips;
};

//==============================================================================
class KeyStrip : public juce::Component
{
public:
    KeyStrip (NebulaTideXProcessor&, Host&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void tick();
    void step (int direction);
    void pressKey (int key);
    std::function<void()> onPadName;

private:
    void arm (int pad);                     // ready, without starting it
    void togglePad();
    juce::Rectangle<float> keyBounds (int) const;
    NebulaTideXProcessor& proc;
    Host& host;
    Btn prevBtn { "", Btn::Look::plain, Icon::prev }, nextBtn { "", Btn::Look::plain, Icon::next }, playBtn { "", Btn::Look::onTile, Icon::play };
    juce::Rectangle<int> padBox, nameBox, keysArea;
    int shownPad = 0, hover = -1, down = -1, downFor = 0;
    Drop drop { [this] { repaint (keysArea); } };
    Give give { [this] { repaint (keysArea); } };
    juce::String seen;
};

class Dock : public juce::Component
{
public:
    Dock (NebulaTideXProcessor&, Host&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void tick();
    std::function<void()> onLoopName;

private:
    NebulaTideXProcessor& proc;
    Host& host;
    Btn playBtn { "", Btn::Look::solid, Icon::play }, slower { "", Btn::Look::plain, Icon::minus }, faster { "", Btn::Look::plain, Icon::plus },
        lockBtn { "Tempo lock", Btn::Look::onTile, Icon::unlock }, tapBtn { "Tap", Btn::Look::onTile }, clickBtn { "Click", Btn::Look::onTile },
        countBtn { "Count in", Btn::Look::onTile }, stopBtn { "Stop all", Btn::Look::danger }, ownBtn { "", Btn::Look::plain };
    juce::Label bpm;
    Fader master { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Rectangle<int> loopBox, waveBox, masterBox, meterBox;
    juce::String title, detail, caption;
    float progress = 0.0f, level = 0.0f, pulse = 0.0f;
    Picture glow;
    juce::Colour glowColour;
    WavePtr wave;
    // The loop's shape, drawn quiet and lit once and kept; playing only uncovers it.
    struct { WavePtr wave; juce::Colour colour; float scale = 0.0f; Picture quiet, lit; } shape;
    void paintWave (juce::Graphics&);
    juce::Colour colour;
public:
    juce::Colour playingColour() const { return colour; }
private:
    bool slim = false;
};

// What the pages agree on about a sound.
juce::String transitionKind (const juce::String& name);          // "Risers", "Drops & impacts", ...
juce::Colour transitionColour (const juce::String& kind);
juce::String loopFamily (const ntx::LoopInfo&);                  // "African Praise", "Yours", ...
juce::String loopShortName (const ntx::LoopInfo&);               // "Loop 07"
juce::Colour loopColour (const juce::String& family);
juce::String tidyName (const juce::String&);                     // file names start with a capital
juce::String bpmText (double);                                   // 88, 154.2
juce::Colour padColour (juce::Colour authored);                  // bright enough to carry dark text
} // namespace ntxui
