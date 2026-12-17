/*
  ==============================================================================
    Nebula Tide X - light, glass and movement.

    Backdrop   the light behind everything: a few soft glows that follow the
               pad, the loop and the transitions. Worked out at a quarter of
               the window's size, because it has no detail to lose.
    Lens       one sheet of glass. It takes the light (and whatever page is
               passing underneath, blurred), bends it near the rim, and tints
               it so that words on top stay readable.
    Spring     anything that moves. One shared timer runs them, and only while
               something is moving.

    None of this touches the audio. "Reduce effects" turns the glass into a
    plain dark panel and makes every spring jump straight to its end.
  ==============================================================================
*/
#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace ntxui
{
// How this computer likes to see it; kept beside the setlists.
struct Style
{
    bool calm = false;       // "Reduce effects"
    bool stage = false;      // darker glass, for bright rooms
    juce::File file;
    void load (const juce::File&);
    void save() const;
};
Style& style();

//==============================================================================
class Motion;
class Spring
{
public:
    Spring (float value, float stiffness, float damping, std::function<void()> changed);
    ~Spring();
    void to (float target);             // moves there
    void set (float value);             // is there; does not call back
    float get() const { return value; }
    bool moving() const { return live; }
    float stiffness, damping, speed = 0.0f;

private:
    friend class Motion;
    bool step (float dt);               // false once it has settled
    float value, target;
    bool live = false;
    std::function<void()> changed;
    juce::SharedResourcePointer<Motion> motion;
    JUCE_DECLARE_NON_COPYABLE (Spring)
};

// What a button does under a finger: gives, springs back, and lights up where it was touched.
class Give
{
public:
    explicit Give (std::function<void()> changed) : size (1.0f, 420.0f, 15.0f, changed), glow (0.0f, 60.0f, 16.0f, changed) {}
    void press (juce::Point<float> where, float depth = 0.91f);
    void release();
    bool active() const { return size.moving() || glow.moving() || glow.get() > 0.0f; }
    juce::AffineTransform transform (juce::Rectangle<float>) const;
    void paint (juce::Graphics&, juce::Rectangle<float>, float radius) const;

private:
    Spring size, glow;
    juce::Point<float> at;
};

// The mark on the chosen one. Its leading edge runs ahead, so it stretches and then settles.
class Drop
{
public:
    explicit Drop (std::function<void()> changed) : left (0.0f, 300.0f, 25.0f, changed), right (0.0f, 300.0f, 25.0f, changed) {}
    void follow (int which, float x, float width);      // call while painting: runs when `which` changes, otherwise stays put
    void forget() { last = -1; }                        // next time, appear in place
    juce::Rectangle<float> bounds (float y, float height) const;
    void paint (juce::Graphics&, float y, float height, bool lit) const;

private:
    Spring left, right;
    int last = -1;
};

//==============================================================================
struct Spot { float x, y, radius; juce::Colour colour; float amount; };

// A picture made by the processor and shown by the graphics card. It is handed over once, not every time it is drawn.
class Picture
{
public:
    void set (const juce::Image& i) { made = i; shown = {}; }
    const juce::Image& get() const { return made; }
    void changed() { shown = {}; }
    bool isValid() const { return made.isValid(); }
    void draw (juce::Graphics&, const juce::AffineTransform&, float opacity = 1.0f) const;
    static bool drawingInMemory (juce::Graphics&);      // a snapshot, not the screen

private:
    juce::Image made;
    mutable juce::Image shown;
};

class Backdrop
{
public:
    static constexpr int step = 4;
    void setSize (int w, int h);
    void update (const juce::Array<Spot>&);
    void paint (juce::Graphics&) const;
    const juce::Image& image() const { return light.get(); }

private:
    int width = 0, height = 0;
    Picture light;
    std::vector<float> row;
};

// Draws part of a window small and soft. The result is a quarter of the size, see-through where nothing was drawn.
juce::Image softCopy (juce::Rectangle<int> area, int blur, const std::function<void (juce::Graphics&)>& draw);

class Lens
{
public:
    void setShape (int w, int h, float radius);
    // `behind` covers the whole window at a quarter of its size; `over` (optional) is a softCopy of just this area.
    void update (const juce::Image& behind, const juce::Image& over, juce::Point<int> position, float tint);
    void paint (juce::Graphics&, juce::Rectangle<float>) const;
    float getRadius() const { return radius; }

private:
    int w = 0, h = 0;
    float radius = 0.0f;
    struct Source { float x, y; };
    std::vector<Source> sources;        // for each pixel of the result: where its light comes from
    std::vector<float> strip;
    Picture result;                     // half the size
};

// The bright line round a piece of glass. It turns a little with the pointer.
void drawRim (juce::Graphics&, juce::Rectangle<float>, float radius, float strength = 1.0f);
// A quiet panel or tile that the light shows through.
void drawCard (juce::Graphics&, juce::Rectangle<float>, float radius, bool over = false);

// A floating sheet of glass behind some controls.
class GlassPane : public juce::Component
{
public:
    void place (juce::Rectangle<int> area, float radius);
    juce::Rectangle<int> area() const { return getBounds().reduced (margin); }
    void update (const juce::Image& behind, int contentStamp, const std::function<void (juce::Graphics&)>& drawContent);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override { return getLocalBounds().reduced (margin).contains (x, y); }

private:
    static constexpr int margin = 28;
    Lens lens;
    Picture shadow;
    juce::Image content;
    int stamp = -1;
};
} // namespace ntxui
