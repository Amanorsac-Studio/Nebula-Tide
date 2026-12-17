/*
  ==============================================================================
    Nebula Tide X - the window.

    From top to bottom: the six pages (Transitions first), the page, the pad
    and its keys, and the transport. The last two never move, so stopping,
    changing key or changing tempo is the same reach on every page.

    From back to front: the light, the page, the glass, and the controls that
    sit on the glass. Pages of tiles fill the window and scroll under it.

    Whatever needs an answer (a name, a song's details, Settings, the Studio)
    opens as a sheet over the page rather than as a second window, which hosts
    and phones handle badly.

    Landscape phones: below 540 points tall or 760 wide everything tightens
    (isCompact) and the keys and the transport share one piece of glass, but
    nothing is moved elsewhere.
  ==============================================================================
*/
#pragma once

#include "XPages.h"
#include "XAudio.h"
#include "XLicence.h"
#include "../PluginEditor.h"

namespace ntxui
{
// A panel over a dimmed page. Tapping outside or Esc closes it.
class Sheet : public juce::Component
{
public:
    // Plain sheets get a title and a way to close; the others bring their own.
    Sheet (const juce::String& title, std::unique_ptr<juce::Component> content, int width, int height, bool ownCard,
           std::function<juce::Image()> takeCopy);
    void growFrom (juce::Point<int>);
    void remake();                  // after a change of glass
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onClose;
    std::unique_ptr<juce::Component> content;

private:
    juce::String title;
    int w, h;
    bool ownCard;
    juce::Rectangle<int> card;
    std::function<juce::Image()> takeCopy;      // what is behind, soft
    Lens lens;
    juce::Point<int> origin;
    Spring grow { 1.0f, 300.0f, 26.0f, [this] { growing(); } };
    void growing();
    juce::AffineTransform shape() const;
    Btn closeBtn { "", Btn::Look::plain, Icon::close };
};

// Everything a song in the setlist remembers.
class SongForm : public juce::Component
{
public:
    SongForm (NebulaTideXProcessor&, xset::Song, bool isNew);
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void (xset::Song)> onSave;
    std::function<void()> onCancel;
    static constexpr int idealHeight = 470;
    juce::TextEditor title;

private:
    xset::Song read() const;
    void update();
    NebulaTideXProcessor& proc;
    xset::Song song;
    juce::ComboBox pad, key, blendPad, loop, texture;
    juce::StringArray padNames, loopNames, textureNames;      // by combo id - 2; kept even if the file has gone
    Chips tempo;
    juce::TextEditor bpm;
    juce::ToggleButton starts { "Start the loop with the song" };
    Btn save, cancel { "Cancel", Btn::Look::onTile };
    struct Row { juce::String name; juce::Rectangle<int> area; };
    std::vector<Row> rows;
};
} // namespace ntxui

//==============================================================================
class NebulaTideXEditor : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          public ntxui::Host,
                          private juce::KeyListener,
                          private juce::Timer
{
public:
    explicit NebulaTideXEditor (NebulaTideXProcessor&);
    ~NebulaTideXEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    enum PageId { transitions = 0, loops, pads, textures, setlist, mixer, numPages };
    void showPage (int);
    ntxui::AudioGuard audioGuard;
    xline::DragOut out;                         // what is on its way to a DAW

private:
    void timerCallback() override;
    void refreshAll();

    // Host
    void say (const juce::String&, bool bad) override;
    void ask (const juce::String&, const juce::String&, const juce::String&, std::function<void (juce::String)>) override;
    void confirm (const juce::String&, const juce::String&, const juce::String&, std::function<void()>) override;
    void editSong (int index) override;
    void openStudio() override;
    void browseFor (int kind) override;
    void menu (juce::PopupMenu&, juce::Rectangle<int>, std::function<void (int)>) override;
    bool isCompact() const override { return compact; }
    void learn (juce::Array<int>, juce::Component&) override;
    void listen (int action) override;
    bool canDragOut() const override;
    void dragSound (xnotes::Kind, int index, juce::Component& from, Out) override;
    void dragClip (const xline::Clip&, const juce::String& key, bool eachPart, juce::Component& from, bool file) override;
    void openDaw();

    void openSettings();
    void openAbout();
    void openLicence();
    void deactivate();
    void followLicence();                       // the key screen comes and goes with the lock
    void openSleep (bool);
    void moreMenu();
    // The window: only in the app; in a DAW the host has the last word.
    juce::DocumentWindow* window() const;
    using juce::AudioProcessorEditor::keyPressed;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    juce::Component::SafePointer<juce::Component> listeningTo;      // the window, for keys pressed while it has the focus itself
    void dressWindow();                         // the system's own frame, dark
    void sizeMenu();
    void sizeTo (int w, int h);
    void scaleTo (int percent);
    void setFullScreen (bool);
    bool isFull() const;                        // maximised counts
    void shine (bool everything);               // moves the light, and what the glass shows of it
    void drawBehind (juce::Graphics&, bool withSheet);
    juce::Image softWindow (bool withSheet, int blur);
    void restyle();
    void openSheet (const juce::String& title, std::unique_ptr<juce::Component>, int w, int h, bool ownCard);
    void closeSheet();
    void addFiles (const juce::Array<juce::File>&, int kind);

    NebulaTideXProcessor& proc;
    ntxui::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 700 };

    // The light, and the glass that floats over the page
    ntxui::Backdrop backdrop;
    ntxui::GlassPane navPane, toolsPane, keysPane, dockPane, pianoPane;
    struct Edges : public juce::Component       // where tiles fade out under the glass
    {
        void paint (juce::Graphics&) override;
        int top = 0, bottom = 0, logoX = 0, logoHeight = 0;
        float above = 0.0f, below = 0.0f;
        bool name = false;
    } edges;
    double tide = 0.0, lastShine = 0.0;
    float padLight = 0.0f, loopLight = 0.0f, level = 0.0f, keyX = 0.5f;
    int ticks = 0, lastStamp = -1;

    ntxui::Chips nav;
    ntxui::Btn keysBtn { "", ntxui::Btn::Look::plain, ntxui::Icon::keyboard }, gearBtn { "", ntxui::Btn::Look::plain, ntxui::Icon::gear },
               moreBtn { "", ntxui::Btn::Look::plain, ntxui::Icon::dots },
               dawBtn { "", ntxui::Btn::Look::plain, ntxui::Icon::timeline };
    std::unique_ptr<ntxui::Page> pages[numPages];
    ntxui::KeyStrip keyStrip;
    ntxui::Dock dock;
    ZoneKeyboard keyboard;
    std::unique_ptr<ntxui::Sheet> sheet;
    std::unique_ptr<SleepView> sleep;
    std::unique_ptr<ntxui::KeyScreen> keyScreen;     // while locked
    ntxui::Btn trial { "", ntxui::Btn::Look::soft };
    bool warned = false;
    std::unique_ptr<NebulaTideEditor> phoneView;     // phones: lock screen and the first-run sound install
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> pageArea;
    int page = -1, padCount = -1, learning = -1;
    juce::Array<juce::MidiDeviceInfo> midiSeen;
    bool settled = false;                       // the first size has been chosen; later ones are remembered
    bool compact = false, dragOver = false, closing = false;

    struct Toast : public juce::Component
    {
        void paint (juce::Graphics&) override;
        juce::String text;
        bool bad = false;
        int left = 0;                                // ticks
    } toast;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaTideXEditor)
};
