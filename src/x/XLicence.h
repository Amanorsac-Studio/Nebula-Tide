/*
  ==============================================================================
    Nebula Tide X - the key screen, and the panel that shows the license.

    The key screen covers the window while the app is locked. It never decides
    anything: it asks the license client, and the window takes it away when the
    client's flag turns true (studio license standard, section 7).
  ==============================================================================
*/
#pragma once

#include "XTheme.h"
#include "XGlass.h"
#include "XProcessor.h"

namespace ntxui
{
// Words that open a page in the browser.
class LinkText : public juce::Button
{
public:
    LinkText (const juce::String& text, const juce::String& url);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    int idealWidth() const;
};

class KeyScreen : public juce::Component
{
public:
    KeyScreen (NebulaTideXProcessor&, const Backdrop&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}
    void focusKey();
    void remake();                                  // after the light behind it has moved

private:
    void activate();
    void say (const juce::String&, bool bad);

    NebulaTideXProcessor& proc;
    const Backdrop& behind;
    Lens lens;
    juce::Rectangle<int> card, head, words, answerArea;
    juce::TextEditor key;
    Btn go { "Activate", Btn::Look::accent };
    LinkText buy, terms, privacy;
    juce::String answer;
    bool answerBad = false;
};

// More > License.
class LicencePanel : public juce::Component
{
public:
    explicit LicencePanel (NebulaTideXProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int idealHeight = 232;
    Btn deactivate { "Deactivate this computer", Btn::Look::onTile }, buy { "Buy it", Btn::Look::accent };

private:
    NebulaTideXProcessor& proc;
    LinkText terms, privacy;
};

// "Trial: 5 days left", or nothing for a licence without an end.
juce::String timeLeft (const amanorsacstudio::LicenseClient&);
}
