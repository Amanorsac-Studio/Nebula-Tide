/*
  ==============================================================================
    Nebula Tide X - light, glass and movement. See XGlass.h.
  ==============================================================================
*/
#include "XGlass.h"

namespace ntxui
{
Style& style() { static Style s; return s; }

void Style::load (const juce::File& f)
{
    file = f;
    const auto words = juce::StringArray::fromTokens (f.loadFileAsString(), true);
    calm = words.contains ("calm");
    stage = words.contains ("stage");
}

void Style::save() const
{
    if (file == juce::File()) return;
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::String (stage ? "stage" : "clear") + (calm ? " calm" : ""));
}

//==============================================================================
class Motion : private juce::Timer
{
public:
    void add (Spring* s)    { springs.addIfNotAlreadyThere (s); if (! isTimerRunning()) { last = juce::Time::getMillisecondCounterHiRes(); startTimerHz (60); } }
    void remove (Spring* s) { springs.removeFirstMatchingValue (s); }

private:
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.001, 0.05, (now - last) * 0.001) / 6.0f;
        last = now;
        const auto moving = springs;
        for (auto* s : moving)
        {
            if (! springs.contains (s)) continue;              // gone since the last one moved
            bool going = true;
            for (int i = 0; i < 6 && going; ++i) going = s->step (dt);
            if (! going) { s->live = false; springs.removeFirstMatchingValue (s); }
            if (s->changed) s->changed();
        }
        if (springs.isEmpty()) stopTimer();
    }
    juce::Array<Spring*> springs;
    double last = 0.0;
};

Spring::Spring (float v, float k, float d, std::function<void()> c) : stiffness (k), damping (d), value (v), target (v), changed (std::move (c)) {}
Spring::~Spring() { motion->remove (this); }

void Spring::to (float t)
{
    target = t;
    if (style().calm) { value = t; speed = 0.0f; if (changed) changed(); return; }
    if (value == t && speed == 0.0f) return;
    live = true;
    motion->add (this);
}

void Spring::set (float v) { value = target = v; speed = 0.0f; live = false; motion->remove (this); }

bool Spring::step (float dt)
{
    speed += ((target - value) * stiffness - speed * damping) * dt;
    value += speed * dt;
    if (std::abs (speed) + std::abs (target - value) > 0.004f) return true;
    value = target;
    speed = 0.0f;
    return false;
}

//==============================================================================
void Give::press (juce::Point<float> where, float depth)
{
    at = where;
    glow.stiffness = 400.0f; glow.damping = 40.0f;
    if (! style().calm) glow.to (1.0f);
    size.to (depth);
}

void Give::release()
{
    glow.stiffness = 60.0f; glow.damping = 16.0f;
    glow.to (0.0f);
    size.to (1.0f);
}

juce::AffineTransform Give::transform (juce::Rectangle<float> r) const
{
    float s = size.get();
    if (s > 1.0f) s = 1.0f - (s - 1.0f) * 0.5f;            // nothing can be drawn outside, so the bounce dips instead
    return juce::AffineTransform::scale (s, s, r.getCentreX(), r.getCentreY());
}

void Give::paint (juce::Graphics& g, juce::Rectangle<float> r, float radius) const
{
    const float a = juce::jlimit (0.0f, 1.0f, glow.get());
    if (a < 0.01f) return;
    juce::ColourGradient light (juce::Colours::white.withAlpha (0.40f * a), at, juce::Colours::white.withAlpha (0.0f), at.translated (110.0f, 0.0f), true);
    g.setGradientFill (light);
    g.fillRoundedRectangle (r, radius);
}

//==============================================================================
void Drop::follow (int which, float x, float width)
{
    if (which == last && (left.moving() || right.moving())) return;
    if (which == last || last < 0) { left.set (x); right.set (x + width); last = which; return; }
    last = which;
    const bool goingRight = x > left.get();
    auto& lead = goingRight ? right : left;
    auto& trail = goingRight ? left : right;
    lead.stiffness = 520.0f;  lead.damping = 34.0f;
    trail.stiffness = 210.0f; trail.damping = 23.0f;
    left.to (x);
    right.to (x + width);
}

juce::Rectangle<float> Drop::bounds (float y, float height) const
{
    const float squash = juce::jmin (height * 0.12f, std::abs (left.speed - right.speed) * 0.0016f);
    return { left.get(), y + squash, juce::jmax (8.0f, right.get() - left.get()), height - 2.0f * squash };
}

void Drop::paint (juce::Graphics& g, float y, float height, bool lit) const
{
    const auto r = bounds (y, height);
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    g.setGradientFill (lit ? juce::ColourGradient::vertical (juce::Colour (0xffd0beff), r.getY(), juce::Colour (0xff9a7af2), r.getBottom())
                           : juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.33f), r.getY(), juce::Colours::white.withAlpha (0.15f), r.getBottom()));
    g.fillRoundedRectangle (r, rad);
    juce::ColourGradient edge (juce::Colours::white.withAlpha (lit ? 0.95f : 0.75f), 0, r.getY(), juce::Colours::white.withAlpha (lit ? 0.45f : 0.28f), 0, r.getBottom(), false);
    edge.addColour (0.35, juce::Colours::white.withAlpha (lit ? 0.25f : 0.10f));
    edge.addColour (0.75, juce::Colours::white.withAlpha (lit ? 0.15f : 0.06f));
    g.setGradientFill (edge);
    g.drawRoundedRectangle (r.reduced (0.6f), rad - 0.6f, 1.2f);
}

//==============================================================================
bool Picture::drawingInMemory (juce::Graphics& g) { return dynamic_cast<juce::LowLevelGraphicsSoftwareRenderer*> (&g.getInternalContext()) != nullptr; }

void Picture::draw (juce::Graphics& g, const juce::AffineTransform& t, float opacity) const
{
    if (! made.isValid()) return;
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.setOpacity (opacity);
    if (drawingInMemory (g)) { g.drawImageTransformed (made, t); return; }
    if (! shown.isValid()) shown = juce::NativeImageType().convert (made);
    g.drawImageTransformed (shown, t);
}

//==============================================================================
// Half a step of noise, so that slow gradients never show bands.
static const std::array<float, 4096>& grain()
{
    static const auto table = []
    {
        std::array<float, 4096> t {};
        juce::Random r (7);
        for (auto& v : t) v = r.nextFloat();
        return t;
    }();
    return table;
}

static juce::uint8 toByte (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) v); }

void Backdrop::setSize (int w, int h)
{
    if (w == width && h == height) return;
    width = w; height = h;
    light.set (juce::Image (juce::Image::ARGB, juce::jmax (1, (w + step - 1) / step), juce::jmax (1, (h + step - 1) / step), true, juce::SoftwareImageType()));
}

void Backdrop::update (const juce::Array<Spot>& spots)
{
    if (! light.isValid()) return;
    auto target = light.get();
    light.changed();
    const int W = target.getWidth(), H = target.getHeight();
    row.resize ((size_t) W * 3);
    juce::Image::BitmapData d (target, juce::Image::BitmapData::writeOnly);
    const auto& noise = grain();
    for (int y = 0; y < H; ++y)
    {
        // `row` holds what is still dark; every glow takes a share of it away (a screen blend)
        for (int x = 0; x < W; ++x) { row[(size_t) x * 3] = 247.0f; row[(size_t) x * 3 + 1] = 248.0f; row[(size_t) x * 3 + 2] = 242.0f; }
        const float py = ((float) y + 0.5f) * (float) step;
        for (const auto& s : spots)
        {
            const float dy = (py - s.y) / s.radius, left = 1.0f - dy * dy;
            if (left <= 0.0f || s.amount <= 0.003f) continue;
            const float reach = std::sqrt (left) * s.radius;
            const int from = juce::jmax (0, (int) ((s.x - reach) / (float) step)), to = juce::jmin (W, (int) ((s.x + reach) / (float) step) + 2);
            const float r = s.colour.getFloatRed() * s.amount, g = s.colour.getFloatGreen() * s.amount, b = s.colour.getFloatBlue() * s.amount, k = (float) step / s.radius;
            float dx = ((float) from + 0.5f) * k - s.x / s.radius;
            for (int x = from; x < to; ++x, dx += k)
            {
                const float f = juce::jmax (0.0f, left - dx * dx), v = f * f * f;
                auto* p = row.data() + x * 3;
                p[0] *= 1.0f - v * r; p[1] *= 1.0f - v * g; p[2] *= 1.0f - v * b;
            }
        }
        auto* line = d.getLinePointer (y);
        for (int x = 0; x < W; ++x)
        {
            const float n = noise[(size_t) (((y * 61) ^ (x * 7) ^ (x >> 5) * 131) & 4095)];
            const auto* p = row.data() + x * 3;
            reinterpret_cast<juce::PixelARGB*> (line + x * d.pixelStride)->setARGB (255, toByte (255.0f - p[0] + n), toByte (255.0f - p[1] + n), toByte (255.0f - p[2] + n));
        }
    }
}

void Backdrop::paint (juce::Graphics& g) const { light.draw (g, juce::AffineTransform::scale ((float) step)); }

//==============================================================================
static void softenLines (juce::uint8* data, int count, int stride, int lines, int lineStride, int radius)
{
    std::vector<int> in ((size_t) count * 4);
    const int size = radius * 2 + 1;
    for (int l = 0; l < lines; ++l, data += lineStride)
    {
        for (int i = 0; i < count; ++i) for (int c = 0; c < 4; ++c) in[(size_t) (i * 4 + c)] = data[i * stride + c];
        for (int c = 0; c < 4; ++c)
        {
            auto at = [&] (int i) { return in[(size_t) (juce::jlimit (0, count - 1, i) * 4 + c)]; };
            int sum = 0;
            for (int i = -radius; i <= radius; ++i) sum += at (i);
            for (int i = 0; i < count; ++i) { data[i * stride + c] = (juce::uint8) (sum / size); sum += at (i + radius + 1) - at (i - radius); }
        }
    }
}

juce::Image softCopy (juce::Rectangle<int> area, int blur, const std::function<void (juce::Graphics&)>& draw)
{
    // drawn at half size and averaged down to a quarter, so thin lines do not flicker as they move
    const int w = juce::jmax (1, (area.getWidth() + 3) / 4), h = juce::jmax (1, (area.getHeight() + 3) / 4);
    juce::Image half (juce::Image::ARGB, w * 2, h * 2, true, juce::SoftwareImageType()), out (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
    {
        juce::Graphics g (half);
        g.addTransform (juce::AffineTransform::translation ((float) -area.getX(), (float) -area.getY()).scaled (0.5f));
        draw (g);
    }
    juce::Image::BitmapData a (half, juce::Image::BitmapData::readOnly), b (out, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < h; ++y)
    {
        const auto* p = a.getLinePointer (y * 2); const auto* q = a.getLinePointer (y * 2 + 1);
        auto* o = b.getLinePointer (y);
        for (int x = 0; x < w; ++x, p += 8, q += 8, o += 4)
            for (int c = 0; c < 4; ++c) o[c] = (juce::uint8) ((p[c] + p[c + 4] + q[c] + q[c + 4] + 2) / 4);
    }
    for (int i = 0; i < 2 && blur > 0; ++i)
    {
        softenLines (b.data, w, 4, h, b.lineStride, blur);
        softenLines (b.data, h, b.lineStride, w, 4, blur);
    }
    return out;
}

//==============================================================================
void Lens::setShape (int width, int height, float r)
{
    r = juce::jmin (r, (float) height * 0.5f, (float) width * 0.5f);
    if (w == width && h == height && radius == r) return;
    w = width; h = height; radius = r;
    if (w < 2 || h < 2) { result.set ({}); return; }
    const int W = (w + 1) / 2 + 1, H = (h + 1) / 2 + 1;         // one spare, so the far edge never wraps round
    result.set (juce::Image (juce::Image::ARGB, W, H, true, juce::SoftwareImageType()));
    sources.resize ((size_t) (W * H));
    const float band = juce::jmin (22.0f, (float) h * 0.42f), bend = 34.0f, hw = (float) w * 0.5f, hh = (float) h * 0.5f;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
        {
            const float px = juce::jmin ((float) w, (float) x * 2.0f + 1.0f), py = juce::jmin ((float) h, (float) y * 2.0f + 1.0f), ux = px - hw, uy = py - hh;
            const float qx = std::abs (ux) - hw + r, qy = std::abs (uy) - hh + r, mx = juce::jmax (qx, 0.0f), my = juce::jmax (qy, 0.0f), len = std::sqrt (mx * mx + my * my);
            const float inside = r - len - juce::jmin (juce::jmax (qx, qy), 0.0f);
            const float nx = len > 0.0f ? mx / len : (qx > qy ? 1.0f : 0.0f), ny = len > 0.0f ? my / len : (qx > qy ? 0.0f : 1.0f);
            const float t = juce::jlimit (0.0f, 1.0f, 1.0f - juce::jmax (0.0f, inside) / band), m = bend * (1.0f - std::sqrt (1.0f - t * t));
            const float sx = px - (ux < 0 ? -1.0f : 1.0f) * nx * m, sy = py - (uy < 0 ? -1.0f : 1.0f) * ny * m;
            sources[(size_t) (y * W + x)] = { juce::jlimit (0.0f, (float) w, sx) * 0.25f, juce::jlimit (0.0f, (float) h, sy) * 0.25f };
        }
}

void Lens::update (const juce::Image& behind, const juce::Image& over, juce::Point<int> pos, float tint)
{
    if (! result.isValid() || ! behind.isValid()) return;
    // 1. what is behind this piece, at a quarter of the size, with its colours deepened and tinted
    const int W = w / 4 + 3, H = h / 4 + 3;
    strip.resize ((size_t) (W * H * 3));
    {
        juce::Image::BitmapData b (behind, juce::Image::BitmapData::readOnly);
        std::unique_ptr<juce::Image::BitmapData> o;
        if (over.isValid()) o = std::make_unique<juce::Image::BitmapData> (over, juce::Image::BitmapData::readOnly);
        const int bw = b.width, bh = b.height;
        const float ox = (float) pos.x * 0.25f, oy = (float) pos.y * 0.25f, keep = 1.0f - tint;
        for (int y = 0; y < H; ++y)
        {
            const int by = juce::jlimit (0, bh - 1, (int) (oy + (float) y));
            const auto* line = b.getLinePointer (by);
            const auto* top = o != nullptr ? o->getLinePointer (juce::jmin (y, o->height - 1)) : nullptr;
            auto* s = strip.data() + y * W * 3;
            for (int x = 0; x < W; ++x, s += 3)
            {
                const auto* p = reinterpret_cast<const juce::PixelARGB*> (line + juce::jlimit (0, bw - 1, (int) (ox + (float) x)) * 4);
                float r = p->getRed(), g = p->getGreen(), bl = p->getBlue();
                if (top != nullptr)
                {
                    const auto* q = reinterpret_cast<const juce::PixelARGB*> (top + juce::jmin (x, o->width - 1) * 4);
                    const float k = 1.0f - (float) q->getAlpha() / 255.0f;
                    r = r * k + q->getRed(); g = g * k + q->getGreen(); bl = bl * k + q->getBlue();
                }
                const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * bl;
                auto rich = [lum] (float c) { return juce::jlimit (0.0f, 255.0f, lum + (c - lum) * 1.6f); };
                s[0] = rich (r) * keep + 18.0f * tint; s[1] = rich (g) * keep + 15.0f * tint; s[2] = rich (bl) * keep + 28.0f * tint;
            }
        }
    }
    // 2. bent through the glass
    auto target = result.get();
    result.changed();
    juce::Image::BitmapData d (target, juce::Image::BitmapData::writeOnly);
    const auto& noise = grain();
    for (int y = 0; y < d.height; ++y)
    {
        const float f = (float) y / (float) d.height, sheen = f < 0.46f ? 0.10f - 0.08f * (f / 0.46f) : 0.02f + 0.03f * ((f - 0.46f) / 0.54f);
        const auto* src = sources.data() + y * d.width;
        auto* out = d.getLinePointer (y);
        for (int x = 0; x < d.width; ++x, out += d.pixelStride)
        {
            const float sx = src[x].x, sy = src[x].y;
            const int ix = juce::jmin (W - 2, (int) sx), iy = juce::jmin (H - 2, (int) sy);
            const float fx = sx - (float) ix, fy = sy - (float) iy;
            const auto* a = strip.data() + (iy * W + ix) * 3; const auto* b = a + W * 3;
            float c[3];
            for (int k = 0; k < 3; ++k)
            {
                const float u = a[k] + (a[k + 3] - a[k]) * fx, v = b[k] + (b[k + 3] - b[k]) * fx, m = u + (v - u) * fy;
                c[k] = m + (255.0f - m) * sheen + noise[(size_t) ((y * 61 + x * 7 + k) & 4095)];
            }
            reinterpret_cast<juce::PixelARGB*> (out)->setARGB (255, toByte (c[0]), toByte (c[1]), toByte (c[2]));
        }
    }
}

void Lens::paint (juce::Graphics& g, juce::Rectangle<float> r) const
{
    if (style().calm || ! result.isValid())
    {
        g.setColour (juce::Colour (0xfa15131d));
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        return;
    }
    {
        juce::Graphics::ScopedSaveState keep (g);
        juce::Path shape;
        shape.addRoundedRectangle (r, radius);
        g.reduceClipRegion (shape);
        result.draw (g, juce::AffineTransform::scale (2.0f).translated (r.getX(), r.getY()));
    }
    drawRim (g, r, radius);
}

//==============================================================================
void drawRim (juce::Graphics& g, juce::Rectangle<float> r, float radius, float strength)
{
    const float turn = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().x / 1920.0f;
    const float x = r.getX() + r.getWidth() * juce::jlimit (0.0f, 0.5f, 0.1f + turn * 0.3f);
    auto white = [strength] (float a) { return juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, a * strength)); };
    juce::ColourGradient edge (white (0.80f), x, r.getY() - 2.0f, white (0.50f), x + r.getHeight() * 0.7f, r.getBottom() + 2.0f, false);
    edge.addColour (0.30, white (0.20f));
    edge.addColour (0.55, white (0.07f));
    edge.addColour (0.80, white (0.18f));
    g.setGradientFill (edge);
    g.drawRoundedRectangle (r.reduced (0.6f), radius - 0.6f, 1.2f);
}

void drawCard (juce::Graphics& g, juce::Rectangle<float> r, float radius, bool over)
{
    g.setColour (juce::Colour (over ? 0xd02b273a : 0xbd1c1927));
    g.fillRoundedRectangle (r, radius);
    juce::ColourGradient edge (juce::Colours::white.withAlpha (0.16f), 0, r.getY(), juce::Colours::white.withAlpha (0.035f), 0, r.getY() + juce::jmin (40.0f, r.getHeight()), false);
    g.setGradientFill (edge);
    g.drawRoundedRectangle (r.reduced (0.5f), radius - 0.5f, 1.0f);
}

//==============================================================================
void GlassPane::place (juce::Rectangle<int> where, float radius)
{
    setBounds (where.expanded (margin));
    const bool same = lens.getRadius() == radius && shadow.isValid() && shadow.get().getWidth() == getWidth() / 4 + 1 && shadow.get().getHeight() == getHeight() / 4 + 1;
    lens.setShape (where.getWidth(), where.getHeight(), radius);
    stamp = -1;
    if (same || where.isEmpty()) return;
    juce::Image dark (juce::Image::ARGB, getWidth() / 4 + 1, getHeight() / 4 + 1, true, juce::SoftwareImageType());
    shadow.set (dark);
    {
        juce::Graphics g (dark);
        g.setColour (juce::Colours::black.withAlpha (0.46f));
        g.fillRoundedRectangle (getLocalBounds().reduced (margin - 2).toFloat() / 4.0f, radius / 4.0f);
    }
    juce::Image::BitmapData d (dark, juce::Image::BitmapData::readWrite);
    for (int i = 0; i < 2; ++i)
    {
        softenLines (d.data, d.width, 4, d.height, d.lineStride, 2);
        softenLines (d.data, d.height, d.lineStride, d.width, 4, 2);
    }
}

void GlassPane::update (const juce::Image& behind, int contentStamp, const std::function<void (juce::Graphics&)>& draw)
{
    if (! isVisible() || style().calm) return;
    if (contentStamp != stamp) { content = softCopy (area(), 1, draw); stamp = contentStamp; }
    lens.update (behind, content, area().getPosition(), style().stage ? 0.70f : 0.42f);
}

void GlassPane::paint (juce::Graphics& g)
{
    shadow.draw (g, juce::AffineTransform::scale (4.0f).translated (0.0f, 8.0f));
    lens.paint (g, getLocalBounds().reduced (margin).toFloat());
}
} // namespace ntxui
