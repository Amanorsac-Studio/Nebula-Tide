/*
  ==============================================================================
    Nebula Tide X - the window. See XEditor.h.
  ==============================================================================
*/
#include "XEditor.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

using namespace ntxui;

//==============================================================================
namespace ntxui
{
juce::Font font (float size, bool bold)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius, bool hi)
{
    g.setColour (hi ? col::panelHi : col::panel);
    g.fillRoundedRectangle (r, radius);
    g.setColour (col::border);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r, juce::Colour c)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    auto b = r.withSizeKeepingCentre (s, s);
    const float t = juce::jmax (1.4f, s * 0.09f);
    juce::PathStrokeType stroke (t, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (c);
    juce::Path p;
    auto X = [&] (float f) { return b.getX() + f * s; };
    auto Y = [&] (float f) { return b.getY() + f * s; };

    switch (icon)
    {
        case Icon::menu:
            for (float y : { 0.28f, 0.5f, 0.72f }) { p.startNewSubPath (X (0.18f), Y (y)); p.lineTo (X (0.82f), Y (y)); }
            g.strokePath (p, stroke); break;
        case Icon::grid:
            for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j)
                g.drawRoundedRectangle (X (0.2f + i * 0.33f), Y (0.2f + j * 0.33f), s * 0.27f, s * 0.27f, s * 0.05f, t);
            break;
        case Icon::mixer:
            for (int i = 0; i < 3; ++i)
            {
                const float x = X (0.25f + i * 0.25f), k = Y (i == 1 ? 0.35f : (i == 0 ? 0.62f : 0.5f));
                p.startNewSubPath (x, Y (0.18f)); p.lineTo (x, Y (0.82f));
                g.fillRoundedRectangle (x - s * 0.08f, k - s * 0.05f, s * 0.16f, s * 0.1f, s * 0.03f);
            }
            g.strokePath (p, juce::PathStrokeType (t * 0.7f)); break;
        case Icon::keyboard:
        {
            auto k = juce::Rectangle<float> (X (0.12f), Y (0.28f), s * 0.76f, s * 0.44f);
            g.drawRoundedRectangle (k, s * 0.05f, t);
            for (int i = 1; i < 4; ++i) { p.startNewSubPath (k.getX() + k.getWidth() * i / 4.0f, k.getY()); p.lineTo (k.getX() + k.getWidth() * i / 4.0f, k.getBottom()); }
            g.strokePath (p, juce::PathStrokeType (t * 0.6f));
            for (int i = 0; i < 3; ++i) g.fillRect (k.getX() + k.getWidth() * (i + 0.72f) / 4.0f, k.getY(), k.getWidth() * 0.12f, k.getHeight() * 0.55f);
            break;
        }
        case Icon::gear:
        {
            const auto cc = b.getCentre();
            for (int i = 0; i < 8; ++i)
            {
                const float a = i * juce::MathConstants<float>::twoPi / 8.0f;
                p.startNewSubPath (cc.x + std::cos (a) * s * 0.26f, cc.y + std::sin (a) * s * 0.26f);
                p.lineTo (cc.x + std::cos (a) * s * 0.38f, cc.y + std::sin (a) * s * 0.38f);
            }
            g.strokePath (p, juce::PathStrokeType (t * 1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawEllipse (juce::Rectangle<float> (s * 0.5f, s * 0.5f).withCentre (cc), t);
            g.drawEllipse (juce::Rectangle<float> (s * 0.18f, s * 0.18f).withCentre (cc), t);
            break;
        }
        case Icon::play:
            p.addTriangle (X (0.34f), Y (0.24f), X (0.34f), Y (0.76f), X (0.78f), Y (0.5f));
            g.fillPath (p); break;
        case Icon::stop:
            g.fillRoundedRectangle (X (0.28f), Y (0.28f), s * 0.44f, s * 0.44f, s * 0.06f); break;
        case Icon::prev:
            p.startNewSubPath (X (0.6f), Y (0.25f)); p.lineTo (X (0.36f), Y (0.5f)); p.lineTo (X (0.6f), Y (0.75f));
            g.strokePath (p, stroke); break;
        case Icon::next:
            p.startNewSubPath (X (0.4f), Y (0.25f)); p.lineTo (X (0.64f), Y (0.5f)); p.lineTo (X (0.4f), Y (0.75f));
            g.strokePath (p, stroke); break;
        case Icon::star: case Icon::starOn:
            p.addStar (b.getCentre(), 5, s * 0.17f, s * 0.38f, 0.0f);
            if (icon == Icon::starOn) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (t * 0.8f, juce::PathStrokeType::curved));
            break;
        case Icon::plus:
            p.startNewSubPath (X (0.5f), Y (0.24f)); p.lineTo (X (0.5f), Y (0.76f));
            p.startNewSubPath (X (0.24f), Y (0.5f)); p.lineTo (X (0.76f), Y (0.5f));
            g.strokePath (p, stroke); break;
        case Icon::minus:
            p.startNewSubPath (X (0.24f), Y (0.5f)); p.lineTo (X (0.76f), Y (0.5f));
            g.strokePath (p, stroke); break;
        case Icon::close:
            p.startNewSubPath (X (0.28f), Y (0.28f)); p.lineTo (X (0.72f), Y (0.72f));
            p.startNewSubPath (X (0.72f), Y (0.28f)); p.lineTo (X (0.28f), Y (0.72f));
            g.strokePath (p, stroke); break;
        case Icon::repeat:
            p.addCentredArc (X (0.5f), Y (0.5f), s * 0.28f, s * 0.22f, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.2f, true);
            g.strokePath (p, stroke);
            {
                juce::Path a; a.addTriangle (X (0.62f), Y (0.2f), X (0.62f), Y (0.36f), X (0.76f), Y (0.28f));
                g.fillPath (a);
            }
            break;
        case Icon::list:
            for (float y : { 0.3f, 0.5f, 0.7f })
            {
                g.fillEllipse (X (0.18f), Y (y) - s * 0.04f, s * 0.08f, s * 0.08f);
                p.startNewSubPath (X (0.36f), Y (y)); p.lineTo (X (0.82f), Y (y));
            }
            g.strokePath (p, stroke); break;
        case Icon::click:
        {
            p.startNewSubPath (X (0.3f), Y (0.82f)); p.lineTo (X (0.42f), Y (0.18f)); p.lineTo (X (0.58f), Y (0.18f));
            p.lineTo (X (0.7f), Y (0.82f)); p.closeSubPath();
            g.strokePath (p, juce::PathStrokeType (t, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path n; n.startNewSubPath (X (0.5f), Y (0.68f)); n.lineTo (X (0.66f), Y (0.3f));
            g.strokePath (n, stroke);
            break;
        }
        case Icon::countIn:
            g.setFont (font (s * 0.46f, true));
            g.drawText ("1234", b.reduced (0, s * 0.2f).toNearestInt(), juce::Justification::centred);
            g.drawLine (X (0.15f), Y (0.76f), X (0.85f), Y (0.76f), t * 0.7f);
            break;
        case Icon::dots:
            for (float x : { 0.28f, 0.5f, 0.72f }) g.fillEllipse (X (x) - s * 0.05f, Y (0.5f) - s * 0.05f, s * 0.1f, s * 0.1f);
            break;
        case Icon::wave:
        {
            for (int k = 0; k < 3; ++k)
            {
                juce::Path w;
                for (int i = 0; i <= 24; ++i)
                {
                    const float f = i / 24.0f;
                    const float y = Y (0.5f) + std::sin (f * 6.28f * 1.25f + k * 0.9f) * s * (0.2f - k * 0.05f);
                    if (i == 0) w.startNewSubPath (X (0.06f + f * 0.88f), y); else w.lineTo (X (0.06f + f * 0.88f), y);
                }
                g.setColour (k == 0 ? col::cyan : (k == 1 ? col::accentHi : col::magenta));
                g.strokePath (w, juce::PathStrokeType (t * (k == 0 ? 1.0f : 0.7f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            break;
        }
        case Icon::folder:
            p.startNewSubPath (X (0.14f), Y (0.3f)); p.lineTo (X (0.4f), Y (0.3f)); p.lineTo (X (0.47f), Y (0.38f));
            p.lineTo (X (0.86f), Y (0.38f)); p.lineTo (X (0.86f), Y (0.74f)); p.lineTo (X (0.14f), Y (0.74f)); p.closeSubPath();
            g.strokePath (p, stroke); break;
        case Icon::cart:
            p.startNewSubPath (X (0.12f), Y (0.24f)); p.lineTo (X (0.26f), Y (0.24f)); p.lineTo (X (0.36f), Y (0.64f));
            p.lineTo (X (0.78f), Y (0.64f)); p.lineTo (X (0.86f), Y (0.34f)); p.lineTo (X (0.3f), Y (0.34f));
            g.strokePath (p, stroke);
            g.fillEllipse (X (0.36f), Y (0.72f), s * 0.1f, s * 0.1f);
            g.fillEllipse (X (0.68f), Y (0.72f), s * 0.1f, s * 0.1f);
            break;
    }
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = lit || getToggleState();
    if (round || filled)
    {
        auto c = round ? r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight())) : r;
        if (filled || on)
        {
            juce::ColourGradient gr (col::accentHi, c.getX(), c.getY(), col::accent.darker (0.3f), c.getRight(), c.getBottom(), false);
            g.setGradientFill (gr);
        }
        else g.setColour (col::panelHi);
        if (round) g.fillEllipse (c); else g.fillRoundedRectangle (c, c.getHeight() * 0.28f);
        g.setColour ((filled || on) ? col::accentHi.withAlpha (0.8f) : col::border);
        if (round) g.drawEllipse (c.reduced (0.5f), 1.0f); else g.drawRoundedRectangle (c.reduced (0.5f), c.getHeight() * 0.28f, 1.0f);
        if (filled || on) ui::drawBloom (g, c.getCentre(), c.getWidth() * 0.9f, col::accent, 0.25f);
        r = c;
    }
    else if (on)
    {
        g.setColour (col::accent.withAlpha (0.28f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.28f);
    }
    if (over || down)
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.14f : 0.07f));
        if (round) g.fillEllipse (r); else g.fillRoundedRectangle (r, r.getHeight() * 0.28f);
    }
    auto c = isEnabled() ? ((on && ! round && ! filled) ? col::accentHi : tint) : col::dim.withAlpha (0.4f);
    drawIcon (g, icon, r.reduced (juce::jmin (r.getWidth(), r.getHeight()) * (round ? 0.22f : 0.18f)), c);
}

void Chip::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float rad = juce::jmin (r.getHeight() * 0.5f, 10.0f);
    const bool on = lit || getToggleState();
    if (on)
    {
        juce::ColourGradient gr (litColour.brighter (0.25f), r.getX(), r.getY(), litColour.darker (0.25f), r.getRight(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, rad);
    }
    else
    {
        g.setColour (col::panelHi.withAlpha (0.7f));
        g.fillRoundedRectangle (r, rad);
    }
    if (dashed)
    {
        juce::Path p; p.addRoundedRectangle (r.reduced (0.5f), rad);
        juce::Path d; const float dash[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (d, p, dash, 2);
        g.setColour (col::dim); g.fillPath (d);
    }
    else
    {
        g.setColour (on ? litColour.brighter (0.4f).withAlpha (0.7f) : col::border);
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }
    if (over || down) { g.setColour (juce::Colours::white.withAlpha (down ? 0.12f : 0.06f)); g.fillRoundedRectangle (r, rad); }

    g.setColour (isEnabled() ? (on ? juce::Colours::white : col::text) : col::dim.withAlpha (0.5f));
    if (sub.isNotEmpty() && r.getHeight() > textSize * 2.2f)
    {
        auto top = r.withTrimmedBottom (r.getHeight() * 0.42f);
        g.setFont (font (textSize, true));
        g.drawFittedText (getButtonText(), top.toNearestInt().reduced (4, 0), juce::Justification::centredBottom, 1);
        g.setColour (on ? juce::Colours::white.withAlpha (0.8f) : col::dim);
        g.setFont (font (textSize * 0.78f));
        g.drawFittedText (sub, r.withTrimmedTop (r.getHeight() * 0.58f).toNearestInt().reduced (4, 0), juce::Justification::centredTop, 1);
    }
    else
    {
        g.setFont (font (textSize, on));
        g.drawFittedText (getButtonText(), r.toNearestInt().reduced (juce::jmin (6, getWidth() / 8), 0), juce::Justification::centred, 1, 0.7f);
    }
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, col::bg2);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.5f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, col::dim);
    setColour (juce::ComboBox::backgroundColourId, col::panelHi);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::outlineColourId, col::border);
    setColour (juce::ComboBox::arrowColourId, col::dim);
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::TooltipWindow::backgroundColourId, col::bg2);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::TooltipWindow::outlineColourId, col::border);
    setColour (juce::AlertWindow::backgroundColourId, col::bg2);
    setColour (juce::AlertWindow::textColourId, col::text);
    setColour (juce::AlertWindow::outlineColourId, col::border);
    setColour (juce::TextEditor::backgroundColourId, col::bg);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::border);
    setColour (juce::TextButton::buttonColourId, col::panelHi);
    setColour (juce::TextButton::textColourOffId, col::text);
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    const bool vertical = style == juce::Slider::LinearVertical;
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float tw = juce::jlimit (3.0f, 6.0f, (vertical ? r.getWidth() : r.getHeight()) * 0.18f);
    auto track = vertical ? r.withSizeKeepingCentre (tw, r.getHeight()) : r.withSizeKeepingCentre (r.getWidth(), tw);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (track, tw * 0.5f);
    auto fill = vertical ? track.withTop (pos) : track.withRight (pos);
    const auto c = s.findColour (juce::Slider::trackColourId, true);
    juce::ColourGradient gr (c.brighter (0.3f), fill.getX(), fill.getY(), c.darker (0.2f), fill.getRight(), fill.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (fill, tw * 0.5f);
    const float kw = vertical ? juce::jmin (r.getWidth() * 0.9f, 26.0f) : 14.0f;
    const float kh = vertical ? 12.0f : juce::jmin (r.getHeight() * 0.9f, 22.0f);
    auto knob = vertical ? juce::Rectangle<float> (kw, kh).withCentre ({ r.getCentreX(), pos })
                         : juce::Rectangle<float> (kw, kh).withCentre ({ pos, r.getCentreY() });
    g.setColour (juce::Colour (0xffe9e4ff));
    g.fillRoundedRectangle (knob, 3.0f);
    g.setColour (c.withAlpha (0.9f));
    if (vertical) g.drawLine (knob.getX() + 4, knob.getCentreY(), knob.getRight() - 4, knob.getCentreY(), 1.5f);
    else          g.drawLine (knob.getCentreX(), knob.getY() + 4, knob.getCentreX(), knob.getBottom() - 4, 1.5f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (col::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path p;
    const float cx = (float) w - 10.0f, cy = h * 0.5f;
    p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
    g.setColour (col::dim);
    g.fillPath (p);
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::bg2);
    g.setColour (col::border);
    g.drawRect (0, 0, w, h);
}
} // namespace ntxui

//==============================================================================
namespace
{
    // C Db D / Eb E F / Gb G Ab / A Bb B
    juce::Colour colourForName (const juce::String& s)
    {
        static const juce::Colour pal[] = { col::accent, col::cyan, col::magenta, col::orange, juce::Colour (0xff4f7dff),
                                            juce::Colour (0xff2fd4a3), juce::Colour (0xffff5f8a), juce::Colour (0xff9d7bff) };
        return pal[(unsigned) s.hashCode() % (sizeof (pal) / sizeof (pal[0]))];
    }

    juce::String mmss (double seconds)
    {
        const int t = (int) std::floor (juce::jmax (0.0, seconds));
        return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
    }

    const juce::String audioPatterns = "*.wav;*.aif;*.aiff;*.ogg;*.mp3;*.flac;*.m4a;*.caf";

    bool isMobile()
    {
       #if JUCE_IOS || JUCE_ANDROID
        return true;
       #else
        return false;
       #endif
    }
}

//==============================================================================
NebulaTideXEditor::NebulaTideXEditor (NebulaTideXProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (true);

    for (auto* b : { &menuBtn, &gridBtn, &mixerBtn, &keysBtn, &gearBtn })
        addAndMakeVisible (*b);
    menuBtn.onClick  = [this] { showMenu(); };
    gridBtn.onClick  = [this] { showTab (Tab::pads); };
    mixerBtn.onClick = [this]
    {
        if (compact && bottomShown && bottom == Bottom::mixer && ! keyboardShown) bottomShown = false;
        else { bottomShown = true; keyboardShown = false; showBottom (Bottom::mixer); }
        resized();
    };
    keysBtn.onClick  = [this] { keyboardShown = ! keyboardShown; if (keyboardShown) bottomShown = true; resized(); };
    gearBtn.onClick  = [this] { showSettings (settings == nullptr || ! settings->isVisible()); };

    const char* tabNames[] = { "Pads", "Loops", "Scenes" };
    for (int i = 0; i < 3; ++i)
    {
        tabBtns[i].setButtonText (tabNames[i]);
        tabBtns[i].onClick = [this, i] { showTab ((Tab) i); };
        addAndMakeVisible (tabBtns[i]);
    }

    playBtn.filled = true; playBtn.round = true;
    stopBtn.round = true;
    for (auto* b : { &playBtn, &stopBtn, &minusBtn, &plusBtn, &clickBtn, &countBtn, &prevBtn, &nextBtn, &starBtn, &pagePrev, &pageNext })
        addAndMakeVisible (*b);
    addAndMakeVisible (tapBtn);
    playBtn.onClick = [this] { playPressed(); };
    stopBtn.onClick = [this] { stopPressed(); };
    minusBtn.setRepeatSpeed (420, 70); plusBtn.setRepeatSpeed (420, 70);
    minusBtn.onClick = [this] { proc.nudgeTempo (-1.0); repaint(); };
    plusBtn.onClick  = [this] { proc.nudgeTempo (+1.0); repaint(); };
    tapBtn.onClick   = [this] { proc.tapTempo(); repaint(); };
    clickBtn.onClick = [this] { proc.setClickOn (! proc.getClickOn()); };
    countBtn.onClick = [this] { proc.countIn.store (! proc.countIn.load()); };
    prevBtn.onClick  = [this] { stepPad (-1); };
    nextBtn.onClick  = [this] { stepPad (+1); };
    starBtn.onClick  = [this]
    {
        const auto& ps = proc.getPresets();
        if (juce::isPositiveAndBelow (viewPad, ps.size())) proc.toggleFavourite (ps.getReference (viewPad).name);
        lastTileSignature.clear();
    };
    pagePrev.onClick = [this] { tilePage = juce::jmax (0, tilePage - 1); repaint(); };
    pageNext.onClick = [this] { tilePage = juce::jmin (tilePages - 1, tilePage + 1); repaint(); };

    const char* bankNames[] = { "Pads", "Loops", "FX", "Textures" };
    for (int i = 0; i < 4; ++i)
    {
        bankChips[i].setButtonText (bankNames[i]);
        bankChips[i].textSize = 12.5f;
        bankChips[i].onClick = [this, i] { selectBank ((Bank) i); };
        addChildComponent (bankChips[i]);
    }
    addAndMakeVisible (bankMore);
    bankMore.onClick = [this] { showBankMenu(); };

    const char* bottomNames[] = { "Mixer", "Loop Playback", "Scenes" };
    for (int i = 0; i < 3; ++i)
    {
        bottomTabs[i].setButtonText (bottomNames[i]);
        bottomTabs[i].textSize = 13.0f;
        bottomTabs[i].onClick = [this, i] { showBottom ((Bottom) i); };
        addAndMakeVisible (bottomTabs[i]);
    }

    loopPlayBtn.round = true; loopPlayBtn.filled = true;
    for (auto* b : { &loopPlayBtn, &repeatBtn, &loopListBtn }) addChildComponent (*b);
    loopPlayBtn.onClick = [this] { proc.toggleLoop(); };
    repeatBtn.onClick   = [this] { proc.setLoopRepeat (! proc.getLoopRepeat()); };
    loopListBtn.onClick = [this] { showLoopMenu(); };

    for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
    {
        sceneChips[i].textSize = 12.5f;
        sceneChips[i].litColour = col::cyan.darker (0.35f);
        sceneChips[i].onClick = [this, i]
        {
            if (proc.getScene (i).saved) proc.recallScene (i);
            else { proc.saveScene (i); }
            lastTileSignature.clear();
            repaint();
        };
        addChildComponent (sceneChips[i]);
    }
    for (int bpm : { 68, 72, 80, 100, 120, 129, 140 })
    {
        auto* c = tempoChips.add (new Chip (juce::String (bpm)));
        c->textSize = 12.5f;
        c->onClick = [this, bpm] { proc.setTempo (bpm); repaint(); };
        addChildComponent (c);
    }
    for (auto* c : { &halfBtn, &doubleBtn, &matchBtn, &saveSceneBtn }) { c->textSize = 12.5f; addChildComponent (*c); }
    halfBtn.onClick   = [this] { proc.halfTime(); repaint(); };
    doubleBtn.onClick = [this] { proc.doubleTime(); repaint(); };
    matchBtn.onClick  = [this] { proc.matchLoopTempo(); repaint(); };
    saveSceneBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Save what is playing now as");
        for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
            m.addItem (i + 1, proc.getScene (i).name + (proc.getScene (i).saved ? "  (replace)" : ""));
        m.setLookAndFeel (&lnf);
        // named first: MSVC misreads `this` in an init-capture nested inside another lambda
        juce::Component::SafePointer<NebulaTideXEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&saveSceneBtn),
                         [safe] (int r)
                         { if (safe != nullptr && r > 0) { safe->proc.saveScene (r - 1); safe->repaint(); } });
    };

    // mixer strips: pads, loops, fx, click, master
    for (int s = 0; s <= NebulaTideXProcessor::numStrips; ++s)
    {
        auto* st = stripUI.add (new StripUI());
        const bool master = s == NebulaTideXProcessor::numStrips;
        st->name.setText (master ? "Master" : NebulaTideXProcessor::stripName (s), juce::dontSendNotification);
        st->name.setJustificationType (juce::Justification::centred);
        st->name.setFont (font (12.5f, true));
        st->fader.setRange (0.0, 1.25, 0.001);
        st->fader.setSkewFactor (0.7);
        st->fader.setDoubleClickReturnValue (true, master ? 1.0 : 0.8);
        st->fader.setColour (juce::Slider::trackColourId, master ? col::cyan : (s == 0 ? col::accent : (s == 1 ? col::magenta : (s == 2 ? col::orange : col::green))));
        st->fader.setValue (master ? proc.masterGain.load() : proc.getStripGain (s), juce::dontSendNotification);
        st->fader.onValueChange = [this, s, master, st]
        {
            if (master) proc.masterGain.store ((float) st->fader.getValue());
            else        proc.setStripGain (s, (float) st->fader.getValue());
        };
        addChildComponent (st->fader);
        addChildComponent (st->name);
        if (! master)
        {
            st->mute.litColour = col::red.darker (0.3f);
            st->solo.litColour = col::amber.darker (0.35f);
            st->mute.textSize = st->solo.textSize = 11.5f;
            st->mute.onClick = [this, s] { auto& x = proc.strips[s].mute; x.store (! x.load()); };
            st->solo.onClick = [this, s] { auto& x = proc.strips[s].solo; x.store (! x.load()); };
            for (int o = 0; o < NebulaTideXProcessor::numOutputs; ++o)
                st->out.addItem (NebulaTideXProcessor::outputName (o), o + 1);
            st->out.setSelectedId (proc.strips[s].output.load() + 1, juce::dontSendNotification);
            st->out.setTooltip ("Which output this strip plays from. Outputs 3-10 need a multi-output interface or host routing.");
            st->out.onChange = [this, s, st] { proc.strips[s].output.store (st->out.getSelectedId() - 1); refreshStrips(); };
            addChildComponent (st->mute);
            addChildComponent (st->solo);
            addChildComponent (st->out);
        }
    }

    // Settings: the same panel as Nebula Tide 2, devices wired the same way.
    settings = std::make_unique<SettingsPanel> (proc);
    settings->setLookAndFeel (&v2lnf);
    addChildComponent (*settings);
    addChildComponent (settingsClose);
    settingsClose.onClick = [this] { showSettings (false); };
    settings->onShowTour = [this] { showSettings (false); showFullView (true); };
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        settings->devicesBtn.onClick = []
        {
            if (auto* holder = juce::StandalonePluginHolder::getInstance())
                holder->showAudioSettingsDialog();
        };
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            settings->setDeviceManager (holder->deviceManager);
        // the stock "Options" button: device settings live in our menu instead
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<NebulaTideXEditor> (this)]
        {
            if (safe == nullptr) return;
            if (auto* top = safe->getTopLevelComponent())
                for (int i = 0; i < top->getNumChildComponents(); ++i)
                    if (auto* btn = dynamic_cast<juce::Button*> (top->getChildComponent (i)))
                        if (btn->getButtonText() == "Options")
                            btn->setVisible (false);
        });
    }
    else
    {
        settings->standaloneDevices = false;
        settings->devicesBtn.setVisible (false);
    }

    keyboard = std::make_unique<ZoneKeyboard> (proc);
    addChildComponent (*keyboard);

    backToX.textSize = 13.0f;
    backToX.lit = true;
    backToX.onClick = [this] { showFullView (false); };

    // On phones the full V2 screen stays alive underneath from the start: it
    // owns lock-screen controls and the first-run sound install. On desktop
    // it is made the first time it is asked for.
    if (isMobile() || ! proc.hasLibrary())
    {
        fullView = std::make_unique<NebulaTideEditor> (proc);
        fullView->stopGpuRendering();
        fullView->setResizable (false, false);
        addChildComponent (*fullView);
    }

    proc.onLoopsChanged = [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)]
    {
        if (safe != nullptr) { safe->lastTileSignature.clear(); safe->repaint(); }
    };

    if (isMobile())
    {
        setResizable (true, false);
        setResizeLimits (320, 240, 4096, 4096);
    }
    else
    {
        setResizable (true, true);
        setResizeLimits (640, 340, 2560, 1600);
    }
    setSize (1280, 720);

    viewPad = juce::jmax (0, proc.getCurrentPadIndex());
    showTab (Tab::pads);
    if (! proc.hasLibrary())
        showFullView (true);   // V2's screen shows the sound library install

    startTimerHz (30);
}

NebulaTideXEditor::~NebulaTideXEditor()
{
    stopTimer();
    proc.onLoopsChanged = nullptr;
    if (settings != nullptr) settings->setLookAndFeel (nullptr);
    if (fullView != nullptr) fullView->removeChildComponent (&backToX);
    fullView.reset();
    setLookAndFeel (nullptr);
}

//==============================================================================
void NebulaTideXEditor::showTab (Tab t)
{
    tab = t;
    for (int i = 0; i < 3; ++i) tabBtns[i].lit = (i == (int) t);
    gridBtn.lit = (t == Tab::pads);
    if (t == Tab::pads)   { bank = Bank::pads; showBottom (Bottom::mixer); }
    if (t == Tab::loops)  { bank = Bank::loops; showBottom (Bottom::loop); }
    if (t == Tab::scenes) { showBottom (Bottom::scenes); }
    tilePage = 0;
    lastTileSignature.clear();
    resized();
    repaint();
}

void NebulaTideXEditor::selectBank (Bank b)
{
    bank = b;
    if (tab == Tab::scenes) tab = Tab::pads;
    if (b == Bank::loops) { tab = Tab::loops; if (bottom == Bottom::mixer) showBottom (Bottom::loop); }
    else if (tab == Tab::loops) tab = Tab::pads;
    for (int i = 0; i < 3; ++i) tabBtns[i].lit = (i == (int) tab);
    tilePage = 0;
    lastTileSignature.clear();
    resized();
    repaint();
}

void NebulaTideXEditor::showBottom (Bottom b)
{
    bottom = b;
    keyboardShown = false;
    for (int i = 0; i < 3; ++i) bottomTabs[i].lit = (i == (int) b);
    resized();
    repaint();
}

void NebulaTideXEditor::showFullView (bool show)
{
    if (show && fullView == nullptr)
    {
        fullView = std::make_unique<NebulaTideEditor> (proc);
        fullView->stopGpuRendering();
        fullView->setResizable (false, false);
        addChildComponent (*fullView);
    }
    if (fullView != nullptr)
    {
        // The button lives on the V2 screen itself: on desktop that screen
        // draws through OpenGL, which would paint over a sibling.
        if (backToX.getParentComponent() != fullView.get())
            fullView->addChildComponent (backToX);
        fullView->setBounds (getLocalBounds());
        fullView->setVisible (show);
        if (show) fullView->toFront (true);
    }
    backToX.setVisible (show);
    if (show) backToX.toFront (false);
    if (! show) grabKeyboardFocus();
    resized();
}

void NebulaTideXEditor::showSettings (bool show)
{
    settings->setVisible (show);
    settingsClose.setVisible (show);
    gearBtn.lit = show;
    if (show) { settings->toFront (true); settingsClose.toFront (false); }
    resized();
}

//==============================================================================
void NebulaTideXEditor::playPressed()
{
    // Play starts the loop and, if nothing is sounding yet, the last pad.
    if (proc.isLoopPlaying()) { proc.stopLoop(); return; }
    if (proc.getCurrentPadIndex() < 0 && proc.getPresets().size() > 0 && tab != Tab::loops && bank == Bank::pads)
        proc.selectPad (juce::jlimit (0, proc.getPresets().size() - 1, viewPad));
    proc.playLoop();
}

void NebulaTideXEditor::stopPressed()
{
    proc.stopLoop();
    proc.stopAll();
}

void NebulaTideXEditor::stepPad (int dir)
{
    const auto& ps = proc.getPresets();
    if (ps.isEmpty()) return;
    viewPad = (viewPad + dir + ps.size()) % ps.size();
    if (proc.getCurrentPadIndex() >= 0) proc.selectPad (viewPad);
    repaint();
}

//==============================================================================
void NebulaTideXEditor::buildTiles()
{
    juce::String sig;
    juce::Array<Tile> t;
    if (tab == Tab::scenes)
    {
        for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
        {
            const auto& sc = proc.getScene (i);
            Tile x;
            x.name = sc.name;
            x.index = i;
            x.colour = colourForName (sc.name);
            x.selected = proc.lastScene == i;
            x.dim = ! sc.saved;
            if (sc.saved)
            {
                juce::StringArray bits;
                const auto& ps = proc.getPresets();
                if (juce::isPositiveAndBelow (sc.pad, ps.size())) bits.add (NebulaTideProcessor::cleanPresetName (ps.getReference (sc.pad).name) + " in " + keynames::display[sc.key]);
                if (juce::isPositiveAndBelow (sc.loop, proc.getLoops().size())) bits.add (proc.getLoops().getReference (sc.loop).name);
                bits.add (juce::String (juce::roundToInt (sc.tempo)) + " BPM");
                x.sub = bits.joinIntoString (" · ");
            }
            else x.sub = "Empty. Tap to save what is playing";
            t.add (x);
        }
    }
    else if (bank == Bank::pads)
    {
        const auto& ps = proc.getPresets();
        const int cur = proc.getCurrentPadIndex();
        juce::Array<int> order;
        for (int i = 0; i < ps.size(); ++i) if (proc.isFavourite (ps.getReference (i).name)) order.add (i);
        for (int i = 0; i < ps.size(); ++i) if (! proc.isFavourite (ps.getReference (i).name)) order.add (i);
        for (int i : order)
        {
            const auto& pg = ps.getReference (i);
            Tile x;
            x.name = NebulaTideProcessor::cleanPresetName (pg.name);
            int nk = 0; for (int k = 0; k < 12; ++k) if (pg.hasKey (k)) ++nk;
            x.sub = (i == cur ? juce::String ("Playing in ") + keynames::display[proc.getCurrentKey()] : juce::String (nk) + (nk == 1 ? " key" : " keys"))
                    + (proc.isFavourite (pg.name) ? juce::String::fromUTF8 ("  \xe2\x98\x85") : juce::String());
            x.colour = pg.colour;
            x.playing = i == cur;
            x.selected = i == viewPad;
            x.index = i;
            t.add (x);
        }
        Tile add; add.add = true; add.name = "New pad"; add.sub = "Make one in Studio"; t.add (add);
    }
    else if (bank == Bank::loops)
    {
        const auto& ls = proc.getLoops();
        for (int i = 0; i < ls.size(); ++i)
        {
            const auto& li = ls.getReference (i);
            Tile x;
            x.name = li.name;
            x.sub = juce::String (juce::roundToInt (li.bpm)) + " BPM · " + li.timeSigText() + (li.key.isNotEmpty() ? " · " + li.key : juce::String())
                    + (li.isUser ? "  · yours" : "");
            x.colour = colourForName (li.name);
            x.selected = i == proc.getSelectedLoop();
            x.playing = x.selected && proc.isLoopPlaying();
            x.index = i;
            t.add (x);
        }
        Tile add; add.add = true; add.name = "Add loops";
       #if JUCE_IOS
        add.sub = "Import a loop file";
       #else
        add.sub = "Import, or get more";
       #endif
        t.add (add);
    }
    else
    {
        const int cat = bank == Bank::fx ? 0 : 1;
        const auto& as = proc.getAuxSounds (cat);
        for (int i = 0; i < as.size(); ++i)
        {
            Tile x;
            x.name = as.getReference (i).name;
            x.sub = cat == 0 ? "FX & transitions" : "Ambient texture";
            x.colour = cat == 0 ? juce::Colour (0xffffd27b) : juce::Colour (0xffff5a6e);
            x.colour = x.colour.withRotatedHue ((i % 7) * 0.04f);
            x.selected = i == proc.getAuxIndex (cat);
            x.playing = x.selected && proc.isAuxPlaying (cat);
            x.index = i;
            t.add (x);
        }
        Tile add; add.add = true; add.name = cat == 0 ? "Add an FX" : "Add a texture"; add.sub = "Import an audio file"; t.add (add);
    }

    for (auto& x : t) sig << x.name << x.sub << (int) x.playing << (int) x.selected << (int) x.dim << ";";
    sig << (int) tab << (int) bank << tilePage << "/" << tilesPerPage;
    if (sig == lastTileSignature) return;
    lastTileSignature = sig;
    tiles = t;
    tilePages = juce::jmax (1, (tiles.size() + tilesPerPage - 1) / tilesPerPage);
    tilePage = juce::jlimit (0, tilePages - 1, tilePage);
    pagePrev.setVisible (tilePages > 1);
    pageNext.setVisible (tilePages > 1);
    pagePrev.setEnabled (tilePage > 0);
    pageNext.setEnabled (tilePage < tilePages - 1);
    repaint();
}

void NebulaTideXEditor::tileTapped (const Tile& t)
{
    if (tab == Tab::scenes)
    {
        if (proc.getScene (t.index).saved) proc.recallScene (t.index);
        else proc.saveScene (t.index);
    }
    else if (t.add)
    {
        if (bank == Bank::pads) showFullView (true);
        else if (bank == Bank::loops)
        {
           #if JUCE_IOS
            importLoopFile();
           #else
            juce::PopupMenu m;
            m.addItem (1, "Import a loop file...");
            m.addItem (2, "Get more loops at amanorsac.studio");
            m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (tileRects.getLast().toNearestInt())),
                             [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (int r)
                             {
                                 if (safe == nullptr) return;
                                 if (r == 1) safe->importLoopFile();
                                 if (r == 2) juce::URL (NebulaTideXProcessor::storeUrl).launchInDefaultBrowser();
                             });
           #endif
        }
        else importForBank();
    }
    else if (bank == Bank::pads)
    {
        viewPad = t.index;
        if (t.playing) proc.stopAll();
        else proc.selectPad (t.index);
    }
    else if (bank == Bank::loops)
    {
        if (t.playing) proc.stopLoop();
        else { proc.selectLoop (t.index); proc.playLoop(); }
    }
    else
    {
        const int cat = bank == Bank::fx ? 0 : 1;
        if (t.playing) proc.stopAux (cat);
        else { proc.setAuxIndex (cat, t.index); proc.triggerAux (cat, t.index); }
    }
    lastTileSignature.clear();
    repaint();
}

void NebulaTideXEditor::tileLongPress (const Tile& t)
{
    if (t.add) return;
    juce::PopupMenu m;
    if (tab == Tab::scenes)
    {
        m.addItem (1, "Save what is playing here");
        m.addItem (2, "Clear this scene", proc.getScene (t.index).saved);
    }
    else if (bank == Bank::pads)
    {
        const auto& ps = proc.getPresets();
        if (! juce::isPositiveAndBelow (t.index, ps.size())) return;
        m.addItem (3, proc.isFavourite (ps.getReference (t.index).name) ? "Remove from favourites" : "Add to favourites");
        m.addItem (4, "Edit in Studio...");
    }
    else if (bank == Bank::loops)
    {
        const auto& ls = proc.getLoops();
        if (! juce::isPositiveAndBelow (t.index, ls.size())) return;
        m.addItem (5, "Queue for the next bar");
        m.addItem (6, "Play at its own tempo (" + juce::String (juce::roundToInt (ls.getReference (t.index).bpm)) + " BPM)");
        if (ls.getReference (t.index).isUser) m.addItem (7, "Remove this loop");
    }
    else return;

    const int idx = t.index;
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<NebulaTideXEditor> (this), idx] (int r)
    {
        if (safe == nullptr) return;
        auto& pr = safe->proc;
        switch (r)
        {
            case 1: pr.saveScene (idx); break;
            case 2: pr.clearScene (idx); break;
            case 3: pr.toggleFavourite (pr.getPresets().getReference (idx).name); break;
            case 4: safe->showFullView (true); break;
            case 5: pr.selectLoop (idx); break;
            case 6: pr.selectLoop (idx); pr.setTempo (pr.getLoops().getReference (idx).bpm); if (! pr.isLoopPlaying()) pr.playLoop(); break;
            case 7:
            {
                auto res = pr.deleteUserLoop (idx);
                if (res.failed()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Nebula Tide X", res.getErrorMessage());
                break;
            }
            default: break;
        }
        safe->lastTileSignature.clear();
        safe->repaint();
    });
}

void NebulaTideXEditor::importLoopFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Add a loop", juce::File(), audioPatterns);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        juce::StringArray errors;
        for (auto& f : fc.getResults())
        {
            auto r = safe->proc.importLoop (f);
            if (r.failed()) errors.add (f.getFileName() + ": " + r.getErrorMessage());
        }
        if (! errors.isEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Some loops weren't added", errors.joinIntoString ("\n"));
        safe->selectBank (Bank::loops);
    });
}

void NebulaTideXEditor::importForBank()
{
    const int cat = bank == Bank::textures ? 1 : 0;
    chooser = std::make_unique<juce::FileChooser> (cat == 0 ? "Add an FX sound" : "Add a texture", juce::File(), audioPatterns);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<NebulaTideXEditor> (this), cat] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File()) return;
        auto r = safe->proc.importAuxSound (cat, fc.getResult());
        if (r.failed()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Nebula Tide X", r.getErrorMessage());
        safe->lastTileSignature.clear();
        safe->repaint();
    });
}

bool NebulaTideXEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;ogg;mp3;flac;m4a;caf")) return true;
    return false;
}

void NebulaTideXEditor::filesDropped (const juce::StringArray& files, int, int)
{
    juce::StringArray errors;
    for (auto& path : files)
    {
        juce::File f (path);
        auto r = (bank == Bank::fx || bank == Bank::textures) ? proc.importAuxSound (bank == Bank::fx ? 0 : 1, f) : proc.importLoop (f);
        if (r.failed()) errors.add (f.getFileName() + ": " + r.getErrorMessage());
    }
    if (! errors.isEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Some files weren't added", errors.joinIntoString ("\n"));
    lastTileSignature.clear();
    repaint();
}

//==============================================================================
void NebulaTideXEditor::showMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Full Nebula Tide view (Studio, setlists, sleep)");
    m.addSeparator();
    m.addItem (2, "Import a loop...");
   #if ! JUCE_IOS
    m.addItem (3, "Get more loops at amanorsac.studio");
   #endif
    m.addItem (4, "Import an FX sound...");
    m.addItem (5, "Import a texture...");
    m.addSeparator();
    m.addItem (6, keyboardShown ? "Hide the on-screen keyboard" : "Show the on-screen keyboard");
    if (juce::JUCEApplicationBase::isStandaloneApp())
        m.addItem (7, "Audio / MIDI settings...");
    m.addItem (8, "Settings...");
    m.addSeparator();
    m.addItem (9, "About Nebula Tide X");

    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn),
                     [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (int r)
    {
        if (safe == nullptr) return;
        switch (r)
        {
            case 1: safe->showFullView (true); break;
            case 2: safe->importLoopFile(); break;
            case 3: juce::URL (NebulaTideXProcessor::storeUrl).launchInDefaultBrowser(); break;
            case 4: safe->bank = Bank::fx; safe->importForBank(); break;
            case 5: safe->bank = Bank::textures; safe->importForBank(); break;
            case 6: safe->keyboardShown = ! safe->keyboardShown; safe->bottomShown = true; safe->resized(); break;
            case 7: if (auto* h = juce::StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog(); break;
            case 8: safe->showSettings (true); break;
            case 9:
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nebula Tide X",
                    "Version " JucePlugin_VersionString "\n\n"
                    "Drone pads in every key, 72 loops that follow your tempo, scenes, and a mixer with its own output "
                    "for pads, loops, FX and the click.\n\nAmanorsac Studio");
                break;
            default: break;
        }
    });
}

void NebulaTideXEditor::showTempoMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (proc.getTempo(), 1) + " BPM");
    m.addItem (1, "Tap tempo");
    m.addItem (2, "Half time");
    m.addItem (3, "Double time");
    m.addItem (4, "Match the loop's own tempo", proc.getLoops().size() > 0);
    m.addItem (5, "Type a tempo...");
    if (proc.followingHost()) { m.addSeparator(); m.addItem (6, "Following the host's tempo", false, true); }
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (bpmBox.toNearestInt())),
                     [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (int r)
    {
        if (safe == nullptr) return;
        auto& pr = safe->proc;
        if (r == 1) pr.tapTempo();
        if (r == 2) pr.halfTime();
        if (r == 3) pr.doubleTime();
        if (r == 4) pr.matchLoopTempo();
        if (r == 5)
        {
            auto* w = new juce::AlertWindow ("Tempo", "Beats per minute, 40 to 240", juce::MessageBoxIconType::NoIcon, safe);
            w->addTextEditor ("bpm", juce::String (pr.getTempo(), 1));
            w->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int res)
            {
                if (safe != nullptr && res == 1)
                {
                    const double v = w->getTextEditorContents ("bpm").getDoubleValue();
                    if (v > 0) safe->proc.setTempo (v);
                    safe->repaint();
                }
            }), true);
        }
        safe->repaint();
    });
}

void NebulaTideXEditor::showPadMenu()
{
    const auto& ps = proc.getPresets();
    if (ps.isEmpty()) { showFullView (true); return; }
    juce::PopupMenu m, rest;
    bool anyFav = false;
    for (int i = 0; i < ps.size(); ++i)
    {
        const auto& pg = ps.getReference (i);
        const bool fav = proc.isFavourite (pg.name);
        auto& target = fav ? m : rest;
        target.addItem (i + 1, (fav ? juce::String::fromUTF8 ("\xe2\x98\x85  ") : juce::String()) + NebulaTideProcessor::cleanPresetName (pg.name), true, i == viewPad);
        anyFav = anyFav || fav;
    }
    if (anyFav) { m.addSeparator(); }
    m.addSubMenu ("All pads", rest);
    if (! anyFav) m = rest;
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (presetBox.toNearestInt())),
                     [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        safe->viewPad = r - 1;
        safe->proc.selectPad (r - 1);
        safe->repaint();
    });
}

void NebulaTideXEditor::showLoopMenu()
{
    juce::PopupMenu m;
    const auto& ls = proc.getLoops();
    for (int i = 0; i < ls.size(); ++i)
        m.addItem (i + 1, ls.getReference (i).name + "   " + juce::String (juce::roundToInt (ls.getReference (i).bpm)) + " BPM", true, i == proc.getSelectedLoop());
    m.addSeparator();
    m.addItem (1000, "Import a loop...");
   #if ! JUCE_IOS
    m.addItem (1001, "Get more loops at amanorsac.studio");
   #endif
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&loopListBtn),
                     [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 1000) { safe->importLoopFile(); return; }
        if (r == 1001) { juce::URL (NebulaTideXProcessor::storeUrl).launchInDefaultBrowser(); return; }
        safe->proc.selectLoop (r - 1);
        safe->repaint();
    });
}

void NebulaTideXEditor::showBankMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Import a loop...");
    m.addItem (2, "Import an FX sound...");
    m.addItem (3, "Import a texture...");
   #if ! JUCE_IOS
    m.addItem (4, "Get more loops at amanorsac.studio");
   #endif
    m.addSeparator();
    m.addItem (5, "Make or edit pads in Studio...");
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bankMore),
                     [safe = juce::Component::SafePointer<NebulaTideXEditor> (this)] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->importLoopFile();
        if (r == 2) { safe->bank = Bank::fx; safe->importForBank(); }
        if (r == 3) { safe->bank = Bank::textures; safe->importForBank(); }
        if (r == 4) juce::URL (NebulaTideXProcessor::storeUrl).launchInDefaultBrowser();
        if (r == 5) safe->showFullView (true);
    });
}

void NebulaTideXEditor::showSceneMenu (int) {}

//==============================================================================
bool NebulaTideXEditor::keyPressed (const juce::KeyPress& k)
{
    static const juce::String keys = "awsedftgyhuj";
    const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    const int idx = keys.indexOfChar (c);
    if (idx >= 0 && ! k.getModifiers().isCommandDown()) { proc.keyCommand (idx); return true; }
    if (k == juce::KeyPress::spaceKey) { playPressed(); return true; }
    if (k == juce::KeyPress::escapeKey)
    {
        if (settings->isVisible()) { showSettings (false); return true; }
        stopPressed(); return true;
    }
    if (k == juce::KeyPress::leftKey)  { stepPad (-1); return true; }
    if (k == juce::KeyPress::rightKey) { stepPad (+1); return true; }
    if (k == juce::KeyPress::upKey)    { proc.nudgeTempo (+1.0); return true; }
    if (k == juce::KeyPress::downKey)  { proc.nudgeTempo (-1.0); return true; }
    return false;
}

//==============================================================================
void NebulaTideXEditor::mouseDown (const juce::MouseEvent& e)
{
    auto pos = e.position;
    if (settings->isVisible() && ! settings->getBounds().toFloat().contains (pos))
    {
        showSettings (false);
        return;
    }
    if (bpmBox.contains (pos))
    {
        draggingBpm = true;
        bpmDragStartY = pos.y;
        bpmDragStartValue = proc.getTempo();
        longPressDone = false;
        return;
    }
    if (presetBox.contains (pos)) { showPadMenu(); return; }

    for (int k = 0; k < 12; ++k)
        if (keyRect (k).contains (pos)) { proc.keyCommand (k); repaint(); return; }

    if (! compact)
        for (int i = 0; i < 4; ++i)
            if (bankRow (i).contains (pos)) { selectBank ((Bank) i); return; }

    pressedTile = -1;
    for (int i = 0; i < tileRects.size(); ++i)
        if (tileRects.getReference (i).contains (pos))
        {
            pressedTile = tilePage * tilesPerPage + i;
            pressStart = juce::Time::getMillisecondCounter();
            longPressDone = false;
            if (e.mods.isPopupMenu() && juce::isPositiveAndBelow (pressedTile, tiles.size()))
            {
                longPressDone = true;
                tileLongPress (tiles.getReference (pressedTile));
            }
            repaint();
            return;
        }

    if (bottom == Bottom::loop && waveRect.contains (pos) && ! keyboardShown)
    {
        // Tap the waveform to choose a loop.
        showLoopMenu();
    }
}

void NebulaTideXEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingBpm)
    {
        const float dy = bpmDragStartY - e.position.y;
        if (std::abs (dy) > 3.0f)
        {
            longPressDone = true;   // a drag, not a tap
            proc.setTempo (std::round (bpmDragStartValue + dy / (4.0f * u)));
            repaint();
        }
    }
}

void NebulaTideXEditor::mouseUp (const juce::MouseEvent& e)
{
    if (draggingBpm)
    {
        draggingBpm = false;
        if (! longPressDone && bpmBox.contains (e.position)) showTempoMenu();
        return;
    }
    if (pressedTile >= 0 && ! longPressDone && juce::isPositiveAndBelow (pressedTile, tiles.size()))
    {
        const int i = pressedTile - tilePage * tilesPerPage;
        if (juce::isPositiveAndBelow (i, tileRects.size()) && tileRects.getReference (i).contains (e.position))
            tileTapped (tiles.getReference (pressedTile));
    }
    pressedTile = -1;
    repaint();
}

//==============================================================================
void NebulaTideXEditor::timerCallback()
{
    phase += 0.033f;

    // a tile held for half a second opens its menu (phones have no right click)
    if (pressedTile >= 0 && ! longPressDone && juce::Time::getMillisecondCounter() - (juce::uint32) pressStart > 500
        && juce::isPositiveAndBelow (pressedTile, tiles.size()))
    {
        longPressDone = true;
        tileLongPress (tiles.getReference (pressedTile));
    }

    if (proc.getCurrentPadIndex() >= 0) viewPad = proc.getCurrentPadIndex();
    viewPad = juce::jlimit (0, juce::jmax (0, proc.getPresets().size() - 1), viewPad);

    playBtn.icon = proc.isLoopPlaying() ? Icon::stop : Icon::play;
    loopPlayBtn.icon = playBtn.icon;
    playBtn.setTooltip (proc.isLoopPlaying() ? "Stop the loop" : "Play the loop");
    clickBtn.lit = proc.getClickOn();
    countBtn.lit = proc.countIn.load();
    repeatBtn.lit = proc.getLoopRepeat();
    {
        const auto& ps = proc.getPresets();
        const bool fav = juce::isPositiveAndBelow (viewPad, ps.size()) && proc.isFavourite (ps.getReference (viewPad).name);
        starBtn.icon = fav ? Icon::starOn : Icon::star;
        starBtn.tint = fav ? col::amber : col::text;
    }
    for (auto* c : tempoChips) c->lit = std::abs (proc.getTempo() - c->getButtonText().getDoubleValue()) < 0.05;
    for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
    {
        const auto& sc = proc.getScene (i);
        sceneChips[i].setButtonText (sc.name);
        sceneChips[i].lit = proc.lastScene == i && sc.saved;
        sceneChips[i].dashed = ! sc.saved;
        sceneChips[i].setTooltip (sc.saved ? "Recall this scene" : "Empty: tap to save what is playing");
    }
    for (int i = 0; i < 4; ++i) bankChips[i].lit = tab != Tab::scenes && (int) bank == i;

    for (int s = 0; s <= NebulaTideXProcessor::numStrips; ++s)
    {
        const float now = s == NebulaTideXProcessor::numStrips ? proc.masterLevel.load() : proc.strips[s].level.load();
        meterShown[s] = juce::jmax (now, meterShown[s] * 0.82f);
    }
    for (int s = 0; s <= NebulaTideXProcessor::numStrips; ++s)
    {
        auto* st = stripUI[s];
        const bool master = s == NebulaTideXProcessor::numStrips;
        if (! st->fader.isMouseButtonDown())
            st->fader.setValue (master ? proc.masterGain.load() : proc.getStripGain (s), juce::dontSendNotification);
        if (! master)
        {
            st->mute.lit = proc.strips[s].mute.load();
            st->solo.lit = proc.strips[s].solo.load();
        }
    }

    if (proc.getPresets().size() != lastPresetCount || proc.getLoops().size() != lastLoopCount)
    {
        lastPresetCount = proc.getPresets().size();
        lastLoopCount = proc.getLoops().size();
        lastTileSignature.clear();
    }
    buildTiles();
    repaint();
}

void NebulaTideXEditor::refreshStrips()
{
    for (int s = 0; s < NebulaTideXProcessor::numStrips; ++s)
    {
        auto* st = stripUI[s];
        const int o = proc.strips[s].output.load();
        st->out.setSelectedId (o + 1, juce::dontSendNotification);
        st->out.setTooltip (proc.isOutputAvailable (o) ? juce::String ("Plays from ") + NebulaTideXProcessor::outputName (o)
                                                       : juce::String ("That output isn't enabled, so this strip plays from Main for now."));
    }
}

//==============================================================================
void NebulaTideXEditor::resized()
{
    auto full = getLocalBounds();
    if (fullView != nullptr) fullView->setBounds (full);
    if (backToX.isVisible())
    {
        const int w = juce::jmin (230, full.getWidth() - 20);
        backToX.setBounds (full.getCentreX() - w / 2, full.getBottom() - 40, w, 32);
    }

    compact = full.getHeight() < 540 || full.getWidth() < 760;
    u = juce::jlimit (0.6f, 1.6f, juce::jmin (full.getWidth() / 1280.0f, full.getHeight() / 720.0f));
    if (compact) u = juce::jlimit (0.6f, 1.0f, full.getHeight() / 420.0f);

    auto area = full.reduced (juce::roundToInt ((compact ? 6 : 16) * u));
   #if JUCE_IOS || JUCE_ANDROID
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->safeAreaInsets.subtractedFrom (area);
   #endif

    if (compact) layoutCompact (area);
    else         layoutWide (area);

    if (settings->isVisible())
    {
        auto s = full.withSizeKeepingCentre (juce::jmin (620, full.getWidth() - 40), juce::jmin (620, full.getHeight() - 30));
        settings->setBounds (s);
        settingsClose.setBounds (s.getRight() - 40, s.getY() + 6, 32, 32);
        settings->toFront (false);
        settingsClose.toFront (false);
    }
    if (backToX.isVisible()) backToX.toFront (false);
}

void NebulaTideXEditor::layoutWide (juce::Rectangle<int> area)
{
    const int gap = juce::roundToInt (14 * u);

    // header
    auto header = area.removeFromTop (juce::roundToInt (54 * u));
    headerArea = header.toFloat();
    const int hb = juce::roundToInt (40 * u);
    menuBtn.setBounds (header.removeFromLeft (hb).withSizeKeepingCentre (hb, hb));
    header.removeFromLeft (gap);
    logoArea = header.removeFromLeft (juce::roundToInt (300 * u)).toFloat();
    gearBtn.setBounds (header.removeFromRight (hb).withSizeKeepingCentre (hb, hb));
    keysBtn.setBounds (header.removeFromRight (hb + 6).withSizeKeepingCentre (hb, hb));
    mixerBtn.setBounds (header.removeFromRight (hb + 6).withSizeKeepingCentre (hb, hb));
    gridBtn.setBounds (header.removeFromRight (hb + 6).withSizeKeepingCentre (hb, hb));
    {
        const int tw = juce::roundToInt (120 * u), th = juce::roundToInt (40 * u);
        auto tabs = header.withSizeKeepingCentre (tw * 3 + 8, th);
        for (int i = 0; i < 3; ++i) { tabBtns[i].textSize = 15.0f * u; tabBtns[i].setBounds (tabs.removeFromLeft (tw).reduced (2, 0)); }
    }
    area.removeFromTop (gap);

    // transport
    auto tr = area.removeFromTop (juce::roundToInt (62 * u));
    transportArea = tr.toFloat();
    auto trIn = tr.reduced (juce::roundToInt (10 * u), juce::roundToInt (8 * u));
    const int tb = trIn.getHeight();
    playBtn.setBounds (trIn.removeFromLeft (tb));
    trIn.removeFromLeft (8);
    stopBtn.setBounds (trIn.removeFromLeft (tb));
    trIn.removeFromLeft (gap);
    bpmBox = trIn.removeFromLeft (juce::roundToInt (118 * u)).toFloat();
    trIn.removeFromLeft (6);
    minusBtn.setBounds (trIn.removeFromLeft (tb).reduced (4));
    plusBtn.setBounds (trIn.removeFromLeft (tb).reduced (4));
    tapBtn.textSize = 12.5f * u;
    tapBtn.setBounds (trIn.removeFromLeft (juce::roundToInt (56 * u)).reduced (2, 6));
    trIn.removeFromLeft (6);
    clickBtn.setBounds (trIn.removeFromLeft (tb).reduced (4));
    countBtn.setBounds (trIn.removeFromLeft (tb).reduced (4));
    trIn.removeFromLeft (gap);
    starBtn.setBounds (trIn.removeFromRight (tb).reduced (4));
    nextBtn.setBounds (trIn.removeFromRight (tb).reduced (4));
    prevBtn.setBounds (trIn.removeFromRight (tb).reduced (4));
    trIn.removeFromRight (6);
    presetBox = trIn.toFloat();
    area.removeFromTop (gap);

    // bottom panel
    auto bot = area.removeFromBottom (juce::roundToInt (area.getHeight() * 0.44f));
    area.removeFromBottom (gap);
    bottomArea = bot.toFloat();

    // middle: keys | tiles | banks
    auto mid = area;
    auto keys = mid.removeFromLeft (juce::roundToInt (mid.getWidth() * 0.24f));
    keyArea = keys.toFloat();
    mid.removeFromLeft (gap);
    auto banks = mid.removeFromRight (juce::roundToInt (220 * u));
    bankArea = banks.toFloat();
    mid.removeFromRight (gap);
    tilesArea = mid.toFloat();
    for (auto& c : bankChips) c.setVisible (false);
    bankMore.setBounds (banks.getRight() - juce::roundToInt (40 * u), banks.getY() + juce::roundToInt (8 * u), juce::roundToInt (32 * u), juce::roundToInt (28 * u));

    // tiles: 4 x 2 on one page
    {
        auto t = tilesArea.reduced (10 * u);
        const float pager = 26 * u;
        auto pagerRow = t.removeFromBottom (pager);
        pagePrev.setBounds (pagerRow.removeFromLeft (pager * 1.4f).toNearestInt());
        pageNext.setBounds (pagerRow.removeFromRight (pager * 1.4f).toNearestInt());
        const int cols = 4, rows = 2;
        tilesPerPage = cols * rows;
        tileRects.clearQuick();
        const float tg = 10 * u, w = (t.getWidth() - tg * (cols - 1)) / cols, h = (t.getHeight() - tg * (rows - 1)) / rows;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c)
                tileRects.add ({ t.getX() + c * (w + tg), t.getY() + r * (h + tg), w, h });
    }

    // bottom panel contents
    auto b = bot.reduced (juce::roundToInt (12 * u));
    auto tabsRow = b.removeFromTop (juce::roundToInt (34 * u));
    {
        const int w = juce::roundToInt (150 * u);
        const char* names[] = { "Mixer", "Loop Playback", "Scenes" };
        for (int i = 0; i < 3; ++i) bottomTabs[i].setButtonText (names[i]);
        for (int i = 0; i < 3; ++i) { bottomTabs[i].textSize = 13.5f * u; bottomTabs[i].setBounds (tabsRow.removeFromLeft (w).reduced (3, 0)); }
    }
    b.removeFromTop (juce::roundToInt (8 * u));
    bottomContent = b.toFloat();

    // hide everything the bottom panel may show, then show the active one
    for (auto* s : stripUI) { s->fader.setVisible (false); s->name.setVisible (false); s->mute.setVisible (false); s->solo.setVisible (false); s->out.setVisible (false); }
    for (auto* c : { &loopPlayBtn, &repeatBtn, &loopListBtn }) c->setVisible (false);
    for (auto& c : sceneChips) c.setVisible (false);
    for (auto* c : tempoChips) c->setVisible (false);
    for (auto* c : { &halfBtn, &doubleBtn, &matchBtn, &saveSceneBtn }) c->setVisible (false);
    keyboard->setVisible (keyboardShown);
    for (auto& t : bottomTabs) t.setVisible (! keyboardShown);
    waveRect = {};

    if (keyboardShown)
    {
        keyboard->setBounds (bot.reduced (juce::roundToInt (10 * u)));
        return;
    }

    if (bottom == Bottom::mixer)
    {
        const int n = NebulaTideXProcessor::numStrips + 1;
        auto r = b;
        const int sw = juce::jmin (juce::roundToInt (150 * u), r.getWidth() / n);
        r = r.withSizeKeepingCentre (sw * n, r.getHeight());
        for (int s = 0; s < n; ++s)
        {
            auto col = r.removeFromLeft (sw).reduced (juce::roundToInt (8 * u), 0);
            if (s == n - 1) col = col.reduced (0, 0);
            auto* st = stripUI[s];
            st->name.setFont (font (13.0f * u, true));
            st->name.setBounds (col.removeFromTop (juce::roundToInt (20 * u)));
            const bool master = s == n - 1;
            if (! master)
            {
                st->out.setBounds (col.removeFromBottom (juce::roundToInt (24 * u)));
                col.removeFromBottom (4);
                auto ms = col.removeFromBottom (juce::roundToInt (24 * u));
                st->mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (2, 0));
                st->solo.setBounds (ms.reduced (2, 0));
                col.removeFromBottom (4);
            }
            else col.removeFromBottom (juce::roundToInt (52 * u) + 8);
            auto fader = col.withSizeKeepingCentre (juce::roundToInt (34 * u), col.getHeight());
            st->fader.setBounds (fader);
            meterRect[s] = juce::Rectangle<float> ((float) fader.getRight() + 4, (float) fader.getY() + 6, 6.0f * u, (float) fader.getHeight() - 12);
            st->fader.setVisible (true); st->name.setVisible (true);
            if (! master) { st->mute.setVisible (true); st->solo.setVisible (true); st->out.setVisible (true); }
        }
        refreshStrips();
    }
    else if (bottom == Bottom::loop)
    {
        auto r = b;
        auto left = r.removeFromLeft (juce::roundToInt (r.getWidth() * 0.62f));
        // play, title / waveform / time
        auto top = left.removeFromTop (juce::roundToInt (left.getHeight() * 0.5f));
        const int pb = juce::jmin (top.getHeight(), juce::roundToInt (64 * u));
        loopPlayBtn.setBounds (top.removeFromLeft (pb).withSizeKeepingCentre (pb, pb));
        top.removeFromLeft (gap);
        auto side = top.removeFromRight (juce::roundToInt (44 * u));
        repeatBtn.setBounds (side.removeFromTop (side.getHeight() / 2).reduced (4));
        loopListBtn.setBounds (side.reduced (4));
        waveRect = top.toFloat();
        left.removeFromTop (juce::roundToInt (6 * u));
        // tempo chips
        auto chipsRow = left.removeFromTop (juce::roundToInt (32 * u));
        const int cw = juce::roundToInt (52 * u);
        for (auto* c : tempoChips) { if (chipsRow.getWidth() < cw) break; c->textSize = 12.5f * u; c->setBounds (chipsRow.removeFromLeft (cw).reduced (2, 0)); c->setVisible (true); }
        for (auto* c : { &halfBtn, &doubleBtn, &matchBtn })
        {
            const int w = c == &matchBtn ? juce::roundToInt (92 * u) : juce::roundToInt (46 * u);
            if (chipsRow.getWidth() < w) break;
            c->textSize = 12.5f * u; c->setBounds (chipsRow.removeFromLeft (w).reduced (2, 0)); c->setVisible (true);
        }
        // scene triggers on the right
        r.removeFromLeft (gap);
        auto sceneCol = r;
        sceneCol.removeFromTop (juce::roundToInt (22 * u));
        const int sh = juce::jmin (juce::roundToInt (36 * u), (sceneCol.getHeight() - 8) / 3);
        auto row1 = sceneCol.removeFromTop (sh);
        sceneCol.removeFromTop (6);
        auto row2 = sceneCol.removeFromTop (sh);
        for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
        {
            auto& row = i < 3 ? row1 : row2;
            const int w = i < 3 ? row1.getWidth() / juce::jmax (1, 3 - i) : row2.getWidth() / juce::jmax (1, 5 - i);
            sceneChips[i].textSize = 12.5f * u;
            sceneChips[i].setBounds (row.removeFromLeft (w).reduced (3, 0));
            sceneChips[i].setVisible (true);
        }
        sceneCol.removeFromTop (6);
        saveSceneBtn.textSize = 12.5f * u;
        saveSceneBtn.setBounds (sceneCol.removeFromTop (sh).reduced (3, 0));
        saveSceneBtn.setVisible (true);
        for (auto* c : { &loopPlayBtn, &repeatBtn, &loopListBtn }) c->setVisible (true);
    }
    else
    {
        auto r = b;
        const int w = r.getWidth() / NebulaTideXProcessor::numScenes;
        auto row = r.removeFromTop (juce::jmin (juce::roundToInt (96 * u), r.getHeight() - juce::roundToInt (44 * u)));
        for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
        {
            sceneChips[i].textSize = 15.0f * u;
            sceneChips[i].setBounds (row.removeFromLeft (w).reduced (5, 0));
            sceneChips[i].setVisible (true);
        }
        r.removeFromTop (juce::roundToInt (10 * u));
        saveSceneBtn.textSize = 13.0f * u;
        saveSceneBtn.setBounds (r.removeFromTop (juce::roundToInt (34 * u)).withSizeKeepingCentre (juce::roundToInt (200 * u), juce::roundToInt (34 * u)));
        saveSceneBtn.setVisible (true);
    }
}

void NebulaTideXEditor::layoutCompact (juce::Rectangle<int> area)
{
    const int gap = juce::jmax (4, juce::roundToInt (7 * u));

    auto header = area.removeFromTop (juce::roundToInt (40 * u));
    headerArea = header.toFloat();
    const int hb = header.getHeight();
    menuBtn.setBounds (header.removeFromLeft (hb).reduced (2));
    logoArea = header.removeFromLeft (juce::roundToInt (190 * u)).toFloat();
    gearBtn.setBounds (header.removeFromRight (hb).reduced (3));
    keysBtn.setBounds (header.removeFromRight (hb).reduced (3));
    mixerBtn.setBounds (header.removeFromRight (hb).reduced (3));
    gridBtn.setBounds (header.removeFromRight (hb).reduced (3));
    {
        const int tw = juce::jmin (juce::roundToInt (86 * u), header.getWidth() / 3);
        auto tabs = header.withSizeKeepingCentre (tw * 3, juce::roundToInt (32 * u));
        for (int i = 0; i < 3; ++i) { tabBtns[i].textSize = 13.0f * u; tabBtns[i].setBounds (tabs.removeFromLeft (tw).reduced (2, 0)); }
    }
    area.removeFromTop (gap);

    auto tr = area.removeFromTop (juce::roundToInt (44 * u));
    transportArea = tr.toFloat();
    auto trIn = tr.reduced (juce::roundToInt (6 * u), juce::roundToInt (5 * u));
    const int tb = trIn.getHeight();
    playBtn.setBounds (trIn.removeFromLeft (tb));
    trIn.removeFromLeft (4);
    stopBtn.setBounds (trIn.removeFromLeft (tb));
    trIn.removeFromLeft (gap);
    bpmBox = trIn.removeFromLeft (juce::roundToInt (78 * u)).toFloat();
    minusBtn.setBounds (trIn.removeFromLeft (tb).reduced (3));
    plusBtn.setBounds (trIn.removeFromLeft (tb).reduced (3));
    tapBtn.textSize = 11.0f * u;
    tapBtn.setBounds (trIn.removeFromLeft (juce::roundToInt (42 * u)).reduced (1, 4));
    clickBtn.setBounds (trIn.removeFromLeft (tb).reduced (3));
    countBtn.setBounds (trIn.removeFromLeft (tb).reduced (3));
    trIn.removeFromLeft (gap);
    starBtn.setBounds (trIn.removeFromRight (tb).reduced (3));
    nextBtn.setBounds (trIn.removeFromRight (tb).reduced (3));
    prevBtn.setBounds (trIn.removeFromRight (tb).reduced (3));
    presetBox = trIn.toFloat();
    area.removeFromTop (gap);

    // bottom panel: mixer / loop / scenes, or hidden to give the tiles room
    juce::Rectangle<int> bot;
    if (bottomShown)
    {
        bot = area.removeFromBottom (juce::jmax (juce::roundToInt (118 * u), juce::roundToInt (area.getHeight() * 0.40f)));
        area.removeFromBottom (gap);
    }
    bottomArea = bot.toFloat();

    auto mid = area;
    auto keys = mid.removeFromLeft (juce::roundToInt (juce::jmin (mid.getWidth() * 0.26f, mid.getHeight() * 1.05f)));
    keyArea = keys.toFloat();
    mid.removeFromLeft (gap);
    bankArea = {};
    // bank chips row
    auto chips = mid.removeFromTop (juce::roundToInt (26 * u));
    bankMore.setBounds (chips.removeFromRight (juce::roundToInt (32 * u)));
    {
        const int cw = chips.getWidth() / 4;
        for (int i = 0; i < 4; ++i) { bankChips[i].textSize = 12.0f * u; bankChips[i].setBounds (chips.removeFromLeft (cw).reduced (2, 0)); bankChips[i].setVisible (true); }
    }
    mid.removeFromTop (gap);
    tilesArea = mid.toFloat();
    {
        auto t = tilesArea.withTrimmedBottom (9 * u);   // room for the page dots
        const int cols = 4, rows = t.getHeight() > 150 * u ? 2 : 1;
        const float pagerW = 22 * u;
        pagePrev.setBounds (t.removeFromLeft (pagerW).toNearestInt());
        pageNext.setBounds (t.removeFromRight (pagerW).toNearestInt());
        tilesPerPage = cols * rows;
        tileRects.clearQuick();
        const float tg = 6 * u, w = (t.getWidth() - tg * (cols - 1)) / cols, h = (t.getHeight() - tg * (rows - 1)) / rows;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c)
                tileRects.add ({ t.getX() + c * (w + tg), t.getY() + r * (h + tg), w, h });
    }

    for (auto* s : stripUI) { s->fader.setVisible (false); s->name.setVisible (false); s->mute.setVisible (false); s->solo.setVisible (false); s->out.setVisible (false); }
    for (auto* c : { &loopPlayBtn, &repeatBtn, &loopListBtn }) c->setVisible (false);
    for (auto& c : sceneChips) c.setVisible (false);
    for (auto* c : tempoChips) c->setVisible (false);
    for (auto* c : { &halfBtn, &doubleBtn, &matchBtn, &saveSceneBtn }) c->setVisible (false);
    keyboard->setVisible (bottomShown && keyboardShown);
    for (auto& t : bottomTabs) t.setVisible (bottomShown && ! keyboardShown);
    waveRect = {};
    if (! bottomShown) return;

    if (keyboardShown) { keyboard->setBounds (bot.reduced (4)); return; }

    // tabs down the left edge of the panel, content to the right
    auto b = bot.reduced (juce::roundToInt (6 * u));
    auto tabsCol = b.removeFromLeft (juce::roundToInt (96 * u));
    {
        const int th = juce::jmin (juce::roundToInt (30 * u), (tabsCol.getHeight() - 8) / 3);
        const char* shortNames[] = { "Mixer", "Loop", "Scenes" };
        for (int i = 0; i < 3; ++i)
        {
            bottomTabs[i].setButtonText (shortNames[i]);
            bottomTabs[i].textSize = 12.0f * u;
            bottomTabs[i].setBounds (tabsCol.removeFromTop (th).reduced (0, 2));
            tabsCol.removeFromTop (2);
        }
    }
    b.removeFromLeft (gap);
    bottomContent = b.toFloat();

    if (bottom == Bottom::mixer)
    {
        const int n = NebulaTideXProcessor::numStrips + 1;
        const int sw = b.getWidth() / n;
        for (int s = 0; s < n; ++s)
        {
            auto col = b.removeFromLeft (sw).reduced (3, 0);
            auto* st = stripUI[s];
            const bool master = s == n - 1;
            st->name.setFont (font (11.0f * u, true));
            st->name.setBounds (col.removeFromTop (juce::roundToInt (15 * u)));
            if (! master)
            {
                auto row = col.removeFromBottom (juce::roundToInt (22 * u));
                st->mute.textSize = st->solo.textSize = 10.5f * u;
                st->mute.setBounds (row.removeFromLeft (juce::roundToInt (22 * u)).reduced (1, 0));
                st->solo.setBounds (row.removeFromLeft (juce::roundToInt (22 * u)).reduced (1, 0));
                row.removeFromLeft (2);
                st->out.setBounds (row);
                col.removeFromBottom (3);
            }
            else col.removeFromBottom (juce::roundToInt (22 * u) + 3);
            auto fader = col.withSizeKeepingCentre (juce::roundToInt (26 * u), col.getHeight());
            st->fader.setBounds (fader);
            meterRect[s] = juce::Rectangle<float> ((float) fader.getRight() + 3, (float) fader.getY() + 4, 5.0f * u, (float) fader.getHeight() - 8);
            st->fader.setVisible (true); st->name.setVisible (true);
            if (! master) { st->mute.setVisible (true); st->solo.setVisible (true); st->out.setVisible (true); }
        }
        refreshStrips();
    }
    else if (bottom == Bottom::loop)
    {
        auto r = b;
        auto top = r.removeFromTop (juce::roundToInt (r.getHeight() * 0.62f));
        const int pb = juce::jmin (top.getHeight(), juce::roundToInt (46 * u));
        loopPlayBtn.setBounds (top.removeFromLeft (pb).withSizeKeepingCentre (pb, pb));
        top.removeFromLeft (gap);
        auto side = top.removeFromRight (juce::roundToInt (30 * u));
        repeatBtn.setBounds (side.removeFromTop (side.getHeight() / 2).reduced (2));
        loopListBtn.setBounds (side.reduced (2));
        waveRect = top.toFloat();
        r.removeFromTop (4);
        auto chipsRow = r.removeFromTop (juce::jmin (r.getHeight(), juce::roundToInt (28 * u)));
        const int cw = juce::roundToInt (44 * u);
        for (auto* c : tempoChips) { if (chipsRow.getWidth() < cw) break; c->textSize = 11.0f * u; c->setBounds (chipsRow.removeFromLeft (cw).reduced (2, 0)); c->setVisible (true); }
        for (auto* c : { &halfBtn, &doubleBtn, &matchBtn })
        {
            const int w = c == &matchBtn ? juce::roundToInt (80 * u) : juce::roundToInt (40 * u);
            if (chipsRow.getWidth() < w) break;
            c->textSize = 11.0f * u; c->setBounds (chipsRow.removeFromLeft (w).reduced (2, 0)); c->setVisible (true);
        }
        for (auto* c : { &loopPlayBtn, &repeatBtn, &loopListBtn }) c->setVisible (true);
    }
    else
    {
        auto r = b;
        auto save = r.removeFromBottom (juce::roundToInt (28 * u));
        r.removeFromBottom (4);
        const int w = r.getWidth() / NebulaTideXProcessor::numScenes;
        for (int i = 0; i < NebulaTideXProcessor::numScenes; ++i)
        {
            sceneChips[i].textSize = 12.5f * u;
            sceneChips[i].setBounds (r.removeFromLeft (w).reduced (3, 0));
            sceneChips[i].setVisible (true);
        }
        saveSceneBtn.textSize = 12.0f * u;
        saveSceneBtn.setBounds (save.withSizeKeepingCentre (juce::roundToInt (150 * u), save.getHeight()));
        saveSceneBtn.setVisible (true);
    }
}

//==============================================================================
juce::Rectangle<float> NebulaTideXEditor::keyRect (int k) const
{
    if (keyArea.isEmpty()) return {};
    auto r = keyArea.reduced (compact ? 4 * u : 12 * u);
    const float g = (compact ? 4.0f : 8.0f) * u;
    const float w = (r.getWidth() - 2 * g) / 3.0f, h = (r.getHeight() - 3 * g) / 4.0f;
    const int col = k % 3, row = k / 3;
    return { r.getX() + col * (w + g), r.getY() + row * (h + g), w, h };
}

juce::Rectangle<float> NebulaTideXEditor::bankRow (int i) const
{
    if (bankArea.isEmpty()) return {};
    auto r = bankArea.reduced (10 * u);
    r.removeFromTop (36 * u);
    const float h = juce::jmin (64.0f * u, (r.getHeight() - 3 * 8 * u) / 4.0f);
    return { r.getX(), r.getY() + i * (h + 8 * u), r.getWidth(), h };
}

void NebulaTideXEditor::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    // night-sea background with purple and blue light
    {
        juce::ColourGradient bg (juce::Colour (0xff120a2a), b.getX(), b.getY(), juce::Colour (0xff060413), b.getX(), b.getBottom(), false);
        g.setGradientFill (bg);
        g.fillAll();
        ui::drawBloom (g, { b.getWidth() * 0.18f, b.getHeight() * 0.1f }, b.getWidth() * 0.5f, col::accent, 0.16f);
        ui::drawBloom (g, { b.getWidth() * 0.85f, b.getHeight() * 0.35f }, b.getWidth() * 0.4f, juce::Colour (0xff2a54ff), 0.12f);
    }
    // the wave glow along the bottom
    {
        const float base = b.getBottom() - b.getHeight() * 0.06f;
        for (int k = 0; k < 4; ++k)
        {
            juce::Path w;
            for (int i = 0; i <= 80; ++i)
            {
                const float f = i / 80.0f;
                const float y = base + std::sin (f * 9.0f + phase * (0.6f + k * 0.25f) + k * 1.3f) * b.getHeight() * (0.025f - k * 0.004f)
                                     + std::sin (f * 3.1f - phase * 0.4f) * b.getHeight() * 0.012f;
                if (i == 0) w.startNewSubPath (b.getX(), y); else w.lineTo (b.getX() + f * b.getWidth(), y);
            }
            const juce::Colour c = k % 2 == 0 ? col::cyan : col::magenta;
            g.setColour (c.withAlpha (0.12f - k * 0.02f));
            g.strokePath (w, juce::PathStrokeType (6.0f - k));
            g.setColour (c.withAlpha (0.5f - k * 0.1f));
            g.strokePath (w, juce::PathStrokeType (1.2f));
        }
    }

    // header: logo
    {
        auto l = logoArea;
        auto icon = l.removeFromLeft (l.getHeight() * 1.1f);
        drawIcon (g, Icon::wave, icon.reduced (icon.getHeight() * 0.12f), col::cyan);
        l.removeFromLeft (8 * u);
        g.setColour (col::text);
        const auto tf = ui::titleFont ((compact ? 13.0f : 20.0f) * u);
        g.setFont (tf);
        g.drawText ("NEBULA TIDE", l.toNearestInt(), juce::Justification::centredLeft, false);
        const float tw = juce::GlyphArrangement::getStringWidth (tf, "NEBULA TIDE");
        g.setColour (col::accentHi);
        g.setFont (font ((compact ? 17.0f : 24.0f) * u, true));
        g.drawText ("X", l.withTrimmedLeft (tw + 6 * u).toNearestInt(), juce::Justification::centredLeft);
    }

    // transport panel
    drawPanel (g, transportArea, 14 * u);
    {
        drawPanel (g, bpmBox.reduced (0, 2), 9 * u, true);
        auto r = bpmBox.reduced (6 * u, 2);
        g.setColour (col::text);
        const double t = proc.getTempo();
        g.setFont (font ((compact ? 17.0f : 24.0f) * u, true));
        g.drawFittedText (juce::String (t, std::abs (t - std::round (t)) < 0.05 ? 0 : 1), r.withTrimmedBottom (r.getHeight() * 0.34f).toNearestInt(), juce::Justification::centredBottom, 1);
        g.setColour (proc.followingHost() ? col::cyan : col::dim);
        g.setFont (font ((compact ? 9.0f : 11.0f) * u, true));
        g.drawFittedText (proc.followingHost() ? "HOST BPM" : "BPM", r.withTrimmedTop (r.getHeight() * 0.68f).toNearestInt(), juce::Justification::centredTop, 1);
    }
    {
        drawPanel (g, presetBox.reduced (0, 2), 9 * u, true);
        auto r = presetBox.reduced (12 * u, 2);
        const auto& ps = proc.getPresets();
        juce::String name = ps.isEmpty() ? juce::String ("No pads yet. Open the full view to get the sounds")
                                         : NebulaTideProcessor::cleanPresetName (ps.getReference (viewPad).name);
        const int cur = proc.getCurrentPadIndex();
        juce::String sub = cur >= 0 ? juce::String ("Playing in ") + keynames::display[proc.getCurrentKey()] : juce::String ("Stopped. Tap a key to start");
        if (proc.getLoops().size() > 0 && proc.isLoopPlaying())
            sub << "  |  Loop: " << proc.getLoops().getReference (juce::jlimit (0, proc.getLoops().size() - 1, proc.getSelectedLoop())).name;
        auto colour = ps.isEmpty() ? col::accent : ps.getReference (viewPad).colour;
        g.setColour (colour);
        g.fillEllipse (juce::Rectangle<float> (8 * u, 8 * u).withCentre ({ r.getX() + 4 * u, r.getCentreY() }));
        r.removeFromLeft (16 * u);
        auto arrow = r.removeFromRight (16 * u);
        juce::Path p; p.addTriangle (arrow.getCentreX() - 5, arrow.getCentreY() - 2, arrow.getCentreX() + 5, arrow.getCentreY() - 2, arrow.getCentreX(), arrow.getCentreY() + 4);
        g.setColour (col::dim); g.fillPath (p);
        g.setColour (col::text);
        g.setFont (font ((compact ? 13.0f : 17.0f) * u, true));
        g.drawFittedText (name, r.withTrimmedBottom (r.getHeight() * 0.45f).toNearestInt(), juce::Justification::bottomLeft, 1);
        g.setColour (col::dim);
        g.setFont (font ((compact ? 10.0f : 12.0f) * u));
        g.drawFittedText (sub, r.withTrimmedTop (r.getHeight() * 0.58f).toNearestInt(), juce::Justification::topLeft, 1);
    }

    paintKeys (g);
    if (! compact) paintBanks (g);
    paintTiles (g);
    if (! bottomArea.isEmpty()) paintBottom (g);
}

void NebulaTideXEditor::paintKeys (juce::Graphics& g)
{
    drawPanel (g, keyArea, 14 * u);
    const auto& ps = proc.getPresets();
    const PresetGroup* pg = juce::isPositiveAndBelow (viewPad, ps.size()) ? &ps.getReference (viewPad) : nullptr;
    const int cur = proc.getCurrentPadIndex();
    const int curKey = proc.getCurrentKey();
    const auto tint = pg != nullptr ? pg->colour : col::accent;
    for (int k = 0; k < 12; ++k)
    {
        auto r = keyRect (k);
        const bool has = pg == nullptr || pg->hasKey (k);
        const bool on = cur >= 0 && curKey == k;
        const float rad = 10 * u;
        if (on)
        {
            ui::drawBloom (g, r.getCentre(), r.getWidth() * 0.9f, tint, 0.35f);
            juce::ColourGradient gr (tint.brighter (0.2f), r.getX(), r.getY(), col::accent.darker (0.2f), r.getRight(), r.getBottom(), false);
            g.setGradientFill (gr);
            g.fillRoundedRectangle (r, rad);
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.5f);
        }
        else
        {
            g.setColour (juce::Colour (0x3320183f).withMultipliedAlpha (has ? 1.0f : 0.5f));
            g.fillRoundedRectangle (r, rad);
            g.setColour (has ? col::border : col::border.withAlpha (0.1f));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        }
        g.setColour (has ? (on ? juce::Colours::white : col::text) : col::dim.withAlpha (0.3f));
        g.setFont (font (juce::jmin (r.getHeight() * 0.42f, 26.0f * u), true));
        g.drawText (keynames::display[k], r.toNearestInt(), juce::Justification::centred);
    }
}

void NebulaTideXEditor::paintBanks (juce::Graphics& g)
{
    drawPanel (g, bankArea, 14 * u);
    auto head = bankArea.reduced (14 * u, 10 * u).removeFromTop (26 * u);
    g.setColour (col::dim);
    g.setFont (font (12.0f * u, true));
    g.drawText ("BANKS", head.toNearestInt(), juce::Justification::centredLeft);
    const char* names[] = { "Pads", "Loops", "FX & Transitions", "Ambient Textures" };
    const juce::Colour cs[] = { col::accent, col::magenta, juce::Colour (0xffffd27b), juce::Colour (0xffff5a6e) };
    const int counts[] = { proc.getPresets().size(), proc.getLoops().size(), proc.getAuxSounds (0).size(), proc.getAuxSounds (1).size() };
    for (int i = 0; i < 4; ++i)
    {
        auto r = bankRow (i);
        const bool on = tab != Tab::scenes && (int) bank == i;
        drawPanel (g, r, 10 * u, on);
        if (on)
        {
            g.setColour (cs[i]);
            g.fillRoundedRectangle (r.withWidth (4 * u).reduced (0, 8 * u), 2 * u);
        }
        auto ic = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.24f);
        juce::ColourGradient gr (cs[i].brighter (0.2f), ic.getX(), ic.getY(), cs[i].darker (0.5f), ic.getRight(), ic.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (ic, 6 * u);
        drawIcon (g, i == 0 ? Icon::grid : (i == 1 ? Icon::repeat : (i == 2 ? Icon::star : Icon::wave)), ic.reduced (ic.getWidth() * 0.18f), juce::Colours::white);
        g.setColour (on ? juce::Colours::white : col::text);
        g.setFont (font (14.0f * u, true));
        g.drawFittedText (names[i], r.withTrimmedBottom (r.getHeight() * 0.48f).toNearestInt(), juce::Justification::bottomLeft, 1);
        g.setColour (col::dim);
        g.setFont (font (11.5f * u));
        g.drawFittedText (juce::String (counts[i]) + (i == 0 ? " pads" : (i == 1 ? " loops" : " sounds")),
                          r.withTrimmedTop (r.getHeight() * 0.56f).toNearestInt(), juce::Justification::topLeft, 1);
    }
}

void NebulaTideXEditor::paintTileArt (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, int seed, bool playing)
{
    juce::ColourGradient gr (c.brighter (0.15f).withAlpha (0.95f), r.getX(), r.getY(), col::bg2.interpolatedWith (c, 0.25f), r.getRight(), r.getBottom(), false);
    gr.addColour (0.55, c.darker (0.45f));
    g.setGradientFill (gr);
    g.fillRect (r);
    juce::Random rnd (seed);
    for (int k = 0; k < 3; ++k)
    {
        juce::Path w;
        const float amp = r.getHeight() * (0.08f + rnd.nextFloat() * 0.1f);
        const float freq = 1.5f + rnd.nextFloat() * 2.5f, off = rnd.nextFloat() * 6.0f;
        const float y0 = r.getY() + r.getHeight() * (0.45f + k * 0.14f);
        const float drift = playing ? phase * 1.6f : 0.0f;
        for (int i = 0; i <= 40; ++i)
        {
            const float f = i / 40.0f;
            const float y = y0 + std::sin (f * freq * 6.28f + off + drift) * amp;
            if (i == 0) w.startNewSubPath (r.getX(), y); else w.lineTo (r.getX() + f * r.getWidth(), y);
        }
        g.setColour (juce::Colours::white.withAlpha (0.22f - k * 0.05f));
        g.strokePath (w, juce::PathStrokeType (1.4f));
    }
    ui::drawBloom (g, { r.getX() + r.getWidth() * (0.2f + rnd.nextFloat() * 0.6f), r.getY() + r.getHeight() * 0.3f }, r.getWidth() * 0.6f, c.brighter (0.4f), playing ? 0.35f : 0.18f);
}

void NebulaTideXEditor::paintTiles (juce::Graphics& g)
{
    if (! compact) drawPanel (g, tilesArea, 14 * u);
    const int first = tilePage * tilesPerPage;
    for (int i = 0; i < tileRects.size(); ++i)
    {
        const int ti = first + i;
        if (ti >= tiles.size()) break;
        const auto& t = tiles.getReference (ti);
        auto r = tileRects.getReference (i);
        const float rad = 12 * u;
        if (t.add)
        {
            juce::Path p; p.addRoundedRectangle (r.reduced (1.0f), rad);
            juce::Path d; const float dash[] = { 6.0f, 5.0f };
            juce::PathStrokeType (1.4f).createDashedStroke (d, p, dash, 2);
            g.setColour (col::dim.withAlpha (0.7f)); g.fillPath (d);
            auto ic = r.withSizeKeepingCentre (r.getHeight() * 0.34f, r.getHeight() * 0.34f).translated (0, -r.getHeight() * 0.08f);
            drawIcon (g, Icon::plus, ic, col::text);
            g.setColour (col::text);
            g.setFont (font (juce::jmin (14.0f * u, r.getHeight() * 0.14f), true));
            g.drawFittedText (t.name, r.withTrimmedTop (r.getHeight() * 0.66f).withTrimmedBottom (r.getHeight() * 0.16f).toNearestInt(), juce::Justification::centred, 1);
            g.setColour (col::dim);
            g.setFont (font (juce::jmin (11.0f * u, r.getHeight() * 0.11f)));
            g.drawFittedText (t.sub, r.withTrimmedTop (r.getHeight() * 0.82f).toNearestInt(), juce::Justification::centredTop, 1);
            continue;
        }
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip; clip.addRoundedRectangle (r, rad);
            g.reduceClipRegion (clip);
            paintTileArt (g, r, t.colour, t.name.hashCode(), t.playing);
            if (t.dim) { g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRect (r); }
            auto shade = r.withTrimmedTop (r.getHeight() * 0.5f);
            juce::ColourGradient sg (juce::Colours::transparentBlack, shade.getX(), shade.getY(), juce::Colours::black.withAlpha (0.7f), shade.getX(), shade.getBottom(), false);
            g.setGradientFill (sg);
            g.fillRect (shade);
            if (pressedTile == ti) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (r); }
        }
        if (t.playing)
        {
            ui::drawBloom (g, r.getCentre(), r.getWidth() * 0.7f, t.colour, 0.2f);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawRoundedRectangle (r.reduced (1.0f), rad, 2.2f);
        }
        else
        {
            g.setColour (t.selected ? t.colour.brighter (0.5f).withAlpha (0.9f) : juce::Colours::white.withAlpha (0.12f));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, t.selected ? 1.6f : 1.0f);
        }
        auto text = r.reduced (10 * u, 8 * u);
        const float ts = juce::jmin (15.0f * u, r.getHeight() * 0.15f);
        auto subR = text.removeFromBottom (ts * 1.1f);
        auto nameR = text.removeFromBottom (ts * 1.35f);
        g.setColour (juce::Colours::white);
        g.setFont (font (ts, true));
        g.drawFittedText (t.name, nameR.toNearestInt(), juce::Justification::bottomLeft, 1, 0.8f);
        g.setColour (juce::Colours::white.withAlpha (0.72f));
        g.setFont (font (ts * 0.78f));
        g.drawFittedText (t.sub, subR.toNearestInt(), juce::Justification::topLeft, 1, 0.8f);
        if (t.playing)
        {
            // a small equaliser in the corner
            auto eq = juce::Rectangle<float> (r.getRight() - 30 * u, r.getY() + 10 * u, 20 * u, 14 * u);
            for (int k = 0; k < 4; ++k)
            {
                const float h = eq.getHeight() * (0.35f + 0.65f * std::abs (std::sin (phase * (3.0f + k) + k)));
                g.fillRect (eq.getX() + k * eq.getWidth() / 4.0f, eq.getBottom() - h, eq.getWidth() / 6.0f, h);
            }
        }
    }
    if (tilePages > 1)
    {
        const float d = 6 * u;
        const float total = tilePages * d * 2.0f;
        float x = tilesArea.getCentreX() - total * 0.5f;
        const float y = compact ? tilesArea.getBottom() - d * 1.1f : tilesArea.getBottom() - 10 * u - 13 * u - d * 0.5f;
        for (int pIdx = 0; pIdx < tilePages; ++pIdx, x += d * 2.0f)
        {
            g.setColour (pIdx == tilePage ? col::accentHi : col::dim.withAlpha (0.4f));
            g.fillEllipse (x, y, d, d);
        }
    }
}

void NebulaTideXEditor::paintBottom (juce::Graphics& g)
{
    drawPanel (g, bottomArea, 14 * u);
    if (keyboardShown) return;
    if (bottom == Bottom::mixer) paintMixer (g);
    else if (bottom == Bottom::loop) paintLoopPanel (g);
    else if (! compact)
    {
        g.setColour (col::dim);
        g.setFont (font (12.0f * u));
        g.drawText ("Tap a scene to bring back its pad, key, loop and tempo. Tap an empty one to save what is playing now.",
                    bottomArea.reduced (16 * u, 12 * u).removeFromTop (34 * u).withTrimmedLeft (470 * u).toNearestInt(), juce::Justification::centredLeft);
    }
}

void NebulaTideXEditor::paintMixer (juce::Graphics& g)
{
    for (int s = 0; s <= NebulaTideXProcessor::numStrips; ++s)
    {
        const auto m = meterRect[s];
        if (m.isEmpty()) continue;
        const bool master = s == NebulaTideXProcessor::numStrips;
        const float lvl = meterShown[s];
        const float db = juce::Decibels::gainToDecibels (lvl, -60.0f);
        const float f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (m, 2.0f);
        auto fill = m.withTop (m.getBottom() - m.getHeight() * f);
        juce::ColourGradient gr (col::red, m.getX(), m.getY(), col::green, m.getX(), m.getBottom(), false);
        gr.addColour (0.25, col::amber);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (fill, 2.0f);
        if (! master && ! proc.isOutputAvailable (proc.strips[s].output.load()))
        {
            g.setColour (col::amber);
            g.fillEllipse (m.getX() - 1.0f, m.getY() - 10.0f, 6.0f, 6.0f);
        }
    }
}

void NebulaTideXEditor::paintLoopPanel (juce::Graphics& g)
{
    const auto& ls = proc.getLoops();
    if (waveRect.isEmpty()) return;
    auto info = waveRect;
    const float titleH = (compact ? 16.0f : 22.0f) * u;
    auto titleR = info.removeFromTop (titleH);
    const auto* data = proc.currentLoopData();
    const int sel = proc.getSelectedLoop();
    if (juce::isPositiveAndBelow (sel, ls.size()))
    {
        const auto& li = ls.getReference (sel);
        g.setColour (col::text);
        g.setFont (font ((compact ? 12.5f : 16.0f) * u, true));
        juce::String t = li.name;
        g.drawFittedText (t, titleR.toNearestInt(), juce::Justification::centredLeft, 1);
        juce::String meta = juce::String (li.bars) + (li.bars == 1 ? " Bar" : " Bars") + juce::String::fromUTF8 (" \xe2\x80\xa2 ") + li.timeSigText()
                          + (li.key.isNotEmpty() ? juce::String::fromUTF8 (" \xe2\x80\xa2 Key ") + li.key : juce::String())
                          + juce::String::fromUTF8 (" \xe2\x80\xa2 ") + juce::String (juce::roundToInt (li.bpm)) + " BPM original";
        g.setColour (col::dim);
        g.setFont (font ((compact ? 10.0f : 12.0f) * u));
        g.drawText (meta, titleR.toNearestInt(), juce::Justification::centredRight);
    }
    else
    {
        g.setColour (col::dim);
        g.setFont (font (13.0f * u));
        g.drawText ("No loop yet. Import one, or get more at amanorsac.studio.", titleR.toNearestInt(), juce::Justification::centredLeft);
    }
    info.removeFromTop (4 * u);
    auto timeR = info.removeFromBottom ((compact ? 12.0f : 16.0f) * u);
    auto w = info;
    drawPanel (g, w, 8 * u, true);
    const double posQ = proc.loopPositionQuarters();
    const double lenQ = juce::isPositiveAndBelow (sel, ls.size()) ? ls.getReference (sel).lengthQuarters() : 8.0;
    const bool counting = proc.isLoopPlaying() && posQ < 0.0;
    const double frac = proc.isLoopPlaying() && ! counting ? std::fmod (posQ, lenQ) / lenQ : 0.0;
    if (data != nullptr && ! data->peaks.isEmpty())
    {
        auto wr = w.reduced (6 * u, 4 * u);
        const int n = data->peaks.size();
        const float bw = wr.getWidth() / n;
        for (int i = 0; i < n; ++i)
        {
            const float h = juce::jmax (1.0f, data->peaks[i] * wr.getHeight() * 0.95f);
            const bool played = (float) i / n < frac;
            g.setColour (played ? col::accentHi : col::cyan.withAlpha (0.55f));
            g.fillRect (wr.getX() + i * bw, wr.getCentreY() - h * 0.5f, juce::jmax (1.0f, bw - 0.6f), h);
        }
        // bar lines
        const auto& li = ls.getReference (sel);
        for (int bIdx = 1; bIdx < li.bars; ++bIdx)
        {
            const float x = wr.getX() + wr.getWidth() * (float) bIdx / li.bars;
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawVerticalLine ((int) x, wr.getY(), wr.getBottom());
        }
        if (proc.isLoopPlaying() && ! counting)
        {
            const float x = wr.getX() + wr.getWidth() * (float) frac;
            g.setColour (juce::Colours::white);
            g.fillRect (x - 1.0f, w.getY() + 2, 2.0f, w.getHeight() - 4);
        }
    }
    else
    {
        g.setColour (col::dim);
        g.setFont (font (12.0f * u));
        g.drawText (ls.isEmpty() ? "No loops" : "Loading...", w.toNearestInt(), juce::Justification::centred);
    }
    if (counting)
    {
        g.setColour (col::amber);
        g.setFont (font (14.0f * u, true));
        g.drawText ("Count-in " + juce::String ((int) std::ceil (-posQ)), w.toNearestInt(), juce::Justification::centred);
    }
    // time
    {
        const double bpm = juce::jmax (1.0, proc.getTempo());
        const double sec = proc.isLoopPlaying() && ! counting ? std::fmod (posQ, lenQ) * 60.0 / bpm : 0.0;
        const double total = lenQ * 60.0 / bpm;
        g.setColour (col::dim);
        g.setFont (font ((compact ? 10.0f : 12.0f) * u));
        g.drawText (mmss (sec) + " / " + mmss (total), timeR.toNearestInt(), juce::Justification::centredLeft);
        juce::String right = proc.getLoopRepeat() ? "Repeat on" : "Plays once";
        if (proc.followingHost()) right << "  |  Following host";
        g.drawText (right, timeR.toNearestInt(), juce::Justification::centredRight);
    }
    if (! compact)
    {
        // label over the scene triggers
        auto r = bottomContent;
        r.removeFromLeft (r.getWidth() * 0.62f + 14 * u);
        g.setColour (col::dim);
        g.setFont (font (11.5f * u, true));
        g.drawText ("SCENE TRIGGERS", r.removeFromTop (18 * u).toNearestInt(), juce::Justification::centredLeft);
    }
}
