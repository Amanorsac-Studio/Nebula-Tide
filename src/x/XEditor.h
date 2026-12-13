/*
  ==============================================================================
    Nebula Tide X - the window.

    Header (menu, logo, Pads | Loops | Scenes, view icons), a transport row
    (play, stop, tempo, click, count-in, pad picker, favourite), the key grid,
    the tiles of the chosen bank, the bank list, and a bottom panel with the
    mixer, loop playback and scenes.

    Everything else Nebula Tide 2 does stays one tap away: "Full Nebula Tide
    view" in the menu shows the complete V2 screen (Studio, setlists, sleep,
    every setting), which stays alive underneath so lock-screen controls,
    footswitches and the first-run sound install keep working.

    Landscape on phones: below 540 points tall the bank list folds into a row
    of chips above the tiles and the bottom panel gets shorter.
  ==============================================================================
*/
#pragma once

#include "XProcessor.h"
#include "../PluginEditor.h"

namespace ntxui
{
    namespace col
    {
        const juce::Colour bg       { 0xff0a0616 };
        const juce::Colour bg2      { 0xff160c2e };
        const juce::Colour panel    { 0xb31b1236 };
        const juce::Colour panelHi  { 0xcc251a48 };
        const juce::Colour border   { 0x40a78bfa };
        const juce::Colour text     { 0xffeee8ff };
        const juce::Colour dim      { 0xff9b8fc4 };
        const juce::Colour accent   { 0xff8b5cf6 };
        const juce::Colour accentHi { 0xffb794ff };
        const juce::Colour cyan     { 0xff38d9f5 };
        const juce::Colour magenta  { 0xffe24be0 };
        const juce::Colour orange   { 0xffff9a3c };
        const juce::Colour green    { 0xff4ade80 };
        const juce::Colour red      { 0xfff87171 };
        const juce::Colour amber    { 0xfffbbf24 };
    }

    enum class Icon { menu, grid, mixer, keyboard, gear, play, stop, prev, next, star, starOn, plus, minus,
                      repeat, list, click, dots, close, wave, countIn, folder, cart };

    void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float>, juce::Colour);
    void drawPanel (juce::Graphics&, juce::Rectangle<float>, float radius = 14.0f, bool hi = false);
    juce::Font font (float size, bool bold = false);

    // A round or rounded button that draws one icon, optionally lit.
    class IconButton : public juce::Button
    {
    public:
        IconButton (Icon i, juce::String tip = {}) : juce::Button (tip), icon (i) { setTooltip (tip); }
        Icon icon;
        bool round = false, filled = false, lit = false;
        juce::Colour tint = col::text;
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };

    // A rounded text chip: tempo presets, scenes, banks.
    class Chip : public juce::Button
    {
    public:
        explicit Chip (const juce::String& t = {}) : juce::Button (t) { setButtonText (t); }
        bool lit = false, dashed = false;
        juce::String sub;
        juce::Colour litColour = col::accent;
        float textSize = 14.0f;
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override { return font (12.0f); }
        juce::Font getPopupMenuFont() override { return font (15.0f); }
        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    };
}

//==============================================================================
class NebulaTideXEditor : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    explicit NebulaTideXEditor (NebulaTideXProcessor&);
    ~NebulaTideXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    // For screenshots and tests.
    enum class Tab { pads = 0, loops, scenes };
    enum class Bank { pads = 0, loops, fx, textures };
    enum class Bottom { mixer = 0, loop, scenes };
    void showTab (Tab);
    void showBottom (Bottom);
    void showFullView (bool);

private:
    void timerCallback() override;
    void layoutCompact (juce::Rectangle<int>);
    void layoutWide (juce::Rectangle<int>);
    void showMenu();
    void showTempoMenu();
    void showPadMenu();
    void showLoopMenu();
    void showBankMenu();
    void showSceneMenu (int scene);
    void showSettings (bool);
    void importLoopFile();
    void importForBank();
    void stepPad (int dir);
    void playPressed();
    void stopPressed();
    void selectBank (Bank);
    void refreshStrips();

    // tiles
    struct Tile { juce::String name, sub; juce::Colour colour; bool playing = false, selected = false, add = false, dim = false; int index = -1; };
    juce::Array<Tile> tiles;
    juce::Array<juce::Rectangle<float>> tileRects;
    int tilePage = 0, tilePages = 1, tilesPerPage = 7;
    void buildTiles();
    void tileTapped (const Tile&);
    void tileLongPress (const Tile&);
    void paintTiles (juce::Graphics&);
    void paintTileArt (juce::Graphics&, juce::Rectangle<float>, juce::Colour, int seed, bool playing);

    // keys
    juce::Rectangle<float> keyArea;
    juce::Rectangle<float> keyRect (int k) const;
    void paintKeys (juce::Graphics&);

    // bank list (wide layout)
    juce::Rectangle<float> bankArea;
    juce::Rectangle<float> bankRow (int i) const;
    void paintBanks (juce::Graphics&);

    // bottom panel
    juce::Rectangle<float> bottomArea, bottomContent, waveRect;
    juce::Rectangle<float> meterRect[NebulaTideXProcessor::numStrips + 1];
    float meterShown[NebulaTideXProcessor::numStrips + 1] {};   // falls back slowly so short clicks show
    void paintBottom (juce::Graphics&);
    void paintLoopPanel (juce::Graphics&);
    void paintMixer (juce::Graphics&);

    juce::Rectangle<float> headerArea, transportArea, tilesArea, logoArea, bpmBox, presetBox;

    NebulaTideXProcessor& proc;
    ntxui::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    Tab tab = Tab::pads;
    Bank bank = Bank::pads;
    Bottom bottom = Bottom::mixer;
    bool compact = false;
    float u = 1.0f;   // size unit: 1 at 1280 x 720

    ntxui::IconButton menuBtn { ntxui::Icon::menu, "Menu" }, gridBtn { ntxui::Icon::grid, "Pads" },
                      mixerBtn { ntxui::Icon::mixer, "Mixer" }, keysBtn { ntxui::Icon::keyboard, "On-screen keyboard" },
                      gearBtn { ntxui::Icon::gear, "Settings" };
    ntxui::Chip tabBtns[3];
    ntxui::IconButton playBtn { ntxui::Icon::play, "Play loop" }, stopBtn { ntxui::Icon::stop, "Stop everything" },
                      minusBtn { ntxui::Icon::minus, "Slower" }, plusBtn { ntxui::Icon::plus, "Faster" },
                      clickBtn { ntxui::Icon::click, "Metronome" }, countBtn { ntxui::Icon::countIn, "Count in one bar" },
                      prevBtn { ntxui::Icon::prev, "Previous pad" }, nextBtn { ntxui::Icon::next, "Next pad" },
                      starBtn { ntxui::Icon::star, "Favourite" },
                      pagePrev { ntxui::Icon::prev, "Previous page" }, pageNext { ntxui::Icon::next, "Next page" };
    ntxui::Chip tapBtn { "TAP" };
    ntxui::Chip bankChips[4];
    ntxui::IconButton bankMore { ntxui::Icon::dots, "More" };

    // bottom: tabs + loop panel
    ntxui::Chip bottomTabs[3];
    ntxui::IconButton loopPlayBtn { ntxui::Icon::play, "Play / stop loop" }, repeatBtn { ntxui::Icon::repeat, "Repeat" },
                      loopListBtn { ntxui::Icon::list, "Choose a loop" };
    ntxui::Chip sceneChips[NebulaTideXProcessor::numScenes];
    juce::OwnedArray<ntxui::Chip> tempoChips;
    ntxui::Chip halfBtn { "1/2x" }, doubleBtn { "2x" }, matchBtn { "Loop tempo" }, saveSceneBtn { "Save scene" };

    // mixer
    struct StripUI
    {
        juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
        ntxui::Chip mute { "M" }, solo { "S" };
        juce::ComboBox out;
        juce::Label name;
    };
    juce::OwnedArray<StripUI> stripUI;   // pads, loops, fx, click, master (last)

    NebulaLookAndFeel v2lnf;   // for the panels borrowed from V2
    std::unique_ptr<ZoneKeyboard> keyboard;
    bool keyboardShown = false, bottomShown = true;
    float phase = 0.0f;
    int viewPad = 0;
    std::unique_ptr<SettingsPanel> settings;
    ntxui::IconButton settingsClose { ntxui::Icon::close, "Close" };
    std::unique_ptr<NebulaTideEditor> fullView;   // the complete V2 screen
    ntxui::Chip backToX { "Back to Nebula Tide X" };
    std::unique_ptr<juce::FileChooser> chooser;

    // gestures
    int pressedTile = -1;
    juce::int64 pressStart = 0;
    bool longPressDone = false, draggingBpm = false;
    float bpmDragStartY = 0; double bpmDragStartValue = 0;
    int lastPresetCount = -1, lastLoopCount = -1;
    juce::String lastTileSignature;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaTideXEditor)
};
