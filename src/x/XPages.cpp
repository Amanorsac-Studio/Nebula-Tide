/*
  ==============================================================================
    Nebula Tide X - the pages and the strips that stay put. See XPages.h.
  ==============================================================================
*/
#include "XPages.h"

namespace ntxui
{
using P = NebulaTideXProcessor;

//==============================================================================
juce::String transitionKind (const juce::String& name)
{
    const auto n = name.toLowerCase();
    auto has = [&n] (std::initializer_list<const char*> words) { for (auto* w : words) if (n.contains (w)) return true; return false; };
    juce::StringArray words;
    words.addTokens (n, " -_", {});
    const bool build = has ({ "burst", "fill", "build", "roll" });
    for (auto* w : { "agogo", "chime", "chimes", "clap", "clav", "clave", "hh", "hat", "hihat", "rim", "shaker", "snap", "tamb", "tambourine", "cowbell", "conga", "bongo" })
        if (! build && words.contains (w)) return "Percussion";
    if (words.contains ("sub")) return "Drops & impacts";
    if (has ({ "clapping", "applause", "crowd" })) return "Atmosphere";
    if (has ({ "fill", "snare", "tom ", "clap", "drum roll" })) return "Fills";
    if (has ({ "impact", "drop", "boom", "hit", "tape stop", "sub " })) return "Drops & impacts";
    if (has ({ "downlift", "sweep", "whoosh", "fall" })) return "Sweeps";
    if (has ({ "riser", "rise", "swell", "uplift", "build" })) return "Risers";
    return "Atmosphere";
}

juce::Colour transitionColour (const juce::String& kind)
{
    return kind == "Risers" ? col::cyan : kind == "Drops & impacts" ? col::orange : kind == "Sweeps" ? col::pink
         : kind == "Fills" ? col::yellow : kind == "Percussion" ? col::lime : kind == "Yours" ? col::violet : col::green;
}

juce::String loopFamily (const ntx::LoopInfo& l)
{
    if (l.isUser) return "Yours";
    return l.name.contains (" - ") ? l.name.upToFirstOccurrenceOf (" - ", false, false) : juce::String ("Other");
}

juce::String loopShortName (const ntx::LoopInfo& l) { return l.isUser || ! l.name.contains (" - ") ? l.name : l.name.fromFirstOccurrenceOf (" - ", false, false); }

juce::Colour loopColour (const juce::String& f)
{
    static const std::map<juce::String, juce::Colour> known { { "African Praise", col::orange }, { "6-8 Praise", col::green }, { "Contemporary Praise", col::cyan },
        { "Slow Worship", col::violet }, { "Shout", col::yellow }, { "Reggae", col::lime }, { "Odd Meter", col::pink }, { "Yours", col::violet } };
    auto it = known.find (f);
    return it != known.end() ? it->second : col::cyan;
}

juce::String tidyName (const juce::String& n) { const auto t = n.trim(); return t.substring (0, 1).toUpperCase() + t.substring (1); }

juce::String bpmText (double v)
{
    const double r = std::round (v * 10.0) / 10.0;
    return std::abs (r - std::round (r)) < 0.05 ? juce::String (juce::roundToInt (r)) : juce::String (r, 1);
}

juce::Colour padColour (juce::Colour c)
{
    float h, s, b;
    c.getHSB (h, s, b);
    return juce::Colour::fromHSV (h, juce::jlimit (0.0f, 0.68f, s), juce::jmax (0.88f, b), 1.0f);
}

//==============================================================================
void Tiles::fit (int width, int viewHeight, bool slim)
{
    compact = slim;
    gap = slim ? 7 : 10;
    const int ideal = slim ? 168 : 238 + juce::jmax (0, width - 1300) / 8;         // bigger to read on a big screen
    columns = juce::jmax (2, juce::roundToInt ((float) (width + gap) / (float) (ideal + gap)));
    tileW = (width - gap * (columns - 1)) / columns;
    // Whole rows when they fit the window, otherwise a comfortable height and a scroll.
    const int lowest = slim ? 76 : 98, rows = juce::jmax (1, (tiles.size() + columns - 1) / columns);
    const int filled = (viewHeight - gap * (rows - 1)) / rows;
    const int showing = juce::jmax (1, (viewHeight + gap) / (lowest + gap));
    tileH = filled >= lowest ? juce::jmin (filled, slim ? 110 : 148) : juce::jmin ((viewHeight - gap * (showing - 1)) / showing, slim ? 110 : 148);
    setSize (width, juce::jmax (viewHeight, rows * (tileH + gap) - gap));
    ++stamp;
    repaint();
}

juce::Rectangle<int> Tiles::boundsOf (int i) const { 
    // the odd pixels are shared out, so the last column ends where the page does
    const int c = i % columns, x = c * (getWidth() + gap) / columns;
    return { x, (i / columns) * (tileH + gap), (c + 1) * (getWidth() + gap) / columns - gap - x, tileH };
}

int Tiles::at (juce::Point<int> p) const
{
    for (int i = 0; i < tiles.size(); ++i) if (boundsOf (i).contains (p)) return i;
    return -1;
}

void Tiles::setTiles (juce::Array<Tile> next)
{
    const bool same = next.size() == tiles.size();
    if (same)
        for (int i = 0; i < next.size(); ++i)
            if (! (next.getReference (i) == tiles.getReference (i))) touched (boundsOf (i));
    tiles.swapWith (next);
    if (! same) { hover = pressed = given = -1; ++stamp; repaint(); }
}

void Tiles::touched (juce::Rectangle<int> r)
{
    repaint (r.expanded (2));
    if (r.getY() < clear.getStart() || r.getBottom() > clear.getEnd()) soiled = true;
}

void Tiles::lights (juce::Component& window, juce::Array<Spot>& out) const
{
    for (int i = 0; i < tiles.size(); ++i)
    {
        const auto& t = tiles.getReference (i);
        if (t.level <= 0.0f) continue;
        const auto r = window.getLocalArea (this, boundsOf (i)).toFloat();
        if (r.getBottom() < 0.0f || r.getY() > (float) window.getHeight()) continue;
        out.add ({ r.getX() + r.getWidth() * (t.pad ? 0.5f : t.level), r.getCentreY(), (float) window.getWidth() * 0.21f, t.colour, t.pad ? 0.34f : 0.5f });
    }
}

void Tiles::tick()
{
    phase += 0.03f;
    if (hover >= 0 && hover < tiles.size() && rested < 4 && ++rested == 4 && onRest) onRest (tiles[hover]);
    if (soiled && ++beats % 4 == 0) { ++stamp; soiled = false; }     // a blur need not follow every step
    if (pressed >= 0 && juce::Time::getMillisecondCounter() - pressedAt > 550) openMenu (pressed);
    for (int i = 0; i < tiles.size(); ++i)
    {
        const auto& t = tiles.getReference (i);
        if (t.waiting || (t.pad && t.level > 0.0f)) touched (boundsOf (i));
    }
}

void Tiles::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    for (int i = 0; i < tiles.size(); ++i)
    {
        const auto b = boundsOf (i);
        if (! b.intersects (clip)) continue;
        const auto& t = tiles.getReference (i);
        const auto r = b.toFloat();
        const float rad = compact ? 14.0f : 18.0f;
        juce::Graphics::ScopedSaveState whole (g);
        if (i == given) g.addTransform (give.transform (r));
        if (t.index < 0)
        {
            drawCard (g, r, rad, i == hover);
            drawIcon (g, Icon::plus, r.withSizeKeepingCentre (20.0f, 20.0f).translated (0, -14.0f), col::dim);
            g.setColour (col::text.withAlpha (0.85f));
            g.setFont (font (compact ? 13.0f : 14.0f, Weight::semibold));
            g.drawFittedText (t.name, r.withTrimmedTop (r.getHeight() * 0.5f).toNearestInt(), juce::Justification::centred, 1);
            continue;
        }
        if (t.level < 0.999f) paintKept (g, i, r, false);
        if (t.wave != nullptr && t.level > 0.0f)
        {
            // as far as the sound has got, the same shape again but brighter, up to the playhead
            const auto w = waveArea (r);
            const float x = w.getX() + w.getWidth() * juce::jmin (1.0f, t.level);
            {
                juce::Graphics::ScopedSaveState keep (g);
                if (t.level < 0.999f) g.reduceClipRegion (b.withRight (juce::jmax (b.getX() + 1, juce::roundToInt (x))));
                paintKept (g, i, r, true);
            }
            g.setColour (t.colour);
            g.drawRoundedRectangle (r.reduced (0.75f), rad - 0.75f, 1.5f);
            if (t.level < 0.999f) drawPlayhead (g, x, w.expanded (0.0f, 2.0f));       // a texture goes round and round: all lit, no place in it
        }
        else if (t.level > 0.0f)
        {
            // the tide: the same tile again in its own colour, as far as the sound has got
            juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (b.withWidth (juce::jmax (1, juce::roundToInt ((float) b.getWidth() * t.level))));
            paintKept (g, i, r, true);
        }
        if (i == given) give.paint (g, r, rad);
        if (moving >= 0)
        {
            if (i == moving) { g.setColour (col::bg.withAlpha (0.55f)); g.fillRoundedRectangle (r, rad); g.setColour (col::accent); g.drawRoundedRectangle (r.reduced (1.0f), rad - 1.0f, 2.0f); }
            else if (i == target)                                   // where it will go
            {
                g.setColour (col::accent);
                g.fillRoundedRectangle (after ? r.getRight() - 4.0f : r.getX(), r.getY() + 6.0f, 4.0f, r.getHeight() - 12.0f, 2.0f);
            }
        }
        if (t.waiting)
        {
            g.setColour (t.colour.withAlpha (0.45f + 0.55f * (0.5f + 0.5f * std::sin (phase * 7.0f))));
            g.drawRoundedRectangle (r.reduced (1.0f), rad - 1.0f, 2.0f);
        }
        else if (t.chosen && t.level <= 0.0f)
        {
            g.setColour (t.colour.withAlpha (0.8f));
            g.drawRoundedRectangle (r.reduced (0.75f), rad - 0.75f, 1.5f);
        }
    }
}

void Tiles::paintFace (juce::Graphics& g, const Tile& t, juce::Rectangle<float> r, bool full, bool over) const
{
    const float rad = compact ? 14.0f : 18.0f;
    if (full && t.wave != nullptr)
    {
        drawCard (g, r, rad, false);
        g.setColour (t.colour.withAlpha (0.3f));
        g.fillRoundedRectangle (r, rad);
        paintTile (g, t, r, true, over);
        return;
    }
    if (full)
    {
        juce::ColourGradient wet (t.colour.interpolatedWith (juce::Colours::white, 0.42f), 0, r.getY(), t.colour, 0, r.getBottom(), false);
        wet.addColour (0.45, t.colour);
        g.setGradientFill (wet);
        g.fillRoundedRectangle (r, rad);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.75f), r.getY(), juce::Colours::white.withAlpha (0.12f), r.getBottom()));
        g.drawRoundedRectangle (r.reduced (0.6f), rad - 0.6f, 1.2f);
    }
    else drawCard (g, r, rad, over);
    paintTile (g, t, r, full, over);
}

void Tiles::paintKept (juce::Graphics& g, int i, juce::Rectangle<float> r, bool full)
{
    auto t = tiles[i];
    t.level = 0.0f; t.waiting = t.chosen = false;
    const bool over = i == hover;
    if (Picture::drawingInMemory (g) || (full && t.pad)) { paintFace (g, t, r, full, over); return; }      // a playing pad moves

    if (kept.size() != (size_t) tiles.size()) { kept.clear(); kept.resize ((size_t) tiles.size()); }
    auto& k = kept[(size_t) i];
    const float scale = juce::jmax (1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::jmax (1, juce::roundToInt (r.getWidth() * scale)), h = juce::jmax (1, juce::roundToInt (r.getHeight() * scale));
    auto fits = [w, h] (const Picture& p) { return p.isValid() && p.get().getWidth() == w && p.get().getHeight() == h; };
    if (k.scale != scale || ! (k.tile == t)) { k.quiet.set ({}); k.full.set ({}); k.tile = t; k.scale = scale; }
    if (k.over != over) { k.quiet.set ({}); k.full.set ({}); k.over = over; }
    auto& p = full ? k.full : k.quiet;
    if (! fits (p))
    {
        juce::Image made (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        p.set (made);
        juce::Graphics m (made);
        m.addTransform (juce::AffineTransform::scale (scale));
        paintFace (m, t, r.withZeroOrigin(), full, over);
    }
    p.draw (g, juce::AffineTransform::scale (1.0f / scale).translated (r.getX(), r.getY()));
}

// Where the waveform sits in a tile: the same sums as paintTile makes.
juce::Rectangle<float> Tiles::waveArea (juce::Rectangle<float> r) const
{
    auto in = r.reduced (compact ? 11.0f : 15.0f, compact ? 8.0f : 12.0f);
    in.removeFromTop (compact ? 17.0f : 19.0f);
    in.removeFromBottom (16.0f);
    const auto body = in.reduced (0.0f, compact ? 4.0f : 7.0f);
    return body.withSizeKeepingCentre (body.getWidth(), juce::jmin (body.getHeight(), 64.0f));
}

void Tiles::paintTile (juce::Graphics& g, const Tile& t, juce::Rectangle<float> r, bool sounding, bool over) const
{
    const bool lit = sounding && t.wave == nullptr;            // words stay light on the tint
    const auto strong = lit ? col::ink : (t.unavailable ? col::dim : col::text);
    const auto quiet = lit ? col::ink.withAlpha (0.78f) : col::dim;
    auto in = r.reduced (compact ? 11.0f : 15.0f, compact ? 8.0f : 12.0f);
    auto top = in.removeFromTop (compact ? 17.0f : 19.0f);
    auto foot = in.removeFromBottom (16.0f);

    if (over)
    {
        drawIcon (g, Icon::dots, top.removeFromRight (18.0f).withSizeKeepingCentre (16.0f, 16.0f), quiet);
        if (onDragOut) { top.removeFromRight (compact ? 8.0f : 5.0f); drawIcon (g, Icon::grip, top.removeFromRight (18.0f).withSizeKeepingCentre (16.0f, 16.0f), quiet); top.removeFromRight (2.0f); }
    }
    else if (t.hint.isNotEmpty())
    {
        g.setColour (quiet.withMultipliedAlpha (0.7f));
        g.setFont (font (12.0f));
        g.drawText (t.hint, top.removeFromRight (14.0f), juce::Justification::centredRight, false);
    }
    if (t.star)   { drawIcon (g, Icon::starOn, top.removeFromRight (18.0f).withSizeKeepingCentre (14.0f, 14.0f), lit ? col::ink : col::yellow); top.removeFromRight (2.0f); }
    if (t.looped) { drawIcon (g, Icon::repeat, top.removeFromRight (18.0f).withSizeKeepingCentre (14.0f, 14.0f), strong); top.removeFromRight (2.0f); }
    g.setColour (strong);
    g.setFont (font (compact ? 13.5f : 15.0f, Weight::semibold));
    g.drawText (t.name, top, juce::Justification::centredLeft, true);

    auto body = in.reduced (0.0f, compact ? 4.0f : 7.0f);
    if (t.pad)
    {
        // a pad has no beginning or end, so it gets a slow swell instead of a waveform
        const int seed = t.name.hashCode() & 0xff;
        juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (r.toNearestInt());
        for (int k = 0; k < 3; ++k)
        {
            juce::Path p;
            const float a = body.getHeight() * (0.34f - 0.07f * (float) k), move = lit ? phase * (0.7f + 0.2f * (float) k) : 0.0f;
            for (int i = 0; i <= 40; ++i)
            {
                const float f = (float) i / 40.0f;
                const float y = body.getCentreY() + a * std::sin (f * (5.0f + (float) (seed % 4)) + (float) seed + (float) k * 1.1f + move)
                                                  * (0.55f + 0.45f * std::sin (f * 3.1f + (float) seed * 0.5f + move * 0.4f));
                if (i == 0) p.startNewSubPath (body.getX(), y); else p.lineTo (body.getX() + body.getWidth() * f, y);
            }
            g.setColour (lit ? col::ink.withAlpha (0.75f - 0.2f * (float) k) : t.colour.withAlpha ((t.unavailable ? 0.35f : 0.95f) - 0.28f * (float) k));
            g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    else if (t.wave != nullptr)
    {
        const auto c = sounding ? t.colour.interpolatedWith (juce::Colours::white, 0.5f) : t.colour;
        drawWave (g, *t.wave, waveArea (r), c, sounding ? t.colour.interpolatedWith (juce::Colours::white, 0.18f) : c.interpolatedWith (col::tile, 0.24f));
    }
    else
    {
        g.setColour (quiet.withAlpha (0.25f));
        g.fillRect (body.withSizeKeepingCentre (body.getWidth(), 1.5f));
    }

    g.setColour (quiet);
    g.setFont (font (12.5f));
    const float rw = juce::GlyphArrangement::getStringWidth (font (12.5f), t.right) + 2.0f;
    g.drawText (t.right, foot.removeFromRight (juce::jmin (rw, foot.getWidth())), juce::Justification::centredRight, false);
    g.drawText (t.left, foot.withTrimmedRight (6.0f), juce::Justification::centredLeft, true);
}

void Tiles::openMenu (int i)
{
    pressed = -1;
    give.release();
    if (juce::isPositiveAndBelow (i, tiles.size()) && tiles.getReference (i).index >= 0 && onMenu)
        onMenu (tiles[i], localAreaToGlobal (boundsOf (i)));
}

void Tiles::arrange (bool on)
{
    arranging = on;
    moving = target = pressed = -1;
    setMouseCursor (on ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    setViewportIgnoreDragFlag (on);                     // a finger moves the tile, not the page
    repaint();
}

void Tiles::mouseDrag (const juce::MouseEvent& e)
{
    if (pulled >= 0)
    {
        if (e.getDistanceFromDragStart() < 4 || ! juce::isPositiveAndBelow (pulled, tiles.size())) return;
        const auto t = tiles[pulled];
        pulled = -1;
        if (onDragOut) onDragOut (t);
        return;
    }
    if (moving < 0) return;
    if (auto* v = findParentComponentOfClass<juce::Viewport>())
    {
        const auto p = v->getLocalPoint (this, e.getPosition());
        v->autoScroll (p.x, p.y, 90, 12);
    }
    const int i = at (e.getPosition());
    if (i < 0) return;
    const bool later = e.x > boundsOf (i).getCentreX();
    if (i == target && later == after) return;
    target = i; after = later;
    repaint();
}

void Tiles::mouseDown (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i < 0) return;
    if (arranging && ! e.mods.isPopupMenu()) { moving = target = i; after = false; repaint(); return; }
    const bool dots = hover == i && boundsOf (i).removeFromTop (36).removeFromRight (36).contains (e.getPosition());
    if (e.mods.isPopupMenu() || (dots && ! e.source.isTouch() && tiles.getReference (i).index >= 0)) { openMenu (i); return; }
    if (onDragOut && hover == i && ! e.source.isTouch() && tiles.getReference (i).index >= 0 && gripOf (i).contains (e.getPosition())) { pulled = i; return; }
    if (given != i && given >= 0) repaint (boundsOf (given).expanded (3));
    given = i;
    give.press (e.position, 0.965f);
    if (onPress && ! e.source.isTouch() && tiles.getReference (i).index >= 0)
    {
        // on time: the sound starts with the press, not the release
        if (onTap) onTap (tiles[i]);
        return;
    }
    pressed = i;
    pressedAt = juce::Time::getMillisecondCounter();
}

void Tiles::mouseUp (const juce::MouseEvent& e)
{
    if (moving >= 0)
    {
        const int from = moving, to = target;
        moving = target = -1;
        repaint();
        if (from != to && from < tiles.size() && juce::isPositiveAndBelow (to, tiles.size()) && onMove)
        {
            const auto a = tiles[from], b = tiles[to];
            onMove (a, b, after);
        }
        return;
    }
    pulled = -1;
    const int i = pressed;
    pressed = -1;
    give.release();
    if (i >= 0 && i == at (e.getPosition()) && e.getDistanceFromDragStart() < 12 && onTap) onTap (tiles[i]);
}

void Tiles::mouseMove (const juce::MouseEvent& e)
{
    if (e.source.isTouch()) return;
    const int i = at (e.getPosition());
    if (const bool grip = onDragOut && ! arranging && i >= 0 && tiles.getReference (i).index >= 0 && gripOf (i).contains (e.getPosition()); grip != onGrip)
    {
        onGrip = grip;
        if (! arranging) setMouseCursor (grip ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
    if (i == hover) return;
    if (hover >= 0) repaint (boundsOf (hover));
    hover = i;
    rested = 0;
    if (hover >= 0) repaint (boundsOf (hover));
}

void Tiles::mouseExit (const juce::MouseEvent&) { if (hover >= 0) repaint (boundsOf (hover)); hover = -1; onGrip = false; }

//==============================================================================
LibraryPage::LibraryPage (Kind k, NebulaTideXProcessor& p, Host& h) : kind (k), proc (p), host (h), addBtn ("", Btn::Look::soft, Icon::plus)
{
    content.addAndMakeVisible (filter);
    filter.onChoose = [this] (int i) { filterName = filter.getChips()[i].text; view.setViewPosition (0, 0); build(); resized(); };

    addBtn.setButtonText (kind == pads ? "New pad" : "Import");
    addBtn.iconSize = 15.0f;
    addBtn.onClick = [this]
    {
        if (kind == pads) { host.openStudio(); return; }
       #if ! JUCE_IOS
        if (kind == loops)
        {
            juce::PopupMenu m;
            m.addItem (1, "Choose loop files...");
            m.addItem (2, "Get more loops at amanorsac.studio");
            host.menu (m, addBtn.getScreenBounds(), [this] (int r)
            {
                if (r == 1) host.browseFor (loops);
                if (r == 2) juce::URL (NebulaTideXProcessor::storeUrl).launchInDefaultBrowser();
            });
            return;
        }
       #endif
        host.browseFor (kind);
    };
    content.addAndMakeVisible (addBtn);

    if (kind == transitions)
    {
        launch.segmented = true;
        launch.setChips ({ { "Now" }, { "Beat" }, { "Bar" } });
        launch.selected = proc.launchOn.load();
        launch.onChoose = [this] (int i) { proc.launchOn.store (i); };
        content.addAndMakeVisible (launch);
        launchLabel.setText ("Start on", juce::dontSendNotification);
        launchLabel.setFont (font (13.5f));
        launchLabel.setColour (juce::Label::textColourId, col::dim);
        launchLabel.setJustificationType (juce::Justification::centredRight);
        content.addAndMakeVisible (launchLabel);
        content.addAndMakeVisible (arrangeBtn);
        arrangeBtn.setTooltip ("Drag transitions into the order you want");
        arrangeBtn.onClick = [this]
        {
            arrangeBtn.set (! arrangeBtn.lit, arrangeBtn.lit ? "Arrange" : "Done");
            tiles.arrange (arrangeBtn.lit);
            if (arrangeBtn.lit) host.say ("Drag transitions into the order you want. Keys 1 to 0 and MIDI follow it.");
            resized();
        };
        tiles.onMove = [this] (const Tiles::Tile& t, const Tiles::Tile& b, bool later) { proc.moveTransition (t.index, b.index, later); build(); };
    }
    if (kind == loops)
    {
        tiles.onRest = [this] (const Tiles::Tile& t) { if (t.index >= 0) proc.prefetchLoop (t.index); };
        content.addAndMakeVisible (sortBtn);
        sortBtn.onClick = [this] { byTempo = ! byTempo; sortBtn.set (false, byTempo ? "Sort: tempo" : "Sort: name"); build(); resized(); };
    }
    if (kind == pads)
    {
        sound = std::make_unique<PadSound> (proc, host);
        content.addChildComponent (soundBtn);
        soundBtn.onClick = [this] { showSound = ! showSound; soundBtn.set (showSound); resized(); };
    }

    empty.setFont (font (15.0f));
    empty.setColour (juce::Label::textColourId, col::dim);
    empty.setJustificationType (juce::Justification::centred);
    empty.setInterceptsMouseClicks (false, false);
    content.addChildComponent (empty);

    content.addAndMakeVisible (tiles);
    view.setViewedComponent (&content, false);
    view.setScrollBarsShown (false, false, true, false);
    view.moved = [this] { moved(); };
    bar.setAutoHide (true);
    bar.addListener (this);
    view.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
    addAndMakeVisible (view);
    addAndMakeVisible (bar);
    if (sound != nullptr) addChildComponent (*sound);
    tiles.onTap = [this] (const Tiles::Tile& t) { tapped (t); };
    tiles.onMenu = [this] (const Tiles::Tile& t, juce::Rectangle<int> r) { openMenu (t, r); };
    if (host.canDragOut()) tiles.onDragOut = [this] (const Tiles::Tile& t) { host.dragSound (noteKind(), t.index, tiles, Host::Out::drag); };
    build();
}

LibraryPage::~LibraryPage() = default;

void LibraryPage::resized()
{
    const bool slim = host.isCompact();
    auto area = clear.isEmpty() ? getLocalBounds() : clear;
    view.setBounds (getLocalBounds());
    auto tools = area.removeFromTop (slim ? 32 : 36);
    area.removeFromTop (slim ? 7 : 12);

    if (slim) addBtn.setButtonText ({});
    else if (addBtn.getButtonText().isEmpty()) addBtn.setButtonText (kind == pads ? "New pad" : "Import");
    addBtn.setBounds (tools.removeFromRight (slim ? 36 : addBtn.idealWidth()));
    addBtn.setTooltip (kind == pads ? "Make a pad in the Studio" : "Bring in your own audio files, or drop them on the page");
    tools.removeFromRight (8);
    if (kind == transitions)
    {
        arrangeBtn.setVisible (! slim || arrangeBtn.lit);      // a tile's menu can move it too
        if (arrangeBtn.isVisible()) { arrangeBtn.setBounds (tools.removeFromRight (juce::jmax (84, arrangeBtn.idealWidth()))); tools.removeFromRight (8); }
        launch.setBounds (tools.removeFromRight (launch.idealWidth()));
        launchLabel.setVisible (tools.getWidth() > filter.idealWidth() + 80);
        launchLabel.setBounds (tools.removeFromRight (launchLabel.isVisible() ? 74 : 8));
    }
    if (kind == loops) { sortBtn.setBounds (tools.removeFromRight (juce::jmax (sortBtn.idealWidth(), 108))); tools.removeFromRight (8); }
    if (kind == pads)
    {
        soundBtn.setVisible (slim);
        if (slim) { soundBtn.setBounds (tools.removeFromRight (soundBtn.idealWidth())); tools.removeFromRight (8); }
        const bool show = ! slim || showSound;
        sound->setVisible (show);
        if (show) { sound->setBounds (slim ? area : area.removeFromRight (juce::jlimit (270, 330, area.getWidth() / 4))); if (! slim) area.removeFromRight (14); }
        tiles.setVisible (! slim || ! showSound);
    }
    filter.showCounts = true;
    filter.showCounts = filter.idealWidth() <= tools.getWidth();
    filter.setBounds (tools);
    filter.resized();
    tiles.fit (area.getWidth(), area.getHeight(), slim);
    tiles.setTopLeftPosition (area.getPosition());
    empty.setBounds (area);
    content.setSize (getWidth(), tiles.isVisible() ? tiles.getBottom() + getHeight() - area.getBottom() : getHeight());
    bar.setBounds (area.getRight() + 5, area.getY(), 9, area.getHeight());
    moved();
}

void LibraryPage::moved()
{
    const auto area = clear.isEmpty() ? getLocalBounds() : clear;
    const int y = view.getViewPositionY();
    bar.setRangeLimits (0.0, (double) juce::jmax (0, content.getHeight() - getHeight()) + bar.getHeight(), juce::dontSendNotification);
    bar.setCurrentRange ((double) y, (double) bar.getHeight(), juce::dontSendNotification);
    tiles.clear = { area.getY() + y - tiles.getY(), area.getBottom() + y - tiles.getY() };
    ++tiles.stamp;
}

void LibraryPage::refresh() { build(); if (sound != nullptr) sound->refresh(); resized(); }

void LibraryPage::tick()
{
    if (kind == transitions && launch.selected != proc.launchOn.load()) { launch.selected = proc.launchOn.load(); launch.repaint(); }
    build();
    tiles.tick();
    if (sound != nullptr && sound->isVisible()) sound->tick();
}

void LibraryPage::build()
{
    juce::Array<Tiles::Tile> out;
    juce::Array<Chips::Chip> chips;
    chips.add ({ "All", {}, 0 });
    std::map<juce::String, int> count;
    auto wanted = [this] (const juce::String& group) { return filterName == "All" || filterName == group; };

    if (kind == transitions)
    {
        const juce::StringArray order { "Risers", "Drops & impacts", "Sweeps", "Fills", "Percussion", "Atmosphere", "Yours" };
        const auto& list = proc.getAuxSounds (0);
        juce::Array<std::pair<int, int>> sorted;                   // group, index
        for (int i : proc.transitionOrder())
        {
            const auto group = NebulaTideProcessor::isUserAux (list.getReference (i)) ? juce::String ("Yours") : transitionKind (list.getReference (i).name);
            ++count[group];
            if (wanted (group)) sorted.add ({ order.indexOf (group), i });
        }
        for (auto& [group, i] : sorted)
        {
            Tiles::Tile t;
            t.index = i;
            t.name = list.getReference (i).name.trim();
            t.left = order[group];
            t.colour = transitionColour (t.left);
            if (auto* th = proc.auxThumb (0, i)) { t.wave = th->wave; if (th->seconds > 0.0) t.right = juce::String (th->seconds, 1) + " s"; }
            const float pr = proc.transitionProgress (i);
            t.waiting = pr == ntx::OneShots::waiting;
            t.level = juce::jmax (0.0f, pr);
            if (pr >= 0.0f) t.level = juce::jmax (0.004f, t.level);
            t.looped = proc.isTransitionLooped (list.getReference (i).name);
           #if ! (JUCE_IOS || JUCE_ANDROID)
            if (filterName == "All" && out.size() < 10) t.hint = juce::String ((out.size() + 1) % 10);
           #endif
            out.add (t);
        }
        for (auto& g : order) if (count[g] > 0) chips.add ({ g, transitionColour (g), host.isCompact() ? -1 : count[g] });
        chips.getReference (0).count = list.size();
    }
    else if (kind == loops)
    {
        const auto& list = proc.getLoops();
        juce::StringArray order;
        juce::Array<int> sorted;
        for (int i = 0; i < list.size(); ++i)
        {
            const auto f = loopFamily (list.getReference (i));
            order.addIfNotAlreadyThere (f);
            ++count[f];
            if (wanted (f)) sorted.add (i);
        }
        if (byTempo) std::stable_sort (sorted.begin(), sorted.end(), [&list] (int a, int b) { return list.getReference (a).bpm < list.getReference (b).bpm; });
        const int playing = proc.getPlayingLoop(), queued = proc.getQueuedLoop();
        const float progress = (float) proc.loopProgress();
        for (int i : sorted)
        {
            const auto& l = list.getReference (i);
            Tiles::Tile t;
            t.index = i;
            t.name = loopShortName (l);
            t.left = loopFamily (l);
            t.colour = loopColour (t.left);
            if (host.isCompact()) t.left = {};                    // the colour says it
            t.right = bpmText (l.bpm) + " BPM   " + l.timeSigText();
            if (auto* th = proc.loopThumb (i)) t.wave = th->wave;
            t.level = i == playing ? juce::jmax (0.004f, progress) : 0.0f;
            t.waiting = i == queued;
            t.chosen = playing < 0 && i == proc.getSelectedLoop();
            out.add (t);
        }
        for (auto& f : order) chips.add ({ f, loopColour (f), host.isCompact() ? -1 : count[f] });
        chips.getReference (0).count = list.size();
    }
    else if (kind == pads)
    {
        const auto& list = proc.getPresets();
        const int cur = proc.getCurrentPadIndex();
        int stars = 0, mine = 0;
        juce::Array<int> sorted;
        for (bool star : { true, false })
            for (int i = 0; i < list.size(); ++i)
            {
                const auto& p = list.getReference (i);
                if (proc.isFavourite (p.name) != star) continue;
                stars += star ? 1 : 0; mine += p.isUser ? 1 : 0;
                if (filterName == "All" || (filterName == "Favourites" && star) || (filterName == "Yours" && p.isUser)) sorted.add (i);
            }
        for (int i : sorted)
        {
            const auto& p = list.getReference (i);
            Tiles::Tile t;
            t.index = i;
            t.pad = true;
            t.name = NebulaTideProcessor::cleanPresetName (p.name);
            int keys = 0;
            for (int k = 0; k < 12; ++k) keys += p.hasKey (k) ? 1 : 0;
            t.left = i == cur ? juce::String ("Playing") : (i == proc.getBlendPadIndex() && cur >= 0 ? juce::String ("Blended in") : (p.isUser ? juce::String ("Yours") : juce::String()));
            t.right = i == cur ? juce::String ("in ") + keynames::display[proc.getCurrentKey()] : (keys == 12 ? juce::String() : juce::String (keys) + (keys == 1 ? " key" : " keys"));
            t.colour = padColour (p.colour);
            t.star = proc.isFavourite (p.name);
            t.level = i == cur ? 1.0f : 0.0f;
            out.add (t);
        }
        chips.getReference (0).count = list.size();
        chips.add ({ "Favourites", col::yellow, stars });
        if (mine > 0) chips.add ({ "Yours", col::violet, mine });
    }
    else
    {
        const auto& list = proc.getAuxSounds (1);
        int mine = 0;
        for (int i = 0; i < list.size(); ++i)
        {
            const bool own = NebulaTideProcessor::isUserAux (list.getReference (i));
            mine += own ? 1 : 0;
            if (! (filterName == "All" || own)) continue;
            Tiles::Tile t;
            t.index = i;
            t.name = tidyName (list.getReference (i).name);
            t.left = own ? "Yours" : "";
            t.colour = own ? col::violet : col::green;
            if (auto* th = proc.auxThumb (1, i))
            {
                t.wave = th->wave;
                const int s = juce::roundToInt (th->seconds);
                if (s > 0) t.right = s < 60 ? juce::String (s) + " s" : juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
            }
            if (i == proc.getAuxIndex (1) && proc.isAuxPlaying (1)) { t.level = 1.0f; t.left = "Playing"; }
            out.add (t);
        }
        chips.getReference (0).count = list.size();
        if (mine > 0) chips.add ({ "Yours", col::violet, mine });
    }

    // Filters change only when the sounds do; a filter that emptied falls back to all.
    juce::String now, before;
    for (auto& c : chips) now << c.text << c.count << ",";
    for (auto& c : filter.getChips()) before << c.text << c.count << ",";
    if (now != before)
    {
        int sel = 0;
        for (int i = 0; i < chips.size(); ++i) if (chips.getReference (i).text == filterName) sel = i;
        const bool lost = sel == 0 && filterName != "All";
        filter.selected = sel;
        filter.setChips (chips);
        if (lost) { filterName = "All"; build(); return; }
    }

    const bool sizeChanged = out.size() != tiles.get().size();
    empty.setVisible (out.isEmpty());
    if (out.isEmpty())
        empty.setText (filterName == "Favourites" ? "Open a pad's menu and choose Add to favourites to keep it here."
                     : kind == textures ? "No textures yet. Import brings in your own audio."
                     : kind == pads ? "No pads found. Check the sound library in Settings, or make one with New pad."
                     : "Nothing here yet.", juce::dontSendNotification);
    tiles.setTiles (std::move (out));
    if (sizeChanged && view.getHeight() > 0) resized();
}

void LibraryPage::press (int position)
{
    // the same ten whatever is being shown, as for MIDI
    if (const auto order = proc.transitionOrder(); juce::isPositiveAndBelow (position, order.size()))
    {
        Tiles::Tile t;
        t.index = order[position];
        tapped (t);
    }
}

void LibraryPage::tapped (const Tiles::Tile& t)
{
    const int i = t.index;
    if (kind == transitions)
    {
        if (proc.transitionProgress (i) != ntx::OneShots::idle) proc.stopTransition (i);
        else proc.triggerAux (0, i);
    }
    else if (kind == loops)
    {
        const int playing = proc.getPlayingLoop();
        if (i == playing && proc.getQueuedLoop() >= 0) proc.selectLoop (i);     // changed their mind
        else if (i == playing) proc.stopLoop();
        else { proc.selectLoop (i); proc.playLoop(); }
    }
    else if (kind == pads)
    {
        if (i == proc.getCurrentPadIndex()) proc.stopPad(); else proc.selectPad (i);
    }
    else
    {
        if (i == proc.getAuxIndex (1) && proc.isAuxPlaying (1)) proc.stopAux (1); else proc.triggerAux (1, i);
    }
    build();
}

void LibraryPage::openMenu (const Tiles::Tile& t, juce::Rectangle<int> where)
{
    juce::PopupMenu m;
    const int i = t.index;
    const juce::String name = t.name;
    if (kind == transitions)
    {
        m.addItem (1, "Keep looping until stopped", true, t.looped);
        const auto& shown = tiles.get();
        int at = -1;
        for (int k = 0; k < shown.size(); ++k) if (shown.getReference (k).index == i) at = k;
        m.addSeparator();
        m.addItem (10, "Move earlier", at > 0);
        m.addItem (11, "Move later", at >= 0 && at + 1 < shown.size());
        if (proc.hasTransitionOrder()) m.addItem (12, "Back to the original order");
        if (const int place = proc.transitionOrder().indexOf (i); place < 10)
        {
            m.addSeparator();
            m.addItem (20 + P::actTransition1 + place, "MIDI learn: " + juce::String (P::midiActionName (P::actTransition1 + place)));
        }
        if (NebulaTideProcessor::isUserAux (proc.getAuxSounds (0)[i])) { m.addSeparator(); m.addItem (2, "Remove " + name + "..."); }
    }
    else if (kind == loops)
    {
        m.addItem (3, proc.isLoopPlaying() ? "Play from the next bar" : "Play");
        m.addItem (4, "Choose without playing", ! proc.isLoopPlaying());
        if (proc.getLoops()[i].isUser) { m.addSeparator(); m.addItem (5, "Remove " + name + "..."); }
    }
    else if (kind == pads)
    {
        m.addItem (6, t.star ? "Remove from favourites" : "Add to favourites");
        if (proc.getCurrentPadIndex() >= 0 && i != proc.getCurrentPadIndex())
            m.addItem (7, i == proc.getBlendPadIndex() ? "Stop blending" : "Blend with " + NebulaTideProcessor::cleanPresetName (proc.getPresets()[proc.getCurrentPadIndex()].name));
        m.addSeparator();
        m.addItem (8, proc.getPresets()[i].isUser ? "Edit in the Studio..." : "Open the Studio...");
        if (i < 8) m.addItem (20 + 26 + i, "MIDI learn: " + juce::String (P::midiActionName (26 + i)));
    }
    else if (NebulaTideProcessor::isUserAux (proc.getAuxSounds (1)[i])) m.addItem (9, "Remove " + name + "...");
    if (m.getNumItems() > 0) m.addSeparator();
    const int note = proc.noteOf (noteKind(), i);
    m.addItem (15, note >= 0 ? "Plays from MIDI note " + xnotes::noteName (note) + " (" + juce::String (note) + ")" : juce::String ("Gets a MIDI note when you drag it out"), false);
    if (host.canDragOut())
    {
        m.addItem (13, "Make a MIDI file");
        m.addItem (14, "Make an audio file");
    }
    juce::Component::SafePointer<LibraryPage> safe (this);
    host.menu (m, where, [safe, i, name] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r >= 20) { safe->host.listen (r - 20); return; }
        auto& pr = safe->proc;
        auto& h = safe->host;
        std::function<void (std::function<juce::Result()>)> discard = [safe, &h, name] (std::function<juce::Result()> go)
        {
            h.confirm ("Remove " + name + "?", "The copy in Nebula Tide X is deleted. The file you added it from stays where it is.", "Remove",
                       [safe, go] { if (safe == nullptr) return; const auto res = go(); if (res.failed()) safe->host.say (res.getErrorMessage(), true); });
        };
        switch (r)
        {
            case 1: { const auto n = pr.getAuxSounds (0)[i].name; pr.setTransitionLooped (n, ! pr.isTransitionLooped (n)); break; }
            case 2: discard ([&pr, i] { return pr.deleteSound (0, i); }); break;
            case 3: pr.selectLoop (i); pr.playLoop(); break;
            case 4: pr.selectLoop (i); break;
            case 5: discard ([&pr, i] { return pr.deleteUserLoop (i); }); break;
            case 6: pr.toggleFavourite (pr.getPresets()[i].name); break;
            case 7: pr.setBlendPad (i == pr.getBlendPadIndex() ? -1 : i); if (safe->sound != nullptr) safe->sound->refresh(); break;
            case 8: h.openStudio(); break;
            case 9: discard ([&pr, i] { return pr.deleteSound (1, i); }); break;
            case 10: case 11:
            {
                const auto& shown = safe->tiles.get();
                for (int k = 0; k < shown.size(); ++k)
                    if (shown.getReference (k).index == i)
                    {
                        const int to = k + (r == 10 ? -1 : 1);
                        if (juce::isPositiveAndBelow (to, shown.size())) pr.moveTransition (i, shown.getReference (to).index, r == 11);
                        break;
                    }
                break;
            }
            case 12: pr.resetTransitionOrder(); break;
            case 13: h.dragSound (safe->noteKind(), i, safe->tiles, Host::Out::midiFile); break;
            case 14: h.dragSound (safe->noteKind(), i, safe->tiles, Host::Out::audioFile); break;
            default: break;
        }
        safe->build();
    });
}

//==============================================================================
PadSound::PadSound (NebulaTideXProcessor& p, Host& h) : proc (p)
{
    room.segmented = true;
    room.back = juce::Colours::black.withAlpha (0.30f);
    room.setChips ({ { "Room" }, { "Plate" }, { "Hall" } });
    room.onChoose = [this] (int i) { proc.applyReverbPreset ((ReverbType) i); };
    addAndMakeVisible (room);
    for (auto [name, param] : { std::pair<const char*, const char*> { "Reverb", "rmix" }, { "Size", "rsize" }, { "Shimmer", "shim" }, { "Crossfade", "fade" }, { "Blend", "blend" } })
    {
        Row r;
        r.name = name; r.param = param;
        r.slider = std::make_unique<Fader> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        r.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, param, *r.slider);
        r.slider->setScrollWheelEnabled (false);
        r.slider->onValueChange = [this] { repaint(); };
        const juce::String id (param);
        const int action = id == "rmix" ? 2 : id == "rsize" ? 3 : id == "shim" ? 34 : id == "fade" ? 5 : 38;
        r.slider->onMenu = [&h, action, s = r.slider.get()] { h.learn ({ action }, *s); };
        addAndMakeVisible (*r.slider);
        rows.push_back (std::move (r));
    }
    blend.onChange = [this] { proc.setBlendPad (blend.getSelectedId() - 2); tick(); };
    addAndMakeVisible (blend);
    refresh();
}

void PadSound::refresh()
{
    blend.clear (juce::dontSendNotification);
    blend.addItem ("No second pad", 1);
    const auto& ps = proc.getPresets();
    for (int i = 0; i < ps.size(); ++i) blend.addItem (NebulaTideProcessor::cleanPresetName (ps.getReference (i).name), i + 2);
    tick();
}

void PadSound::tick()
{
    if (auto* t = proc.apvts.getRawParameterValue ("rtype"))
        if (const int v = juce::jlimit (0, 2, juce::roundToInt (t->load())); v != room.selected) { room.selected = v; room.repaint(); }
    const int b = proc.getBlendPadIndex();
    if (! blend.isPopupActive() && blend.getSelectedId() != b + 2) blend.setSelectedId (b + 2, juce::dontSendNotification);
    if (rows.back().slider->isEnabled() != (b >= 0)) { rows.back().slider->setEnabled (b >= 0); repaint(); }
}

void PadSound::resized()
{
    auto r = getLocalBounds().reduced (16, 14);
    const bool tight = getHeight() < 380;
    r.removeFromTop (tight ? 0 : 32);
    auto place = [&] (size_t i)
    {
        const int h = tight ? 34 : juce::jlimit (44, 58, (r.getHeight()) / (int) (rows.size() - i + 2));
        auto c = r.removeFromTop (h);
        if (tight) { rows[i].label = c.removeFromLeft (150); rows[i].slider->setBounds (c); }
        else { rows[i].label = c.removeFromTop (20); rows[i].slider->setBounds (c.removeFromTop (24).expanded (13, 0)); }
    };
    if (tight)
    {
        auto right = r.removeFromRight (r.getWidth() / 2 - 12);
        r.removeFromRight (24);
        place (0); place (1); place (2); place (3);
        std::swap (r, right);
        room.setBounds (r.removeFromTop (34).withWidth (juce::jmin (r.getWidth(), room.idealWidth())));
        r.removeFromTop (8);
        blendLabel = {};
        blend.setBounds (r.removeFromTop (34));
        place (4);
        return;
    }
    room.setBounds (r.removeFromTop (36).withWidth (juce::jmin (r.getWidth(), room.idealWidth())));
    r.removeFromTop (10);
    for (size_t i = 0; i < 4; ++i) place (i);
    r.removeFromTop (6);
    blendLabel = r.removeFromTop (24);
    blend.setBounds (r.removeFromTop (34));
    r.removeFromTop (8);
    place (4);
}

void PadSound::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat(), 20.0f);
    if (getHeight() >= 380)
    {
        g.setColour (col::text);
        g.setFont (font (17.0f, Weight::semibold));
        g.drawText ("Pad sound", getLocalBounds().reduced (16, 14).removeFromTop (22), juce::Justification::centredLeft);
        g.setFont (font (13.5f));
        g.setColour (col::dim);
        g.drawText ("Second pad, in the same key", blendLabel, juce::Justification::centredLeft);
    }
    for (auto& r : rows)
    {
        const bool on = r.slider->isEnabled();
        g.setFont (font (13.5f));
        g.setColour (col::dim.withMultipliedAlpha (on ? 1.0f : 0.5f));
        auto l = r.label;
        g.setColour (col::text.withMultipliedAlpha (on ? 0.9f : 0.4f));
        g.drawText (r.name, l, juce::Justification::centredLeft);
        const double v = r.slider->getValue();
        g.setColour (col::dim.withMultipliedAlpha (on ? 1.0f : 0.5f));
        g.drawText (r.param == "fade" ? juce::String (v, 1) + " s" : juce::String (juce::roundToInt (v * 100.0)) + "%",
                    l.withTrimmedRight (getHeight() < 380 ? 10 : 0), juce::Justification::centredRight);
    }
}

//==============================================================================
SetlistPage::SetlistPage (NebulaTideXProcessor& p, Host& h) : proc (p), host (h)
{
    for (auto* b : { &setBtn, &newSetBtn, &addBtn, &editBtn, &updateBtn, &backBtn, &nextBtn }) addAndMakeVisible (*b);
    nextBtn.textSize = 18.0f; nextBtn.radius = backBtn.radius = 22.0f; backBtn.textSize = 16.0f;
    setBtn.icon = Icon::down; setBtn.iconSize = 13.0f;
    setBtn.onClick = [this] { setMenu(); };
    newSetBtn.onClick = [this] { host.ask ("Name the new set", "", "Create", [this] (juce::String s) { proc.addSet (s); }); };
    addBtn.onClick = [this] { host.editSong (-1); };
    editBtn.onClick = [this] { if (proc.getCurrentSong() >= 0) host.editSong (proc.getCurrentSong()); };
    updateBtn.onClick = [this]
    {
        const int i = proc.getCurrentSong();
        if (! juce::isPositiveAndBelow (i, songs().size())) return;
        const auto title = songs()[i].title;
        proc.updateSong (i, proc.whatIsPlaying (title));
        host.say (title + " now matches what is playing.");
    };
    backBtn.onClick = [this] { proc.stepSong (-1); };
    nextBtn.onClick = [this] { proc.stepSong (+1); };
    backBtn.onMenu = [this] { host.learn ({ 40 }, backBtn); };
    nextBtn.onMenu = [this] { host.learn ({ 39 }, nextBtn); };
    backBtn.setTooltip ("Footswitch: CC 81");
    nextBtn.setTooltip ("Footswitch: CC 80");
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    refresh();
}

const juce::Array<xset::Song>& SetlistPage::songs() const
{
    static const juce::Array<xset::Song> none;
    const auto& s = proc.getSets();
    return juce::isPositiveAndBelow (proc.getCurrentSet(), s.size()) ? s.getReference (proc.getCurrentSet()).songs : none;
}

void SetlistPage::refresh()
{
    const auto& sets = proc.getSets();
    if (juce::isPositiveAndBelow (proc.getCurrentSet(), sets.size())) setBtn.setButtonText (sets.getReference (proc.getCurrentSet()).name);
    const int cur = proc.getCurrentSong(), n = songs().size();
    const bool on = juce::isPositiveAndBelow (cur, n);
    backBtn.setEnabled (cur > 0);
    nextBtn.setEnabled (cur + 1 < n);
    nextBtn.setButtonText (cur < 0 ? "Start the set" : (cur + 1 < n ? "Next song" : "Last song"));
    resized();
    if (on) view.setViewPosition (0, juce::jlimit (juce::jmax (0, (cur + 1) * rowH - view.getHeight()), juce::jmax (0, cur * rowH), view.getViewPositionY()));
    repaint(); list.repaint();
}

void SetlistPage::resized()
{
    const bool slim = host.isCompact();
    auto area = getLocalBounds();
    auto tools = area.removeFromTop (slim ? 32 : 36);
    area.removeFromTop (slim ? 7 : 12);
    setBtn.setBounds (tools.removeFromLeft (juce::jmin (setBtn.idealWidth(), 240)));
    tools.removeFromLeft (6);
    newSetBtn.setBounds (tools.removeFromLeft (newSetBtn.idealWidth()));
    addBtn.setBounds (tools.removeFromRight (addBtn.idealWidth()));

    card = area.removeFromRight (juce::jlimit (230, 440, area.getWidth() * 35 / 100));
    area.removeFromRight (slim ? 8 : 14);
    view.setBounds (area.withTrimmedRight (-8));
    list.setSize (area.getWidth(), juce::jmax (area.getHeight(), songs().size() * rowH));

    auto c = card.reduced (slim ? 12 : 22, slim ? 10 : 20);
    auto foot = c.removeFromBottom (slim ? 46 : 72);
    backBtn.setBounds (foot.removeFromLeft (slim ? 64 : foot.getWidth() * 3 / 10));
    foot.removeFromLeft (8);
    nextBtn.setBounds (foot);
    const bool tools2 = getHeight() > 330 && juce::isPositiveAndBelow (proc.getCurrentSong(), songs().size());
    editBtn.setVisible (tools2); updateBtn.setVisible (tools2);
    if (tools2)
    {
        c.removeFromBottom (44);
        auto t = c.removeFromBottom (34);
        editBtn.setBounds (t.removeFromLeft (editBtn.idealWidth()));
        t.removeFromLeft (6);
        updateBtn.setBounds (t.removeFromLeft (juce::jmin (t.getWidth(), updateBtn.idealWidth())));
    }
}

void SetlistPage::paint (juce::Graphics& g)
{
    const bool slim = host.isCompact();
    drawCard (g, card.toFloat(), slim ? 18.0f : 26.0f);
    auto c = card.reduced (slim ? 12 : 22, slim ? 10 : 20);
    c.removeFromBottom (slim ? 46 : 72);
    const auto& s = songs();
    const int cur = proc.getCurrentSong();

    auto next = c.removeFromBottom (slim ? 22 : 34);
    if (juce::isPositiveAndBelow (cur + 1, s.size()))
    {
        g.setColour (col::dim);
        g.setFont (font (slim ? 12.5f : 14.0f));
        const auto& n = s.getReference (cur + 1);
        g.drawText ((cur < 0 ? "First: " : "Next: ") + n.title + (n.pad.isNotEmpty() ? juce::String (" in ") + keynames::display[n.key] : juce::String()),
                    next, juce::Justification::centredLeft, true);
    }
    if (editBtn.isVisible()) c.removeFromBottom (44);

    g.setColour (col::text);
    g.setFont (font (slim ? 20.0f : 32.0f, Weight::bold));
    if (! juce::isPositiveAndBelow (cur, s.size()))
    {
        g.drawFittedText (s.isEmpty() ? "Build a set" : "Ready", c.removeFromTop (slim ? 26 : 44), juce::Justification::topLeft, 1);
        g.setColour (col::dim);
        g.setFont (font (slim ? 13.0f : 15.0f));
        g.drawFittedText (s.isEmpty() ? "Set up the pad, key, loop and texture for a song, then choose Add what is playing. One tap brings it all back."
                                      : "Start the set here, tap any song, or use a footswitch on CC 80 (next) and CC 81 (back).",
                          c, juce::Justification::topLeft, 5, 1.0f);
        return;
    }
    const auto& now = s.getReference (cur);
    g.drawFittedText (now.title, c.removeFromTop (slim ? 26 : 48), juce::Justification::topLeft, 1, 0.6f);
    juce::Array<std::pair<juce::String, juce::String>> lines;
    lines.add ({ "Pad", now.pad.isEmpty() ? juce::String ("None") : NebulaTideProcessor::cleanPresetName (now.pad)
                                            + (now.blendPad.isNotEmpty() ? " with " + NebulaTideProcessor::cleanPresetName (now.blendPad) : juce::String()) });
    if (now.pad.isNotEmpty()) lines.add ({ "Key", keynames::display[now.key] });
    lines.add ({ "Loop", now.loop.isEmpty() ? juce::String ("None") : now.loop });
    if (now.loop.isNotEmpty())
        lines.add ({ "Tempo", now.bpm > 0.0 ? bpmText (now.bpm) + " BPM" + (now.tempoLock ? ", locked" : "") : juce::String ("The loop's own") });
    if (now.texture.isNotEmpty()) lines.add ({ "Texture", tidyName (now.texture) });
    const int lh = slim ? 19 : 29;
    for (auto& [k, v] : lines)
    {
        if (c.getHeight() < lh) break;
        auto l = c.removeFromTop (lh);
        g.setFont (font (slim ? 12.5f : 15.0f));
        g.setColour (col::dim);
        g.drawText (k, l.removeFromLeft (slim ? 54 : 78), juce::Justification::centredLeft);
        g.setColour (col::text);
        g.drawText (v, l, juce::Justification::centredLeft, true);
    }
}

void SetlistPage::List::paint (juce::Graphics& g)
{
    const auto& s = page.songs();
    const int cur = page.proc.getCurrentSong();
    if (s.isEmpty())
    {
        g.setColour (col::dim);
        g.setFont (font (15.0f));
        g.drawFittedText ("No songs in this set yet.", getLocalBounds().withHeight (juce::jmin (getHeight(), page.view.getHeight())), juce::Justification::centred, 2);
    }
    for (int i = 0; i < s.size(); ++i)
    {
        auto r = juce::Rectangle<int> (0, i * rowH, getWidth(), rowH - 5).toFloat();
        const bool on = i == cur;
        if (on)
        {
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xffc9b5ff), r.getY(), juce::Colour (0xff9a7af2), r.getBottom()));
            g.fillRoundedRectangle (r, 18.0f);
            drawRim (g, r, 18.0f, 0.8f);
        }
        else drawCard (g, r, 18.0f, i == dragging);
        const auto& song = s.getReference (i);
        const auto strong = on ? col::ink : col::text, quiet = on ? col::ink.withAlpha (0.78f) : col::dim;
        drawIcon (g, Icon::dots, r.removeFromRight (44.0f).withSizeKeepingCentre (18.0f, 18.0f), quiet);
        r.removeFromLeft (18.0f);
        g.setColour (quiet); g.setFont (font (15.0f));
        g.drawText (juce::String (i + 1), r.removeFromLeft (30.0f), juce::Justification::centredLeft);
        double bpm = song.bpm;
        if (bpm <= 0.0 && song.loop.isNotEmpty())
            for (auto& l : page.proc.getLoops()) if (l.name.equalsIgnoreCase (song.loop)) { bpm = l.bpm; break; }
        g.setColour (strong); g.setFont (font (16.0f));
        if (bpm > 0.0 && song.loop.isNotEmpty() && getWidth() > 320) g.drawText (bpmText (bpm) + " BPM", r.removeFromRight (84.0f), juce::Justification::centredRight);
        r.removeFromRight (8.0f);
        auto top = r.removeFromTop (r.getHeight() * 0.54f);
        g.setFont (font (16.5f, Weight::semibold));
        g.drawText (song.title, top, juce::Justification::bottomLeft, true);
        g.setColour (quiet); g.setFont (font (13.0f));
        g.drawText (page.proc.describeSong (song), r.withTrimmedTop (1.0f), juce::Justification::topLeft, true);
    }
    if (dragging >= 0 && target != dragging)
    {
        g.setColour (col::accent);
        g.fillRoundedRectangle (0.0f, (float) ((target > dragging ? target + 1 : target) * rowH) - 4.0f, (float) getWidth(), 3.0f, 1.5f);
    }
}

void SetlistPage::List::mouseDown (const juce::MouseEvent& e)
{
    const int i = e.y / rowH;
    dragging = target = -1;
    if (! juce::isPositiveAndBelow (i, page.songs().size())) return;
    if (e.mods.isPopupMenu() || e.x > getWidth() - 46) { page.songMenu (i, localAreaToGlobal (juce::Rectangle<int> (getWidth() - 46, i * rowH, 46, rowH))); return; }
    target = i;
}

void SetlistPage::List::mouseDrag (const juce::MouseEvent& e)
{
    if (target < 0 || e.getDistanceFromDragStart() < 10) return;
    if (dragging < 0) dragging = e.getMouseDownY() / rowH;
    target = juce::jlimit (0, page.songs().size() - 1, e.y / rowH);
    page.view.autoScroll (10, e.getEventRelativeTo (&page.view).y, 30, 10);
    repaint();
}

void SetlistPage::List::mouseUp (const juce::MouseEvent&)
{
    const int from = dragging, to = target;
    dragging = target = -1;
    if (from >= 0) { if (from != to) page.proc.moveSong (from, to); else repaint(); }
    else if (to >= 0) page.proc.playSong (to);
}

void SetlistPage::songMenu (int i, juce::Rectangle<int> where)
{
    juce::PopupMenu m;
    const auto title = songs()[i].title;
    m.addItem (1, "Edit...");
    m.addItem (2, "Move up", i > 0);
    m.addItem (3, "Move down", i < songs().size() - 1);
    m.addSeparator();
    m.addItem (4, "Remove from the set");
    host.menu (m, where, [this, i, title] (int r)
    {
        if (r == 1) host.editSong (i);
        if (r == 2) proc.moveSong (i, i - 1);
        if (r == 3) proc.moveSong (i, i + 1);
        if (r == 4) host.confirm ("Remove " + title + "?", "It is taken out of this set. Pads and loops are not touched.", "Remove", [this, i] { proc.removeSong (i); });
    });
}

void SetlistPage::setMenu()
{
    juce::PopupMenu m;
    const auto& sets = proc.getSets();
    for (int i = 0; i < sets.size(); ++i)
        m.addItem (100 + i, sets.getReference (i).name + "  (" + juce::String (sets.getReference (i).songs.size()) + ")", true, i == proc.getCurrentSet());
    m.addSeparator();
    m.addItem (1, "Rename this set...");
    m.addItem (2, "Delete this set...");
    host.menu (m, setBtn.getScreenBounds(), [this] (int r)
    {
        const auto name = setBtn.getButtonText();
        if (r >= 100) proc.chooseSet (r - 100);
        if (r == 1) host.ask ("Rename the set", name, "Rename", [this] (juce::String s) { proc.renameSet (s); });
        if (r == 2) host.confirm ("Delete " + name + "?", "Its song list is deleted for good. Pads and loops are not touched.", "Delete", [this] { proc.deleteSet(); });
    });
}

//==============================================================================
static juce::String decibels (double g) { return g <= 0.0005 ? juce::String ("Off") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB"; }
static float onMeter (float v) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 60.0f); }

MixerPage::MixerPage (NebulaTideXProcessor& p, Host& h) : proc (p)
{
    struct { int id; juce::Colour c; } const order[] = { { P::fx, col::cyan }, { P::loopStrip, col::orange }, { P::pads, col::accent },
                                                          { P::textures, col::green }, { P::click, col::yellow }, { -1, col::text } };
    for (auto& o : order)
    {
        auto* s = strips.add (new Strip());
        s->id = o.id;
        s->name = o.id < 0 ? "Master" : P::stripName (o.id);
        s->fader.setRange (0.0, o.id == P::pads ? 1.0 : 1.25, 0.001);
        s->fader.setSkewFactor (0.7);
        s->fader.setDoubleClickReturnValue (true, o.id < 0 ? 1.0 : (o.id == P::pads ? 0.5 : (o.id == P::click ? 0.6 : 0.8)));
        s->fader.setScrollWheelEnabled (false);
        s->fader.setColour (juce::Slider::trackColourId, o.c);
        s->fader.setTitle (s->name + " level");
        const int action = o.id < 0 ? (int) P::actMasterLevel : o.id == P::loopStrip ? (int) P::actLoopLevel : o.id == P::click ? (int) P::actClickLevel : o.id == P::fx ? 36 : o.id == P::textures ? 37 : 0;
        s->fader.onMenu = [&h, action, s] { h.learn ({ action }, s->fader); };
        s->fader.onValueChange = [this, s]
        {
            if (s->id < 0) proc.masterGain.store ((float) s->fader.getValue()); else proc.setStripGain (s->id, (float) s->fader.getValue());
            repaint (s->title);
        };
        addAndMakeVisible (s->fader);
        if (o.id < 0) continue;
        s->mute.litColour = col::red; s->solo.litColour = col::yellow;
        s->mute.textSize = s->solo.textSize = 13.5f;
        s->mute.onClick = [this, s] { auto& x = proc.strips[s->id].mute; x.store (! x.load()); };
        s->solo.onClick = [this, s] { auto& x = proc.strips[s->id].solo; x.store (! x.load()); };
        s->out.onChange = [this, s] { proc.strips[s->id].output.store (s->out.getSelectedId() - 1); repaint(); };
        s->out.setJustificationType (juce::Justification::centredLeft);
        s->out.setTooltip ("Where " + s->name.toLowerCase() + " come out. Outputs past 1-2 need an interface with more outputs, turned on in Settings, or a host that routes them.");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &s->mute, &s->solo, &s->out }) addAndMakeVisible (*c);
    }
    tick();
}

void MixerPage::fillOutputs (Strip& s)
{
    int seen = 0;
    for (int o = 0; o < P::numOutputs; ++o) seen |= proc.isOutputAvailable (o) ? 1 << o : 0;
    if (seen == s.outputsSeen) return;
    s.outputsSeen = seen;
    s.out.clear (juce::dontSendNotification);
    for (int o = 0; o < P::numOutputs; ++o)
    {
        s.out.addItem (P::outputName (o), o + 1);
        s.out.setItemEnabled (o + 1, proc.isOutputAvailable (o));
    }
}

void MixerPage::tick()
{
    for (auto* s : strips)
    {
        if (! s->fader.isMouseButtonDown())
            if (const double v = s->id < 0 ? proc.masterGain.load() : proc.getStripGain (s->id); std::abs (v - s->fader.getValue()) > 0.0006)
                { s->fader.setValue (v, juce::dontSendNotification); repaint (s->title); }
        const float now = s->id < 0 ? proc.masterLevel.load() : proc.strips[s->id].level.load();
        const float shown = juce::jmax (now, s->shown * 0.86f);
        if (now >= s->hold) { s->hold = now; s->holdFor = 30; } else if (--s->holdFor <= 0) s->hold *= 0.9f;
        if (std::abs (shown - s->shown) > 0.0004f || s->hold > 0.001f) repaint (s->meter);
        s->shown = shown < 0.0008f ? 0.0f : shown;
        if (s->id < 0) continue;
        s->mute.set (proc.strips[s->id].mute.load());
        s->solo.set (proc.strips[s->id].solo.load());
        fillOutputs (*s);
        int o = proc.strips[s->id].output.load();
        if (! proc.isOutputAvailable (o)) o = 0;                 // what is heard
        if (! s->out.isPopupActive() && s->out.getSelectedId() != o + 1) s->out.setSelectedId (o + 1, juce::dontSendNotification);
    }
}

void MixerPage::resized()
{
    const bool slim = getHeight() < 330;
    const int gap = slim ? 7 : 10, n = strips.size(), w = (getWidth() - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i)
    {
        auto* s = strips[i];
        s->box = { i * (w + gap), 0, i == n - 1 ? getWidth() - i * (w + gap) : w, getHeight() };
        auto r = s->box.reduced (slim ? 8 : 14, slim ? 8 : 14);
        s->title = r.removeFromTop (slim ? 32 : 46);
        auto foot = r.removeFromBottom (slim ? 28 : 78);
        if (s->id >= 0)
        {
            auto ms = slim ? foot : foot.removeFromTop (34);
            s->mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2 - 3));
            s->solo.setBounds (ms.withTrimmedLeft (6));
            s->out.setVisible (! slim);
            s->out.setBounds (foot.removeFromBottom (34));
        }
        r = r.reduced (0, slim ? 4 : 12);
        auto mid = r.withSizeKeepingCentre (84, r.getHeight());
        s->fader.setBounds (mid.removeFromLeft (56));
        s->meter = mid.removeFromRight (14).reduced (1, 10);
    }
}

void MixerPage::paint (juce::Graphics& g)
{
    for (auto* s : strips)
    {
        if (! g.getClipBounds().intersects (s->box)) continue;
        drawCard (g, s->box.toFloat(), 20.0f);
        auto t = s->title;
        g.setColour (col::text);
        g.setFont (font (getHeight() < 330 ? 13.0f : 16.0f, Weight::semibold));
        g.drawFittedText (s->name, t.removeFromTop (t.getHeight() / 2), juce::Justification::centred, 1, 0.8f);
        g.setColour (col::dim);
        g.setFont (font (13.0f));
        g.drawText (decibels (s->fader.getValue()), t, juce::Justification::centred);

        const auto m = s->meter.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.fillRoundedRectangle (m, 5.0f);
        const float v = onMeter (s->shown);
        if (v > 0.0f)
        {
            juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (m.withTop (m.getBottom() - m.getHeight() * v).toNearestInt());
            g.setColour (col::green);  g.fillRoundedRectangle (m, 5.0f);
            g.setColour (col::yellow); g.fillRect (m.withHeight (m.getHeight() * 0.10f));     // the last 6 dB
            g.setColour (col::red);    g.fillRect (m.withHeight (m.getHeight() * 0.017f));
        }
        if (const float h = onMeter (s->hold); h > 0.02f)
        {
            g.setColour (s->hold > 0.99f ? col::red : col::text.withAlpha (0.7f));
            g.fillRect (m.getX(), m.getBottom() - m.getHeight() * h, m.getWidth(), 2.0f);
        }
        if (s->id < 0 && getHeight() >= 330)
        {
            g.setColour (col::dim);
            g.setFont (font (13.0f));
            g.drawFittedText ("Level of everything sent to the main out", s->box.reduced (14).removeFromBottom (70), juce::Justification::centred, 3, 1.0f);
        }
    }
}

//==============================================================================
KeyStrip::KeyStrip (NebulaTideXProcessor& p, Host& h) : proc (p), host (h)
{
    for (auto* b : { &prevBtn, &nextBtn, &playBtn }) addAndMakeVisible (*b);
    prevBtn.setTooltip ("Previous pad"); nextBtn.setTooltip ("Next pad");
    prevBtn.onClick = [this] { step (-1); };
    nextBtn.onClick = [this] { step (+1); };
    playBtn.iconSize = 15.0f;
    playBtn.onClick = [this] { togglePad(); };
    playBtn.setTriggeredOnMouseDown (true);
    playBtn.onMenu = [this] { host.learn ({ 13 }, playBtn); };
    prevBtn.onMenu = [this] { host.learn ({ 10 }, prevBtn); };
    nextBtn.onMenu = [this] { host.learn ({ 9 }, nextBtn); };
    shownPad = juce::jmax (0, p.getCurrentPadIndex());
}

void KeyStrip::togglePad()
{
    if (proc.getCurrentPadIndex() >= 0) proc.stopPad();
    else if (proc.getPresets().size() > 0) { arm (shownPad); proc.startLastPad(); }
    else host.say ("No pads found. Check the sound library in Settings.", true);
}

// The base remembers the last pad and starts it on the next key; applying a
// song without playing it is how that is set.
void KeyStrip::arm (int pad)
{
    const auto& ps = proc.getPresets();
    if (! juce::isPositiveAndBelow (pad, ps.size())) return;
    setlist::Song s;
    s.presetA = ps.getReference (pad).name;
    if (const int b = proc.getBlendPadIndex(); juce::isPositiveAndBelow (b, ps.size())) s.presetB = ps.getReference (b).name;
    if (auto* v = proc.apvts.getRawParameterValue ("blend")) s.blend = v->load();
    s.key = proc.getCurrentKey();
    proc.applySong (s, false);
}

void KeyStrip::step (int d)
{
    const int n = proc.getPresets().size();
    if (n == 0) return;
    shownPad = (shownPad + d + n) % n;
    if (proc.getCurrentPadIndex() >= 0) proc.selectPad (shownPad); else arm (shownPad);
    tick();
}

void KeyStrip::pressKey (int k)
{
    if (proc.getPresets().isEmpty()) { host.say ("No pads found. Check the sound library in Settings.", true); return; }
    if (proc.getCurrentPadIndex() < 0) arm (shownPad);
    proc.keyCommand (k);
    tick();
}

void KeyStrip::tick()
{
    const auto& ps = proc.getPresets();
    const int cur = proc.getCurrentPadIndex();
    if (cur >= 0) shownPad = cur;
    shownPad = juce::jlimit (0, juce::jmax (0, ps.size() - 1), shownPad);
    playBtn.icon = cur >= 0 ? Icon::stop : Icon::play;
    playBtn.setTooltip (cur >= 0 ? "Stop the pad" : "Play the pad");
    juce::String now;
    now << shownPad << "|" << cur << "|" << proc.getCurrentKey() << "|" << ps.size() << "|" << down;
    if (juce::isPositiveAndBelow (shownPad, ps.size())) now << ps.getReference (shownPad).name;
    if (down >= 0 && --downFor <= 0) down = -1;
    if (now != seen) { seen = now; playBtn.repaint(); repaint(); }
}

void KeyStrip::resized()
{
    const bool slim = host.isCompact();
    auto r = getLocalBounds().reduced (slim ? 4 : 5);
    padBox = r.removeFromLeft (slim ? juce::jlimit (176, 210, r.getWidth() / 4) : 290);
    r.removeFromLeft (slim ? 4 : 10);
    drop.forget();
    keysArea = r;
    auto p = padBox;
    const int b = slim ? 28 : 36;
    playBtn.setBounds (p.removeFromLeft (p.getHeight()).withSizeKeepingCentre (p.getHeight() - 2, p.getHeight() - 2));
    nextBtn.setBounds (p.removeFromRight (b).withSizeKeepingCentre (b - 2, b - 2));
    prevBtn.setBounds (p.removeFromRight (b).withSizeKeepingCentre (b - 2, b - 2));
    nameBox = p.reduced (6, 0);
}

juce::Rectangle<float> KeyStrip::keyBounds (int k) const
{
    const float gap = 2.0f, w = ((float) keysArea.getWidth() - gap * 11.0f) / 12.0f;
    return { (float) keysArea.getX() + (float) k * (w + gap), (float) keysArea.getY(), w, (float) keysArea.getHeight() };
}

void KeyStrip::paint (juce::Graphics& g)
{
    const auto& ps = proc.getPresets();
    const int cur = proc.getCurrentPadIndex();
    const bool slim = host.isCompact(), have = juce::isPositiveAndBelow (shownPad, ps.size());
    auto n = nameBox;
    g.setColour (col::text);
    g.setFont (font (slim ? 13.0f : 14.5f, Weight::semibold));
    const auto name = have ? NebulaTideProcessor::cleanPresetName (ps.getReference (shownPad).name) : juce::String ("No pads");
    g.drawText (name, n.removeFromTop (n.getHeight() / 2 + 1), juce::Justification::bottomLeft, true);
    g.setColour (col::dim);
    g.setFont (font (slim ? 11.5f : 12.5f));
    g.drawText (cur >= 0 ? juce::String ("Playing in ") + keynames::display[proc.getCurrentKey()] : juce::String ("Tap a key to start"), n.withTrimmedTop (1), juce::Justification::topLeft, true);

    if (cur >= 0)
    {
        const auto r = keyBounds (proc.getCurrentKey());
        drop.follow (proc.getCurrentKey(), r.getX(), r.getWidth());
        drop.paint (g, r.getY(), r.getHeight(), true);
    }
    else drop.forget();
    for (int k = 0; k < 12; ++k)
    {
        const auto r = keyBounds (k);
        const float rad = juce::jmin (r.getHeight(), r.getWidth()) * 0.5f;
        const bool has = have && ps.getReference (shownPad).hasKey (k), on = cur >= 0 && proc.getCurrentKey() == k;
        if (! on && (k == down || (k == hover && has))) { g.setColour (juce::Colours::white.withAlpha (k == down ? 0.20f : 0.10f)); g.fillRoundedRectangle (r, rad); }
        if (k == down) give.paint (g, r, rad);
        g.setColour (on ? col::ink : (has ? col::text : col::dim.withAlpha (0.4f)));
        g.setFont (font (slim ? 14.0f : 16.0f, Weight::semibold));
        g.drawText (keynames::display[k], r, juce::Justification::centred, false);
        if (! on && k == proc.getCurrentKey())                    // the key the pad will start in
        {
            g.setColour (col::accent);
            g.drawRoundedRectangle (r.reduced (0.75f), rad - 0.75f, 1.5f);
        }
    }
}

void KeyStrip::mouseDown (const juce::MouseEvent& e)
{
    if (nameBox.contains (e.getPosition())) { if (onPadName) onPadName(); return; }
    for (int k = 0; k < 12; ++k)
        if (keyBounds (k).contains (e.position) && e.mods.isPopupMenu()) { host.learn ({ 14 + k }, *this); return; }
        else if (keyBounds (k).contains (e.position)) { down = k; downFor = 8; give.press (e.position); give.release(); pressKey (k); return; }
}

void KeyStrip::mouseMove (const juce::MouseEvent& e)
{
    int h = -1;
    for (int k = 0; k < 12; ++k) if (keyBounds (k).contains (e.position)) h = k;
    if (h != hover && ! e.source.isTouch()) { hover = h; repaint(); }
    setMouseCursor (nameBox.contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void KeyStrip::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

//==============================================================================
Dock::Dock (NebulaTideXProcessor& p, Host& h) : proc (p), host (h)
{
    for (auto* b : { &playBtn, &slower, &faster, &ownBtn, &lockBtn, &tapBtn, &clickBtn, &countBtn, &stopBtn }) addAndMakeVisible (*b);
    playBtn.iconSize = 22.0f;
    playBtn.onClick = [this] { if (proc.isLoopPlaying()) proc.stopLoop(); else proc.playLoop(); };
    slower.setRepeatSpeed (400, 70); faster.setRepeatSpeed (400, 70);
    for (auto* b : { &playBtn, &clickBtn, &stopBtn }) b->setTriggeredOnMouseDown (true);     // at the press, not the release
    playBtn.onMenu  = [this] { host.learn ({ P::actLoop, P::actNextLoop, P::actPrevLoop }, playBtn); };
    tapBtn.onMenu   = [this] { host.learn ({ P::actTap }, tapBtn); };
    clickBtn.onMenu = [this] { host.learn ({ P::actClick, P::actClickLevel }, clickBtn); };
    lockBtn.onMenu  = [this] { host.learn ({ P::actLock }, lockBtn); };
    stopBtn.onMenu  = [this] { host.learn ({ 8, P::actStopTransitions }, stopBtn); };
    master.onMenu   = [this] { host.learn ({ P::actMasterLevel }, master); };
    slower.onClick = [this] { proc.nudgeTempo (-1.0); };
    faster.onClick = [this] { proc.nudgeTempo (+1.0); };
    slower.setTooltip ("Slower"); faster.setTooltip ("Faster");
    ownBtn.textSize = 12.0f;
    ownBtn.onClick = [this] { proc.useOwnTempo(); };
    lockBtn.setTooltip ("Off: every loop plays at its own tempo. On: every loop follows this one.");
    lockBtn.onClick = [this] { proc.setTempoLock (! proc.getTempoLock()); };
    tapBtn.setTooltip ("Tap the tempo");
    tapBtn.onClick = [this] { proc.tapTempo(); };
    tapBtn.setTriggeredOnMouseDown (true);
    clickBtn.onClick = [this] { proc.setClickOn (! proc.getClickOn()); };
    countBtn.setTooltip ("One bar of click before the loop starts");
    countBtn.onClick = [this] { proc.countIn.store (! proc.countIn.load()); };
    stopBtn.setTooltip ("Pad, loop, texture and transitions (Esc)");
    stopBtn.onClick = [this] { proc.stopAll(); };

    bpm.setEditable (true, true, false);
    bpm.setJustificationType (juce::Justification::centred);
    bpm.setBorderSize (juce::BorderSize<int> (0));
    bpm.setTooltip ("Tap to type a tempo");
    bpm.onEditorShow = [this] { if (auto* e = bpm.getCurrentTextEditor()) { e->setJustification (juce::Justification::centred); e->setInputRestrictions (5, "0123456789."); } };
    bpm.onTextChange = [this] { if (const double v = bpm.getText().getDoubleValue(); v >= 20.0) proc.setTempo (v); };
    addAndMakeVisible (bpm);

    master.setRange (0.0, 1.25, 0.001);
    master.setSkewFactor (0.7);
    master.setDoubleClickReturnValue (true, 1.0);
    master.setScrollWheelEnabled (false);
    master.setColour (juce::Slider::trackColourId, col::text);
    master.setTitle ("Master level");
    master.onValueChange = [this] { proc.masterGain.store ((float) master.getValue()); };
    addAndMakeVisible (master);
}

void Dock::paintWave (juce::Graphics& g)
{
    const auto r = waveBox.toFloat();
    if (r.getWidth() < 4.0f) return;
    auto draw = [this] (juce::Graphics& to, juce::Rectangle<float> at, bool lit)
    {
        const auto quiet = juce::Colour (0xff8d88a0);
        if (lit) drawWave (to, *wave, at, colour.interpolatedWith (juce::Colours::white, 0.22f), colour.interpolatedWith (col::bg, 0.12f));
        else     drawWave (to, *wave, at, quiet, quiet.interpolatedWith (col::bg, 0.24f));
    };
    auto put = [&] (bool lit)
    {
        if (Picture::drawingInMemory (g)) { draw (g, r, lit); return; }
        const float scale = juce::jmax (1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
        const int w = juce::jmax (1, juce::roundToInt (r.getWidth() * scale)), h = juce::jmax (1, juce::roundToInt (r.getHeight() * scale));
        if (shape.wave != wave || shape.colour != colour || shape.scale != scale)
        {
            shape.quiet.set ({}); shape.lit.set ({});
            shape.wave = wave; shape.colour = colour; shape.scale = scale;
        }
        auto& p = lit ? shape.lit : shape.quiet;
        if (! p.isValid() || p.get().getWidth() != w || p.get().getHeight() != h)
        {
            juce::Image made (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
            p.set (made);
            juce::Graphics m (made);
            m.addTransform (juce::AffineTransform::scale (scale));
            draw (m, r.withZeroOrigin(), lit);
        }
        p.draw (g, juce::AffineTransform::scale (1.0f / scale).translated (r.getX(), r.getY()));
    };
    put (false);
    if (progress <= 0.0f) return;
    const float x = r.getX() + r.getWidth() * juce::jmin (1.0f, progress);
    {
        juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (waveBox.withRight (juce::roundToInt (x)));
        put (true);
    }
    drawPlayhead (g, x, r);
}

void Dock::tick()
{
    const int shown = proc.getShownLoop(), queued = proc.getQueuedLoop();
    const auto& ls = proc.getLoops();
    const bool playing = proc.isLoopPlaying();
    juce::String t = "No loops", d, c;
    WavePtr p;
    float pr = (float) proc.loopProgress();
    if (juce::isPositiveAndBelow (shown, ls.size()))
    {
        const auto& l = ls.getReference (shown);
        t = l.isUser ? l.name : (slim ? loopShortName (l) : loopFamily (l) + ", " + loopShortName (l));
        d = l.timeSigText();
        c = loopFamily (l);
        if (auto* th = proc.loopThumb (shown)) p = th->wave;
        if (playing && proc.loopPositionBeats() < 0.0) { d = "Count in"; pr = 0.0f; }
        if (queued >= 0) d = "Next: " + loopShortName (ls.getReference (queued));
    }
    const auto co = loopColour (c);
    if (t != title || d != detail || p != wave || co != colour || std::abs (pr - progress) > 0.001f)
    {
        title = t; detail = d; wave = p; colour = co; progress = pr;
        repaint (loopBox);
    }
    const double beat = proc.loopPositionBeats();
    const float beatNow = playing && beat >= 0.0 && ! style().calm ? (float) std::exp (-3.2 * (beat - std::floor (beat))) : 0.0f;
    if (std::abs (beatNow - pulse) > 0.01f) { pulse = beatNow; repaint (playBtn.getBounds().expanded (26)); }
    const auto icon = playing ? Icon::stop : Icon::play;
    if (playBtn.icon != icon) { playBtn.icon = icon; playBtn.setTooltip (playing ? "Stop the loop (Space)" : "Play the loop (Space)"); playBtn.repaint(); }

    if (! bpm.isBeingEdited()) bpm.setText (bpmText (proc.getTempo()), juce::dontSendNotification);
    const bool locked = proc.getTempoLock(), own = proc.isOwnTempo(), hosted = proc.followingHost();
    const juce::String cap = hosted ? "Host tempo" : (locked ? "Locked" : (own ? "Loop's own" : "Back to own"));
    if (ownBtn.getButtonText() != cap) { ownBtn.setButtonText (cap); ownBtn.repaint(); }
    ownBtn.setInterceptsMouseClicks (! own && ! hosted && ! locked, false);
    ownBtn.setTooltip (! own && ! locked ? "Play this loop at its own tempo again" : "");
    for (auto* b : { &slower, &faster, &tapBtn }) b->setEnabled (! hosted);
    bpm.setEditable (! hosted, ! hosted, false);
    lockBtn.icon = locked ? Icon::lock : Icon::unlock;
    lockBtn.set (locked);
    clickBtn.set (proc.getClickOn());
    countBtn.set (proc.countIn.load());
    if (! master.isMouseButtonDown()) master.setValue (proc.masterGain.load(), juce::dontSendNotification);
    const float l = juce::jmax (proc.masterLevel.load(), level * 0.86f);
    if (std::abs (l - level) > 0.0004f) { level = l < 0.0008f ? 0.0f : l; repaint (meterBox); }
}

void Dock::resized()
{
    slim = host.isCompact();
    auto r = getLocalBounds().reduced (slim ? 5 : 8, slim ? 5 : 8);
    r.removeFromRight (slim ? 4 : 8);
    const int window = getWidth() + (slim ? 20 : 36);
    const int bh = slim ? 36 : 40, gap = slim ? 5 : 8;
    auto mid = [bh] (juce::Rectangle<int> a) { return a.withSizeKeepingCentre (a.getWidth(), bh); };

    playBtn.setBounds (r.removeFromLeft (r.getHeight()));
    playBtn.iconSize = slim ? 18.0f : 22.0f;
    r.removeFromLeft (slim ? 9 : 14);

    stopBtn.setBounds (mid (r.removeFromRight (slim ? 72 : 88)));
    r.removeFromRight (slim ? 8 : 16);
    master.setVisible (window > 1080);
    if (master.isVisible())
    {
        masterBox = r.removeFromRight (juce::jlimit (110, 190, window / 9));
        auto m = masterBox.withSizeKeepingCentre (masterBox.getWidth(), 48);
        m.removeFromTop (16);
        master.setBounds (m.removeFromTop (22).expanded (13, 0));
        meterBox = m.removeFromTop (6).withSizeKeepingCentre (masterBox.getWidth(), 3);
        r.removeFromRight (18);
    }
    else masterBox = meterBox = {};

    const bool words = window > 980;
    lockBtn.setButtonText (words ? "Tempo lock" : (slim ? "" : "Lock"));
    lockBtn.textSize = tapBtn.textSize = clickBtn.textSize = countBtn.textSize = stopBtn.textSize = slim ? 13.0f : 14.0f;
    for (auto* b : { &countBtn, &clickBtn, &tapBtn, &lockBtn })
    {
        b->setVisible (b != &countBtn || window > 860);
        if (! b->isVisible()) continue;
        b->setBounds (mid (r.removeFromRight (b->getButtonText().isEmpty() ? bh : b->idealWidth())));
        r.removeFromRight (gap);
    }
    r.removeFromRight (slim ? 2 : 8);
    auto tempo = r.removeFromRight (slim ? 124 : 162);
    slower.setBounds (mid (tempo.removeFromLeft (slim ? 30 : 38)).withSizeKeepingCentre (slim ? 30 : 36, 36));
    faster.setBounds (mid (tempo.removeFromRight (slim ? 30 : 38)).withSizeKeepingCentre (slim ? 30 : 36, 36));
    bpm.setFont (font (slim ? 20.0f : 27.0f, Weight::semibold));
    auto num = tempo.withSizeKeepingCentre (tempo.getWidth(), slim ? 40 : 50);
    ownBtn.setBounds (num.removeFromBottom (slim ? 15 : 18).expanded (4, 0));
    ownBtn.textSize = slim ? 11.0f : 12.0f;
    bpm.setBounds (num);
    r.removeFromRight (slim ? 4 : 12);
    loopBox = r.withWidth (juce::jmin (r.getWidth(), juce::jmax (460, window * 2 / 5)));
}

void Dock::paint (juce::Graphics& g)
{
    if (pulse > 0.01f)
    {
        // the beat, as light round the button
        const auto c = playBtn.getBounds().toFloat().getCentre();
        const float inner = (float) playBtn.getWidth() * 0.5f, outer = inner + 24.0f;
        if (glowColour != colour || ! glow.isValid())
        {
            const int n = juce::roundToInt (outer);                     // half size: it is all blur
            juce::Image made (juce::Image::ARGB, n, n, true, juce::SoftwareImageType());
            juce::Graphics m (made);
            m.addTransform (juce::AffineTransform::scale ((float) n / (outer * 2.0f)));
            juce::ColourGradient ring (colour.withAlpha (0.85f), outer, outer, colour.withAlpha (0.0f), outer * 2.0f, outer, true);
            ring.addColour (inner / outer, colour.withAlpha (0.75f));
            ring.addColour ((inner + 9.0f) / outer, colour.withAlpha (0.24f));
            m.setGradientFill (ring);
            m.fillEllipse (0.0f, 0.0f, outer * 2.0f, outer * 2.0f);
            glow.set (made);
            glowColour = colour;
        }
        const float s = outer * 2.0f / (float) glow.get().getWidth();
        glow.draw (g, juce::AffineTransform::scale (s).translated (c.x - outer, c.y - outer), juce::jlimit (0.0f, 1.0f, pulse));
    }
    auto r = loopBox.withSizeKeepingCentre (loopBox.getWidth(), slim ? 42 : 54);
    if (r.getWidth() > 30)
    {
        auto top = r.removeFromTop (slim ? 17 : 20);
        const auto df = font (slim ? 12.0f : 13.0f);
        const int dw = juce::jmin (top.getWidth() / 2, (int) juce::GlyphArrangement::getStringWidth (df, detail) + 4);
        g.setColour (detail.startsWith ("Next") ? colour : col::dim);
        g.setFont (df);
        g.drawText (detail, top.removeFromRight (dw), juce::Justification::centredRight, true);
        g.setColour (col::text);
        g.setFont (font (slim ? 13.0f : 14.5f, Weight::semibold));
        g.drawText (title, top.withTrimmedRight (8), juce::Justification::centredLeft, true);
        r.removeFromTop (slim ? 2 : 5);
        waveBox = r;
        if (wave != nullptr) paintWave (g);
    }
    if (! masterBox.isEmpty())
    {
        g.setColour (col::dim);
        g.setFont (font (12.5f));
        g.drawText ("Master", masterBox.withSizeKeepingCentre (masterBox.getWidth(), 48).removeFromTop (16), juce::Justification::centredLeft);
        const auto m = meterBox.toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.fillRoundedRectangle (m, 1.5f);
        const float v = onMeter (level);
        g.setColour (level > 0.99f ? col::red : col::green);
        g.fillRoundedRectangle (m.withWidth (m.getWidth() * v), 1.5f);
    }
}

void Dock::mouseUp (const juce::MouseEvent& e) { if (loopBox.contains (e.getPosition()) && onLoopName) onLoopName(); }
} // namespace ntxui
