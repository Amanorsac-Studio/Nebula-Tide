#include "XLicence.h"

namespace ntxui
{
namespace
{
    constexpr const char* termsUrl = "https://amanorsac.studio/legal";
    constexpr const char* privacyUrl = "https://amanorsac.studio/privacy";
    void layLinks (juce::Rectangle<int> row, std::initializer_list<LinkText*> links)
    {
        int w = -20;
        for (auto* l : links) w += l->idealWidth() + 20;
        int x = row.getCentreX() - w / 2;
        for (auto* l : links) { l->setBounds (x, row.getY(), l->idealWidth(), row.getHeight()); x += l->idealWidth() + 20; }
    }
}

LinkText::LinkText (const juce::String& text, const juce::String& url) : juce::Button (text)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    onClick = [url] { juce::URL (url).launchInDefaultBrowser(); };
}

int LinkText::idealWidth() const { return (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (14.0f), getName())) + 6; }

void LinkText::paintButton (juce::Graphics& g, bool over, bool)
{
    const bool lit = over || hasKeyboardFocus (false);
    g.setColour (lit ? col::text : col::dim);
    g.setFont (font (14.0f));
    g.drawText (getName(), getLocalBounds(), juce::Justification::centred, false);
    g.setColour ((lit ? col::text : col::dim).withAlpha (lit ? 0.9f : 0.35f));
    g.fillRect (3.0f, (float) getHeight() * 0.5f + 9.5f, (float) getWidth() - 6.0f, 1.0f);
}

juce::String timeLeft (const amanorsacstudio::LicenseClient& l)
{
    if (l.getLicenseEndsAt() <= 0) return {};
    const int d = juce::jmax (0, l.daysUntilEnd());
    return juce::String (l.getLicenseKind() == "trial" ? "Trial: " : "Beta: ")
             + (d <= 1 ? juce::String ("last day") : juce::String (d) + " days left");
}

//==============================================================================
KeyScreen::KeyScreen (NebulaTideXProcessor& p, const Backdrop& b)
    : proc (p), behind (b), buy ("Buy Nebula Tide X", NebulaTideXProcessor::productUrl), terms ("Terms", termsUrl), privacy ("Privacy", privacyUrl)
{
    setOpaque (true);
    key.setFont (font (20.0f));
    key.setJustification (juce::Justification::centred);
    key.setInputRestrictions (24, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-");
    key.setTextToShowWhenEmpty ("NEBU-0000-0000-0000", col::dim.withAlpha (0.55f));
    key.setTitle ("License key");
    key.setSelectAllWhenFocused (true);
    key.setText (p.license.getLicenseKey(), false);
    key.onReturnKey = [this] { go.triggerClick(); };
    key.onTextChange = [this] { if (answerBad) say ({}, false); };
    go.onClick = [this] { activate(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &key, &go, &buy, &terms, &privacy }) addAndMakeVisible (c);
    if (const auto why = p.license.getNotice(); why.isNotEmpty()) say (why, true);
}

void KeyScreen::resized()
{
    const bool low = getHeight() < 480;
    card = getLocalBounds().withSizeKeepingCentre (juce::jmin (460, getWidth() - 20), juce::jmin (low ? 312 : 408, getHeight() - 12));
    auto r = card.reduced (low ? 24 : 36, low ? 14 : 30);
    head = r.removeFromTop (low ? 30 : 76);
    r.removeFromTop (low ? 4 : 14);
    words = r.removeFromTop (low ? 38 : 42);
    r.removeFromTop (low ? 8 : 18);
    key.setBounds (r.removeFromTop (low ? 42 : 48));
    r.removeFromTop (low ? 8 : 12);
    go.setBounds (r.removeFromTop (low ? 40 : 46));
    layLinks (r.removeFromBottom (28), { &buy, &terms, &privacy });
    answerArea = r.reduced (0, low ? 2 : 6);
    remake();
}

void KeyScreen::remake()
{
    lens.setShape (card.getWidth(), card.getHeight(), 28.0f);
    lens.update (behind.image(), {}, card.getPosition(), style().stage ? 0.88f : 0.62f);
    repaint();
}

void KeyScreen::paint (juce::Graphics& g)
{
    behind.paint (g);
    lens.paint (g, card.toFloat());

    const bool low = head.getHeight() < 50;
    g.setColour (col::text);
    g.setFont (font (low ? 20.0f : 26.0f, Weight::semibold));
    if (low) g.drawText ("Nebula Tide X", head, juce::Justification::centred, false);
    else
    {
        auto h = head;
        drawLogo (g, h.removeFromTop (30).withSizeKeepingCentre (46, 30).toFloat());
        g.setColour (col::text);
        g.drawText ("Nebula Tide X", h.removeFromBottom (36), juce::Justification::centred, false);
    }
    g.setColour (col::dim);
    g.setFont (font (15.0f));
    g.drawFittedText ("Enter your license key to start playing.\nYou'll find it at amanorsac.studio, under My Apps.", words, juce::Justification::centred, 2, 0.9f);
    if (answer.isNotEmpty())
    {
        g.setColour (answerBad ? juce::Colour (0xffffb3bf) : col::text);
        g.setFont (font (14.0f));
        g.drawFittedText (answer, answerArea, juce::Justification::centred, 4, 0.85f);
    }
}

void KeyScreen::focusKey() { if (isShowing()) key.grabKeyboardFocus(); }

void KeyScreen::say (const juce::String& t, bool bad)
{
    answer = t;
    answerBad = bad;
    repaint();
}

void KeyScreen::activate()
{
    const auto typed = key.getText().trim().toUpperCase();
    if (typed.isEmpty()) { say ("Type or paste your license key first.", true); focusKey(); return; }
    go.setEnabled (false);
    say ("Checking your key...", false);
    proc.license.activate (typed, [safe = juce::Component::SafePointer<KeyScreen> (this)] (amanorsacstudio::LicenseResult r)
    {
        if (safe == nullptr) return;
        safe->go.setEnabled (true);
        // The client's flag decides, not the reply. When it is true the window takes this screen away.
        if (safe->proc.license.isLicensed()) { safe->say ("Activated.", false); return; }
        safe->say (r.message.isNotEmpty() ? r.message : juce::String ("That key didn't activate. Check it and try again."), true);
        safe->focusKey();
    });
}

//==============================================================================
LicencePanel::LicencePanel (NebulaTideXProcessor& p) : proc (p), terms ("Terms", termsUrl), privacy ("Privacy", privacyUrl)
{
    buy.onClick = [] { juce::URL (NebulaTideXProcessor::productUrl).launchInDefaultBrowser(); };
    deactivate.setTooltip ("Frees this computer's place, so the key can be used on another one");
    addChildComponent (buy);
    buy.setVisible (timeLeft (p.license).isNotEmpty());
    addAndMakeVisible (deactivate);
    addAndMakeVisible (terms);
    addAndMakeVisible (privacy);
}

void LicencePanel::resized()
{
    auto r = getLocalBounds();
    auto foot = r.removeFromBottom (40);
    deactivate.setBounds (foot.removeFromLeft (juce::jmin (foot.getWidth() - 110, deactivate.idealWidth())));
    buy.setBounds (foot.removeFromRight (100));
    r.removeFromBottom (12);
    auto links = r.removeFromBottom (28);
    terms.setBounds (links.removeFromLeft (terms.idealWidth()).translated (-3, 0));
    privacy.setBounds (links.translated (14, 0).removeFromLeft (privacy.idealWidth()));
}

void LicencePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    const auto left = timeLeft (proc.license);
    const auto k = proc.license.getLicenseKey();
    g.setColour (col::text);
    g.setFont (font (16.0f, Weight::semibold));
    g.drawText (left.isNotEmpty() ? left : juce::String ("Licensed on this computer"), r.removeFromTop (24), juce::Justification::centredLeft, true);
    g.setColour (col::dim);
    g.setFont (font (14.5f));
    g.drawText (k.length() > 9 ? "Key " + k.substring (0, 5) + "****-****-" + k.getLastCharacters (4) : juce::String(), r.removeFromTop (26), juce::Justification::centredLeft, true);
    const int days = proc.license.daysOfOfflineAccessRemaining();
    if (left.isEmpty())
        g.drawFittedText ("Works without internet for another " + juce::String (days) + (days == 1 ? " day" : " days")
                            + ". Going online renews that by itself.", r.removeFromTop (44), juce::Justification::topLeft, 2, 1.0f);
}
}
