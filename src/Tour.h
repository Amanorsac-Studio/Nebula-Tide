#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace colours { extern const juce::Colour bgDeep, foam, textDim; extern juce::Colour bgMid, sea, seaBright; }
namespace ui
{
    juce::Font titleFont (float);
    juce::Font labelFont (float);
    juce::Font bodyFont  (float);
}

//==============================================================================
// ── The tour ──────────────────────────────────────────────────────────────
//
// A handful of steps on first launch. Everything dims except the one control
// the step is about, which stays lit with a line of text beside it. NEXT
// moves on; SKIP ends it. Each step may open or close a panel first, so a
// button inside Settings or Setlist can be pointed at too.
class TourOverlay : public juce::Component
{
public:
    struct Step
    {
        juce::Component* target = nullptr;
        juce::String title, text;
        std::function<void()> before;   // opens whatever the target lives in
    };

    explicit TourOverlay (std::function<void()> onFinished) : finished (std::move (onFinished))
    {
        setInterceptsMouseClicks (true, true);
        nextBtn.setColour (juce::TextButton::textColourOffId, colours::foam);
        nextBtn.setColour (juce::TextButton::buttonColourId, colours::sea.withAlpha (0.45f));
        skipBtn.setColour (juce::TextButton::textColourOffId, colours::textDim);
        nextBtn.onClick = [this] { advance(); };
        skipBtn.onClick = [this] { end(); };
        addAndMakeVisible (nextBtn);
        addAndMakeVisible (skipBtn);
    }

    void addStep (juce::Component* target, const juce::String& title, const juce::String& text,
                  std::function<void()> before = {})
    {
        steps.add ({ target, title, text, std::move (before) });
    }

    void start()
    {
        index = -1;
        advance();
    }

    void paint (juce::Graphics& g) override
    {
        const auto spot = spotlight();
        // dim everything but the spotlight
        juce::Path shade;
        shade.addRectangle (getLocalBounds().toFloat());
        if (! spot.isEmpty())
            shade.addRoundedRectangle (spot, 10.0f);
        shade.setUsingNonZeroWinding (false);
        g.setColour (juce::Colours::black.withAlpha (0.72f));
        g.fillPath (shade);
        if (! spot.isEmpty())
        {
            g.setColour (colours::seaBright.withAlpha (0.9f));
            g.drawRoundedRectangle (spot, 10.0f, 1.5f);
        }

        // the caption
        const auto box = captionBounds().toFloat();
        g.setColour (juce::Colour (0xff031420).withAlpha (0.98f));
        g.fillRoundedRectangle (box, 12.0f);
        g.setColour (colours::seaBright.withAlpha (0.4f));
        g.drawRoundedRectangle (box.reduced (0.5f), 12.0f, 1.0f);

        if (index >= 0 && index < steps.size())
        {
            auto in = captionBounds().reduced (18, 14);
            g.setColour (colours::textDim);
            g.setFont (ui::labelFont (10.0f));
            g.drawText (juce::String (index + 1) + " / " + juce::String (steps.size()), in.removeFromTop (14), juce::Justification::centredRight);
            g.setColour (colours::foam);
            g.setFont (ui::labelFont (14.0f));
            g.drawText (steps[index].title, in.removeFromTop (22), juce::Justification::centredLeft);
            in.removeFromTop (4);
            g.setColour (colours::textDim.brighter (0.3f));
            g.setFont (ui::bodyFont (12.5f));
            g.drawFittedText (steps[index].text, in.withTrimmedBottom (36), juce::Justification::topLeft, 4);
        }
    }

    void resized() override
    {
        auto in = captionBounds().reduced (18, 14);
        auto row = in.removeFromBottom (28);
        nextBtn.setBounds (row.removeFromRight (90));
        row.removeFromRight (8);
        skipBtn.setBounds (row.removeFromRight (70));
    }

    void mouseDown (const juce::MouseEvent&) override {}   // swallowed: nothing underneath reacts

private:
    juce::Rectangle<float> spotlight() const
    {
        if (index < 0 || index >= steps.size()) return {};
        auto* t = steps[index].target;
        if (t == nullptr || ! t->isShowing()) return {};
        return getLocalArea (t, t->getLocalBounds()).toFloat().expanded (8.0f, 6.0f);
    }

    juce::Rectangle<int> captionBounds() const
    {
        const int w = juce::jmin (380, getWidth() - 40), h = 150;
        const auto spot = spotlight().toNearestInt();
        if (spot.isEmpty())
            return getLocalBounds().withSizeKeepingCentre (w, h);
        // below the target when there is room, else above; kept inside the window
        int x = juce::jlimit (20, juce::jmax (20, getWidth() - w - 20), spot.getCentreX() - w / 2);
        int y = spot.getBottom() + 14;
        if (y + h > getHeight() - 20) y = spot.getY() - h - 14;
        if (y < 20) y = 20;
        return { x, y, w, h };
    }

    void advance()
    {
        ++index;
        if (index >= steps.size()) { end(); return; }
        if (steps[index].before) steps[index].before();
        nextBtn.setButtonText (index == steps.size() - 1 ? "DONE" : "NEXT");
        toFront (true);
        resized();
        repaint();
    }

    void end()
    {
        index = steps.size();
        if (finished) finished();
    }

    std::function<void()> finished;
    juce::Array<Step> steps;
    int index = -1;
    juce::TextButton nextBtn { "NEXT" }, skipBtn { "SKIP" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TourOverlay)
};
