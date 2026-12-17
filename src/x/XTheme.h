/*
  ==============================================================================
    Nebula Tide X - colours, type, icons and the controls every page shares.

    The rule behind the colours: the app itself is dark and quiet, each kind of
    sound has one colour, and that colour only fills something that is
    sounding. Violet means "chosen" or "switched on" and nothing else.
  ==============================================================================
*/
#pragma once

#include "XWave.h"
#include "XGlass.h"

namespace ntxui
{
namespace col
{
    const juce::Colour bg     { 0xff08070d };   // behind everything
    const juce::Colour bar    { 0xff131119 };   // header and transport
    const juce::Colour tile   { 0xff1a1822 };   // tiles, rows, chips
    const juce::Colour tileHi { 0xff282435 };   // controls that sit on a tile; hover
    const juce::Colour key    { 0xff1f1c29 };
    const juce::Colour line   { 0xff35304a };
    const juce::Colour text   { 0xfff3f1f8 };
    const juce::Colour dim    { 0xffbdb8cd };
    const juce::Colour ink    { 0xff0f0d15 };   // text on a lit colour
    const juce::Colour accent { 0xffa78bfa };

    const juce::Colour cyan   { 0xff4cc9f0 };
    const juce::Colour orange { 0xffff8a4c };
    const juce::Colour pink   { 0xfff07ac0 };
    const juce::Colour yellow { 0xfff7c948 };
    const juce::Colour green  { 0xff4fd8a4 };
    const juce::Colour lime   { 0xff8fd14f };
    const juce::Colour violet { 0xffb69cff };
    const juce::Colour red    { 0xffff6b81 };
}

enum class Weight { regular, medium, semibold, bold };
// Size is the size a designer would write down, not the line height.
juce::Font font (float size, Weight w = Weight::medium);

// "SHOW TOUR" -> "Show tour", for the panels shared with Nebula Tide 2.
juce::String calm (const juce::String&);

enum class Icon { none, dots, gear, keyboard, play, stop, prev, next, up, down, star, starOn, plus, minus,
                  lock, unlock, repeat, close, check, speaker, window, grip, timeline };
void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float>, juce::Colour);
void drawLogo (juce::Graphics&, juce::Rectangle<float>);
// The real shape: lowest to highest sample round the centre line, joined into one
// filled outline, with the RMS level inside it.
void drawWave (juce::Graphics&, const Wave&, juce::Rectangle<float>, juce::Colour edge, juce::Colour body);
void drawPlayhead (juce::Graphics&, float x, juce::Rectangle<float> wave);

// Every button in the app.
class Btn : public juce::Button
{
public:
    enum class Look { plain, soft, onTile, solid, accent, danger };   // quietest to loudest
    Btn (const juce::String& text, Look l = Look::soft, Icon i = Icon::none)
        : juce::Button (text), look (l), icon (i) { setButtonText (text); setWantsKeyboardFocus (false); }
    Look look;
    Icon icon;
    bool lit = false;
    float textSize = 14.0f, radius = -1.0f, iconSize = 20.0f;    // a radius below 0 is fully round
    juce::Colour litColour = col::accent;
    void set (bool on, const juce::String& text = {});     // repaints only on a change
    int  idealWidth() const;
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void buttonStateChanged() override;
    std::function<void()> onMenu;                                // right-click; without one, a right-click does nothing

protected:
    void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Button::mouseDown (e); else if (onMenu) onMenu(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Button::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) juce::Button::mouseUp (e); }

private:
    Give give { [this] { repaint(); } };
};

// Every slider that a controller can be given.
class Fader : public juce::Slider
{
public:
    using juce::Slider::Slider;
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseDown (e); else if (onMenu) onMenu(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) juce::Slider::mouseUp (e); }
};

// A row of choices, one of them on. Slides sideways when it does not fit.
class Chips : public juce::Component
{
public:
    struct Chip { juce::String text; juce::Colour dot; int count = -1; };
    void setChips (const juce::Array<Chip>&);
    void setChips (std::initializer_list<Chip> l) { juce::Array<Chip> a; for (auto& c : l) a.add (c); setChips (a); }
    const juce::Array<Chip>& getChips() const { return chips; }
    int selected = 0;
    bool showCounts = true;        // dropped when the row is too long
    bool tight = false;            // less room around the words
    juce::Colour back { 0x8c1c1927 }; // behind a joined control
    float pad = 24.0f;             // room around the words of a joined control
    bool segmented = false;        // one joined control instead of separate chips
    std::function<void (int)> onChoose;
    int idealWidth() const;
    void reveal();                 // scrolls the chosen one into view

    void paint (juce::Graphics&) override;
    void resized() override { slide (0.0f); reveal(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    juce::Rectangle<float> chipBounds (int) const;
    float widthOf (int) const;
    float gap() const { return segmented ? 0.0f : (tight ? 2.0f : 6.0f); }
    int at (juce::Point<float>) const;
    void slide (float by);
    juce::Array<Chip> chips;
    float offset = 0.0f, dragStart = 0.0f;
    int hover = -1;
    Drop drop { [this] { repaint(); } };
};

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    int  getSliderThumbRadius (juce::Slider& s) override { return s.isHorizontal() ? 14 : 11; }
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14.0f); }
    juce::Font getPopupMenuFont() override { return font (15.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void preparePopupMenuWindow (juce::Component&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    // Set by the window: a soft copy of all of it, taken just before a menu opens.
    std::function<juce::Image()> takeCopy;
    void menuOpening (juce::Component* window, juce::Rectangle<int> from);      // `from` is in the window
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool separator, bool active, bool highlighted, bool ticked,
                            bool hasSubMenu, const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void getIdealPopupMenuItemSize (const juce::String&, bool separator, int standardHeight, int& w, int& h) override;
    int  getPopupMenuBorderSize() override { return 6; }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool vertical, int start, int size, bool over, bool down) override;
    int  getDefaultScrollbarWidth() override { return 8; }
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    juce::Button* createDocumentWindowButton (int type) override;
    void drawDocumentWindowTitleBar (juce::DocumentWindow&, juce::Graphics&, int, int, int, int, const juce::Image*, bool) override;

private:
    juce::Component::SafePointer<juce::Component> menuWindow, menuParent;
    juce::Rectangle<int> menuFrom;
    juce::Image menuCopy;
    Lens menuLens;
    Spring menuGrow { 1.0f, 330.0f, 24.0f, [this] { growMenu(); } };
    void growMenu();
};
} // namespace ntxui
