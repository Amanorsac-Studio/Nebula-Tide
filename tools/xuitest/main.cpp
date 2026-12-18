// The real Nebula Tide X processor and window, driven without a screen.
// NebulaXUiTest <folder>: checks behaviour, then saves a picture of every page.
// The person's own setlist file is put back as it was afterwards.
#include "../../src/x/XEditor.h"
#include "../../src/x/XAudio.h"
#include <windows.h>
#include <iostream>

using P = NebulaTideXProcessor;
static int failures = 0;
// Everything but --lock is about the app once it is open.
static std::unique_ptr<P> unlocked() { auto p = std::make_unique<P>(); p->needsKey.store (false); return p; }
static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << (detail.isEmpty() ? juce::String() : "   [" + detail + "]") << std::endl;
    if (! ok) ++failures;
}
static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    MSG m;
    while (juce::Time::getMillisecondCounter() < end)
    {
        while (PeekMessage (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessage (&m); }
        Sleep (2);
    }
}
static constexpr int block = 480;
static juce::AudioBuffer<float> render (P& p, double seconds, int channels = 2)
{
    const int n = (int) (seconds * 48000.0) / block * block;
    juce::AudioBuffer<float> all (channels, n), b (channels, block);
    juce::MidiBuffer midi;
    for (int at = 0; at < n; at += block)
    {
        b.clear(); midi.clear();
        p.processBlock (b, midi);
        for (int c = 0; c < channels; ++c) all.copyFrom (c, at, b, c, 0, block);
    }
    return all;
}
static void click (juce::Component& root, int x, int y)
{
    auto* c = root.getComponentAt (x, y);
    if (c == nullptr) return;
    for (auto* q = c; q != nullptr; q = q->getParentComponent())
        if (auto* b = dynamic_cast<juce::Button*> (q)) { b->triggerClick(); pump (120); return; }
    const auto pos = c->getLocalPoint (&root, juce::Point<int> (x, y)).toFloat();
    const auto now = juce::Time::getCurrentTime();
    juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys::leftButtonModifier,
                        0, 0, 0, 0, 0, c, c, now, pos, now, 1, false);
    c->mouseDown (e);
    c->mouseUp (e);
    pump (60);
}
template <typename T> static T* find (juce::Component& root, std::function<bool (T&)> ok)
{
    for (auto* c : root.getChildren())
    {
        if (! c->isVisible()) continue;
        if (auto* t = dynamic_cast<T*> (c)) if (ok (*t)) return t;
        if (auto* t = find<T> (*c, ok)) return t;
    }
    return nullptr;
}
static bool press (juce::Component& root, const juce::String& text)
{
    auto* b = find<juce::Button> (root, [&] (juce::Button& x) { return x.getButtonText() == text; });
    if (b == nullptr) { check (false, "there is a button called " + text); return false; }
    b->triggerClick(); pump (150);
    return true;
}
static juce::File out;
static void shot (juce::Component& c, const juce::String& name)
{
    pump (450);                                                  // let things come to rest
    c.createComponentSnapshot (c.getLocalBounds()); pump (500);  // the first one sets the marks moving
    auto f = out.getChildFile (name + ".png");
    f.deleteFile();
    juce::FileOutputStream s (f);
    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), s);
}
// The shape of each transition against its own samples, then a picture of three of them.
static int waveTest()
{
    using ntxui::Wave;
    const int width = 300;
    {
        juce::AudioBuffer<float> none (2, 48000); none.clear();
        bool flat = true;
        for (auto& c : Wave::from (none)->columns (width)) flat = flat && c.low == 0.0f && c.high == 0.0f && c.rms == 0.0f;
        check (flat, "silence is flat");
        juce::AudioBuffer<float> odd (2, 48000); odd.clear();
        odd.setSample (1, 24000, 0.8f); odd.setSample (0, 24001, -0.2f);
        const auto c = Wave::from (odd)->columns (width);
        check (std::abs (c[150].high - 1.0f) < 1.0e-5f && std::abs (c[150].low + 0.25f) < 1.0e-5f, "one sample up and one down are both kept, each at its own height");
    }
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    auto load = [&formats] (const char* name)
    {
        juce::AudioBuffer<float> b;
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (juce::File (NEBULA_X_FX_DIR).getChildFile (juce::String (name) + ".flac")));
        if (r != nullptr) { b.setSize (2, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); }
        return b;
    };
    const char* names[] = { "Shimmer Riser", "Big Impact", "Snare Roll Build" };
    juce::Image page (juce::Image::ARGB, 1200, 630, true, juce::SoftwareImageType());
    juce::Graphics g (page); g.fillAll (ntxui::col::tile);
    for (int k = 0; k < 3; ++k)
    {
        const auto audio = load (names[k]);
        const auto wave = Wave::from (audio);
        const auto cols = wave->columns (width);
        const int n = audio.getNumSamples();
        check (n > 0, juce::String (names[k]) + " opens");
        if (n == 0) continue;
        // every sample straight from the decoder must be inside its column, and no column may be taller than its samples nearby
        const float top = audio.getMagnitude (0, n);
        bool inside = true, honest = true;
        for (int c = 0; c < width; ++c)
        {
            const int a = (int) ((juce::int64) n * c / width), b = (int) ((juce::int64) n * (c + 1) / width), slack = wave->samplesPerBlock;
            const int wa = juce::jmax (0, a - slack), wb = juce::jmin (n, b + slack);
            float lo = 1.0f, hi = -1.0f, wlo = 1.0f, whi = -1.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto r = audio.findMinMax (ch, a, b - a), w = audio.findMinMax (ch, wa, wb - wa);
                lo = juce::jmin (lo, r.getStart()); hi = juce::jmax (hi, r.getEnd()); wlo = juce::jmin (wlo, w.getStart()); whi = juce::jmax (whi, w.getEnd());
            }
            const auto& q = cols[(size_t) c];
            inside = inside && q.high * top >= hi - 1.0e-5f && q.low * top <= lo + 1.0e-5f;
            honest = honest && q.high * top <= whi + 1.0e-5f && q.low * top >= wlo - 1.0e-5f;
        }
        check (inside && honest, "and its shape is its samples, up and down");
        auto tall = [&cols] (int from, int to) { float m = 0; for (int i = from; i < to; ++i) m = juce::jmax (m, cols[(size_t) i].high, -cols[(size_t) i].low); return m; };
        if (k == 0) check (tall (0, 15) < 0.5f * tall (100, 180) && tall (280, 300) < 0.1f, "the riser grows and dies away", juce::String (tall (0, 15), 2) + ", " + juce::String (tall (100, 180), 2) + ", " + juce::String (tall (280, 300), 2));
        if (k == 1) check (tall (0, 4) > 0.5f && tall (240, 300) < 0.08f, "the impact starts sharp and ends quiet", juce::String (tall (0, 4), 2) + ", " + juce::String (tall (240, 300), 2));
        if (k == 2)
        {
            int hits = 0;                                        // a rise to at least twice the dip before it
            float dip = 1.0f, crest = 0.0f; bool rising = false;
            for (int i = 0; i < width; ++i)
            {
                const float h = tall (i, i + 1);
                if (! rising) { dip = juce::jmin (dip, h); if (h > 2.0f * dip && h > 0.06f) { rising = true; ++hits; crest = h; } }
                else { crest = juce::jmax (crest, h); if (h < 0.5f * crest) { rising = false; dip = h; } }
            }
            check (hits >= 8, "the snare roll shows its separate hits", juce::String (hits) + " counted");
        }
        const auto colour = ntxui::transitionColour (ntxui::transitionKind (names[k]));
        ntxui::drawWave (g, *wave, { 30.0f, 15.0f + 205.0f * (float) k, 1140.0f, 190.0f }, colour, colour.interpolatedWith (ntxui::col::tile, 0.24f));
    }
    auto f = out.getChildFile ("wave-three.png"); f.deleteFile(); { juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (page, s); }

    auto own = unlocked();
    own->setRateAndBufferSizeDetails (48000.0, 512); own->prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (own->createEditor());
    auto& e = *dynamic_cast<NebulaTideXEditor*> (ed.get());
    e.setSize (1280, 760);
    pump (9000);
    own->selectLoop (10); pump (1500); own->playLoop(); render (*own, 1.2);
    const auto& list = own->getAuxSounds (0);
    for (int i = 0; i < list.size(); ++i) for (auto* name : names) if (list.getReference (i).name == name) own->triggerAux (0, i);
    render (*own, 1.3);
    shot (e, "wave-app");
    e.setSize (820, 390); shot (e, "wave-phone");
    e.setSize (1280, 760);
    for (int i = 0; i < 60 && own->auxThumb (1, own->getAuxSounds (1).size() - 1) == nullptr; ++i) pump (1000);
    int missing = 0;
    for (int i = 0; i < own->getLoops().size(); ++i) { auto* th = own->loopThumb (i); missing += th == nullptr || th->wave == nullptr || th->wave->blocks.empty() ? 1 : 0; }
    for (int c = 0; c < 2; ++c) for (int i = 0; i < own->getAuxSounds (c).size(); ++i) { auto* th = own->auxThumb (c, i); missing += th == nullptr || th->wave == nullptr || th->wave->blocks.empty() ? 1 : 0; }
    check (missing == 0, "every loop, texture and transition has its waveform", juce::String (missing) + " missing");
    e.showPage (1); shot (e, "wave-loops");
    if (own->getAuxSounds (1).size() > 1) own->triggerAux (1, 1);
    pump (800); render (*own, 0.5);
    e.showPage (3); shot (e, "wave-textures");
    ed.reset(); own->editorBeingDeleted (nullptr); own.reset();
    std::cout << (failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
    return failures;
}
// NebulaXUiTest <folder> --load: the real window on the real screen, while a
// thread plays at the speed of an audio device. How much does drawing cost, and does the sound ever run late?
struct Player : public juce::Thread
{
    Player (P& x) : juce::Thread ("sound"), p (x) {}
    void run() override
    {
        constexpr int n = 128;
        juce::AudioBuffer<float> b (2, n);
        juce::MidiBuffer midi;
        double next = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            const double start = juce::Time::getMillisecondCounterHiRes();
            b.clear(); midi.clear();
            if (const int m = send.exchange (0); m != 0) midi.addEvent (juce::MidiMessage ((m >> 16) & 0xff, (m >> 8) & 0xff, m & 0xff), 0);
            p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c) peak = juce::jmax (peak.load(), b.getMagnitude (c, 0, n));
            if (const int s = watch.load(); s >= 0)
            {
                const bool on = p.strips[s].level.load() > 0.0005f;
                if (on == wanted.load()) { heardAt.store (juce::Time::getMillisecondCounterHiRes()); watch.store (-1); }
            }
            const double took = juce::Time::getMillisecondCounterHiRes() - start;
            total = total.load() + took; ++blocks; longest = juce::jmax (longest.load(), took);
            if (took > n / 48.0) ++late;
            next += n / 48.0;
            while (juce::Time::getMillisecondCounterHiRes() < next) if (next - juce::Time::getMillisecondCounterHiRes() > 1.5) Sleep (1); else juce::Thread::yield();
        }
    }
    P& p;
    std::atomic<double> total { 0 }, longest { 0 };
    std::atomic<float> peak { 0 };
    std::atomic<int> blocks { 0 }, late { 0 };
    // one MIDI message for the next block, and the moment a strip goes loud or quiet
    std::atomic<int> send { 0 }, watch { -1 };
    std::atomic<bool> wanted { true };
    std::atomic<double> heardAt { 0 };
};
// How long from the press until the sound is there, or gone. With `frozen` the
// window is busy all that time, as it is while drawing something big.
static double wait (Player& player, int strip, bool on, std::function<void()> go, bool frozen = false, int limit = 9000)
{
    player.wanted.store (on);
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    go();
    player.watch.store (strip);
    while (player.watch.load() >= 0 && juce::Time::getMillisecondCounterHiRes() - t0 < limit) if (frozen) Sleep (1); else pump (1);
    const bool heard = player.watch.exchange (-1) < 0;
    return heard ? player.heardAt.load() - t0 : 1.0e6;
}
static void startTest (P& p)
{
    std::cout << "Starting and stopping, in milliseconds" << std::endl;
    Player player (p);
    player.startThread (juce::Thread::Priority::highest);
    auto say = [] (const char* what, double ms, double most) { check (ms < most, what, juce::String (ms, 1) + " ms"); };
    auto midi = [&player] (int a, int b, int c) { return [&player, a, b, c] { player.send.store (a << 16 | b << 8 | c); }; };
    auto quiet = [&] { p.stopAll(); pump (6500); };

    say ("a loop starts",                 wait (player, P::loopStrip, true,  [&] { p.playLoop(); }), 30);
    say ("a loop stops",                  wait (player, P::loopStrip, false, [&] { p.stopLoop(); }), 40);
    say ("a loop not used before starts", wait (player, P::loopStrip, true,  [&] { p.selectLoop (40); p.playLoop(); }), 30);
    quiet();
    say ("a transition starts",           wait (player, P::fx, true,  [&] { p.triggerAux (0, 2); }), 60);
    say ("a transition stops",            wait (player, P::fx, false, [&] { p.stopTransition (2); }), 120);
    say ("a pad starts",                  wait (player, P::pads, true,  [&] { p.selectPad (0); }), 60);
    pump (6000);
    p.stopPad(); pump (9000);
    say ("the pad starts again in another key", wait (player, P::pads, true,  [&] { p.keyCommand (5); }), 60);
    quiet();
    say ("a texture starts",              wait (player, P::textures, true,  [&] { p.triggerAux (1, 0); }), 100);
    pump (1000);
    say ("a texture stops",               wait (player, P::textures, false, [&] { p.stopAux (1); }), 400);
    say ("a MIDI note starts a transition while the window is busy", wait (player, P::fx, true, midi (0x90, 38, 100), true, 1500), 30);
    quiet();

    std::cout << "Sound library" << std::endl;
    {
        ntlib::Reader lib;
        if (lib.open (P::currentLibraryFile()))
        {
            const auto& e = lib.getEntries().getReference (lib.getEntries().size() / 2);
            const auto whole = lib.read (e);
            auto s = lib.openEntry (e.path);
            juce::Random r (7);
            bool same = s != nullptr && s->getTotalLength() == (juce::int64) whole.getSize();
            juce::HeapBlock<char> part (100000);
            for (int i = 0; same && i < 400; ++i)
            {
                const auto at = r.nextInt ((int) whole.getSize());
                const int want = 1 + r.nextInt (99999), left = (int) whole.getSize() - at;
                s->setPosition (at);
                same = s->read (part, want) == juce::jmin (want, left) && std::memcmp (part, static_cast<const char*> (whole.getData()) + at, (size_t) juce::jmin (want, left)) == 0;
            }
            check (same, "a sound read in pieces is the sound read whole");
        }
    }

    std::cout << "MIDI" << std::endl;
    auto now = [&] (int m) { player.send.store (m); while (player.send.load() != 0) Sleep (1); Sleep (6); };       // straight through, the window not answering
    auto cc = [] (int n, int v) { return 0xb0 << 16 | n << 8 | v; };
    auto learn = [&] (int action, int n) { p.startLearn (action); now (cc (n, 127)); return p.bindingText (action) == "CC " + juce::String (n) && p.learningAction() < 0; };
    int learned = 0;
    for (int a = 0; a < P::numMidiActions; ++a) learned += learn (a, 20) ? 1 : 0;
    check (learned == P::numMidiActions, "every action can be learned", juce::String (learned) + " of " + juce::String ((int) P::numMidiActions));
    p.clearBinding (P::numMidiActions - 1);
    check (learn (P::actLoop, 100) && learn (P::actTransition1, 101) && learn (P::actLoopLevel, 102) && learn (8, 103) && learn (36, 104) && learn (P::actClick, 105), "and keeps its own control");
    p.selectLoop (10); pump (1500);
    say ("a pedal starts the loop while the window is busy", wait (player, P::loopStrip, true, [&] { player.send.store (cc (100, 127)); }, true, 1500), 30);
    Sleep (200);
    say ("and stops it, though it never sends a zero", wait (player, P::loopStrip, false, [&] { player.send.store (cc (100, 127)); }, true, 1500), 40);
    const int first = p.transitionOrder()[0];
    now (cc (101, 127));
    check (p.transitionProgress (first) != ntx::OneShots::idle, "Transition 1 is the first on the page");
    Sleep (200); now (cc (103, 127)); Sleep (250);
    check (p.transitionProgress (first) == ntx::OneShots::idle, "Stop all stops it");
    now (cc (102, 64)); now (cc (104, 32));
    check (std::abs (p.getStripGain (P::loopStrip) - 64.0f / 127.0f) < 0.01f && std::abs (p.getStripGain (P::fx) - 32.0f / 127.0f) < 0.01f, "knobs move the mixer's own faders");
    const bool click = p.getClickOn(); now (cc (105, 127)); const bool clicked = p.getClickOn() != click; Sleep (200); now (cc (105, 127));
    check (clicked && p.getClickOn() == click, "the click goes on and off");
    quiet();

    std::cout << "Under pressure" << std::endl;
    if (p.getPresets().size() > 2)
    {
        for (int i = 0; i < 40; ++i) { p.selectPad (i % 3); pump (7); p.keyCommand (i % 12); pump (5); if (i % 5 == 4) p.stopPad(); }
        p.selectPad (1); p.stopPad(); p.triggerAux (1, 0); p.stopAux (1); pump (9000);
        check (p.strips[P::pads].level.load() < 0.0005f && p.getCurrentPadIndex() < 0, "a pad stopped while it was loading stays stopped");
        check (p.strips[P::textures].level.load() < 0.0005f, "so does a texture");
        p.selectPad (0);
    }
    for (auto& s : { P::loopStrip, P::fx, P::pads, P::textures, P::click }) p.setStripGain (s, 1.0f);
    p.masterGain.store (1.25f);
    p.playLoop(); for (int i = 0; i < 9; ++i) p.triggerAux (0, i * 2);
    player.peak.store (0.0f); pump (4000);
    check (player.peak.load() > 0.5f && player.peak.load() <= 1.0f, "everything at once and up full stays below clipping", "peak " + juce::String (player.peak.load(), 3));
    player.late.store (0); player.longest.store (0.0);
    for (int i = 0; i < 60; ++i) { p.selectLoop (i % p.getLoops().size()); p.triggerAux (0, i % 20); if (i % 3 == 0) p.keyCommand (i % 12); pump (50); }
    check (player.late.load() == 0, "no block is late while loading all the time", juce::String (player.late.load()) + " late, longest " + juce::String (player.longest.load(), 2) + " of 2.67 ms");
    p.masterGain.store (1.0f);
    quiet();
    player.stopThread (2000);
    for (int i = 0; i < p.getPresets().size(); ++i)
        std::cout << "        pad " << p.getPresets()[i].name << std::endl;
}
static double threadSeconds()
{
    FILETIME a, b, k, u; GetThreadTimes (GetCurrentThread(), &a, &b, &k, &u);
    auto s = [] (FILETIME f) { return (double) (((juce::uint64) f.dwHighDateTime << 32) | f.dwLowDateTime) * 1.0e-7; };
    return s (k) + s (u);
}
// What the graphics card really shows, even behind other windows.
static void screen (juce::Component& c, const juce::String& name)
{
    auto wnd = (HWND) c.getPeer()->getNativeHandle();
    RECT r; GetClientRect (wnd, &r);
    const int w = r.right, h = r.bottom;
    BITMAPINFO info {}; info.bmiHeader = { sizeof (BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    void* bits = nullptr;
    HDC dc = GetDC (nullptr), mem = CreateCompatibleDC (dc);
    HBITMAP bmp = CreateDIBSection (dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    auto old = SelectObject (mem, bmp);
    PrintWindow (wnd, mem, 1 | 2);                  // the client area, as composed
    juce::Image img (juce::Image::RGB, w, h, true, juce::SoftwareImageType());
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) img.setPixelAt (x, y, juce::Colour (static_cast<juce::uint32*> (bits)[y * w + x] | 0xff000000));
    SelectObject (mem, old); DeleteObject (bmp); DeleteDC (mem); ReleaseDC (nullptr, dc);
    auto f = out.getChildFile (name + ".png"); f.deleteFile(); juce::FileOutputStream s (f);
    juce::PNGImageFormat().writeImageToStream (img, s);
}
static void loadTest (P& p, NebulaTideXEditor& e)
{
    juce::DocumentWindow w ("Nebula Tide X drawing test", juce::Colours::black, 0);
    w.setUsingNativeTitleBar (true);
    w.setContentNonOwned (&e, true);
    w.centreWithSize (w.getWidth(), w.getHeight());
    w.setVisible (true);
    w.toFront (true);
    pump (800);
    const bool wasCalm = ntxui::style().calm;
    for (auto [width, height] : { std::pair<int, int> { 1280, 760 }, { 1920, 1080 } })
        for (bool calm : { false, true })
        {
            ntxui::style().calm = calm;
            w.setContentComponentSize (width, height);
            p.launchOn.store (0);
            p.prepareToPlay (48000.0, 128); p.selectLoop (10); p.selectPad (2); pump (1500); p.playLoop();
            Player player (p);
            player.startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (9));
            for (int page : { 0, 1, 4, 5 })
            {
                e.showPage (page);
                for (int i : { 0, 3, 7 }) p.triggerAux (0, i);
                pump (600);
                player.longest = 0; player.total = 0; player.blocks = 0; player.late = 0;
                const double cpu = threadSeconds(), from = juce::Time::getMillisecondCounterHiRes();
                juce::int64 turns = 0; double stuck = 0, last = from;
                MSG m;
                while (juce::Time::getMillisecondCounterHiRes() - from < 3000)
                {
                    while (PeekMessage (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessage (&m); }
                    const double now = juce::Time::getMillisecondCounterHiRes(); stuck = juce::jmax (stuck, now - last); last = now; ++turns;
                    MsgWaitForMultipleObjects (0, nullptr, FALSE, 4, QS_ALLINPUT); last = juce::Time::getMillisecondCounterHiRes();
                }
                std::cout << "  " << width << "x" << height << (calm ? " reduced" : " glass  ") << "  page " << page + 1
                          << "   drawing " << juce::String ((threadSeconds() - cpu) / 3.0 * 100.0, 1) << "% of one core, longest step " << juce::String (stuck, 1) << " ms"
                          << "   sound: average " << juce::String (player.total.load() / juce::jmax (1, player.blocks.load()), 3) << " ms, worst " << juce::String (player.longest.load(), 2)
                          << " of 2.67 ms, late " << player.late.load() << " of " << player.blocks.load() << std::endl;
                screen (w, "screen-" + juce::String (width) + (calm ? "-reduced-" : "-glass-") + juce::String (page + 1));
            }
            player.stopThread (1000);
            p.stopAll(); render (p, 1.0);
        }
    ntxui::style().calm = wasCalm;
    w.clearContentComponent();
}
static float level (const juce::AudioBuffer<float>& b, int ch) { return b.getRMSLevel (ch, 0, b.getNumSamples()); }

static void lookTest (P& p, NebulaTideXEditor& ed)
{
    auto* e = &ed;
    auto byTip = [&] (const juce::String& t) { return find<juce::Button> (*e, [&] (juce::Button& b) { return b.getTooltip() == t; }); };
        // the look: a menu on the glass, then Stage and Reduce effects, chosen from that menu
        {
            const auto file = ntxui::style().file;
            const bool hadLook = file.existsAsFile(); const auto look = file.loadFileAsString();
            p.selectLoop (10); pump (900); p.playLoop(); p.triggerAux (0, 0); p.triggerAux (0, 4); pump (400); render (p, 1.1);
            // JUCE closes a menu within 50 ms when another app is in front, and this one always runs behind. So: look at once.
            auto openMenu = [&]() -> juce::Component*
            {
                byTip ("Window size, look, pad studio, sleep mode, about")->triggerClick();
                for (int i = 0; i < 200; ++i) { pump (1); if (auto* m = juce::Component::getCurrentlyModalComponent()) return m; }
                return nullptr;
            };
            auto choose = [&] (int id) { auto* m = openMenu(); if (m != nullptr) m->exitModalState (id); pump (400); return m != nullptr; };
            const bool wasStage = ntxui::style().stage, wasCalm = ntxui::style().calm;
            if (auto* m = openMenu())
            {
                m->setTransform ({}); m->setAlpha (1.0f);
                auto f = out.getChildFile ("menu.png"); f.deleteFile(); juce::FileOutputStream s (f);
                juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), s);
                check (e->getLocalBounds().contains (m->getBounds()), "the menu opens inside the window", m->getBounds().toString());
            }
            else check (false, "the menu opens");
            pump (300);
            juce::PopupMenu::dismissAllActiveMenus(); pump (400);
            check (choose (5) && ntxui::style().stage != wasStage, "Stage look is chosen from the menu"); shot (*e, "look-stage");
            check (choose (6) && ntxui::style().calm != wasCalm, "and Reduce effects"); shot (*e, "look-reduced");
            byTip ("Settings")->triggerClick(); pump (300); shot (*e, "look-reduced-settings");
            e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (150);
            ntxui::Style again; again.load (file);
            check (again.stage != wasStage && again.calm != wasCalm, "both are remembered");
            choose (5); choose (6);
            check (ntxui::style().stage == wasStage && ntxui::style().calm == wasCalm, "and turn off again");
            if (hadLook) file.replaceWithText (look); else file.deleteFile();
            p.stopAll(); render (p, 1.0);
        }

}

#include "midi.h"
#include "asiolost.h"
#include "shots.h"
#include "lock.h"
#include "names.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    out = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    out.createDirectory();

    if (argc > 2 && juce::String (argv[2]) == "--load")
    {
        const auto sets = P::setlistFile();
        const bool hadSets = sets.existsAsFile();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        auto own = unlocked();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        own->setRateAndBufferSizeDetails (48000.0, block); own->prepareToPlay (48000.0, block); pump (1500);
        std::unique_ptr<juce::AudioProcessorEditor> ed (own->createEditor());
        auto& e = *dynamic_cast<NebulaTideXEditor*> (ed.get());
        e.setSize (1280, 760);
        pump (3000);
        loadTest (*own, e);
        ed.reset(); own->editorBeingDeleted (nullptr); own.reset();
        if (! hadSets) sets.deleteFile();
        std::cout << (failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
        return failures;
    }

    // Opens each ASIO driver for real, ASIO4ALL first, and sends it silence.
    if (argc > 2 && juce::String (argv[2]) == "--asio")
    {
        const bool hadSets = P::setlistFile().existsAsFile();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        auto own = unlocked();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        {
            juce::AudioDeviceManager dm;
            juce::AudioProcessorPlayer play;
            play.setProcessor (own.get());
            dm.initialiseWithDefaultDevices (0, 2);
            dm.addAudioCallback (&play);
            ntxui::LookAndFeel lnf;
            ntxui::AudioPage page (*own, dm, [] {});
            page.setLookAndFeel (&lnf);
            page.setSize (600, 400);
            auto describe = [&dm]
            {
                auto* d = dm.getCurrentAudioDevice();
                return d == nullptr ? juce::String ("nothing open")
                                    : d->getTypeName() + " / " + d->getName() + ", " + juce::String (d->getCurrentSampleRate(), 0) + " Hz, " + juce::String (d->getCurrentBufferSizeSamples())
                                        + " samples, out latency " + juce::String (d->getOutputLatencyInSamples()) + ", outputs " + juce::String (d->getOutputChannelNames().size())
                                        + ", " + (d->isPlaying() ? "running" : "not running") + ", " + (d->hasControlPanel() ? "has a panel" : "no panel");
            };
            std::cout << "First: " << describe() << std::endl;
            shot (page, "audio-windows");
            juce::String said = page.chooseType ("ASIO"); pump (1500);
            std::cout << "ASIO: " << describe() << "\n  " << said << std::endl;
            juce::StringArray names;
            if (auto* t = dm.getCurrentDeviceTypeObject()) names = t->getDeviceNames (false);
            int at = 0;
            while (at < names.size() && ! names[at].containsIgnoreCase ("ASIO4ALL")) ++at;
            check (at < names.size(), "ASIO4ALL is in the list", names.joinIntoString (", "));
            if (at < names.size())
            {
                said = page.chooseDevice (names[at]); pump (2500);
                std::cout << "  " << describe() << "\n  " << said << std::endl;
                auto* d = dm.getCurrentAudioDevice();
                check (d != nullptr && d->getName().containsIgnoreCase ("ASIO4ALL") && d->isPlaying(), "ASIO4ALL opens and runs", said);
                const auto before = own->blocksDone();
                pump (1000);
                check (own->blocksDone() > before + 20, "and asks the app for sound", juce::String (own->blocksDone() - before) + " blocks in a second");
                shot (page, "audio-asio4all");

                // the same page where people see it, then a transition dragged to a new place
                std::unique_ptr<juce::AudioProcessorEditor> ed (own->createEditor());
                auto& e = *dynamic_cast<NebulaTideXEditor*> (ed.get());
                e.setSize (1100, 680);
                pump (2500);
                if (auto* b = find<juce::Button> (e, [] (juce::Button& x) { return x.getTooltip() == "Settings"; })) { b->triggerClick(); pump (400); }
                if (auto* s = find<SettingsPanel> (e, [] (SettingsPanel&) { return true; }))
                {
                    s->standaloneDevices = true;
                    s->setDevicePage (std::make_unique<ntxui::AudioPage> (*own, dm, [] {}));
                    s->setPage (SettingsPanel::pageSystem);
                    shot (e, "settings-audio");
                }
                e.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (200);
                press (e, "Arrange");
                if (auto* tiles = find<ntxui::Tiles> (e, [] (ntxui::Tiles&) { return true; }))
                {
                    const auto first = own->transitionOrder();
                    auto event = [&] (int x, int y)
                    {
                        const juce::Point<float> at ((float) x, (float) y), from (60.0f, 50.0f);
                        const auto now = juce::Time::getCurrentTime();
                        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, tiles, tiles, now, from, now, 1, true);
                    };
                    tiles->mouseDown (event (60, 50));
                    for (int i = 1; i <= 10; ++i) { tiles->mouseDrag (event (60 + 64 * i, 50 + 10 * i)); pump (20); }
                    shot (e, "arrange-drag");
                    tiles->mouseUp (event (700, 150)); pump (300);
                    shot (e, "arrange-done");
                    check (own->transitionOrder() != first, "dragging a transition moves it");
                    own->resetTransitionOrder();
                }
                ed.reset(); own->editorBeingDeleted (nullptr);
            }
            for (auto& n : names)
                if (n.containsIgnoreCase ("UMC") || n.containsIgnoreCase ("Focusrite")) { said = page.chooseDevice (n); pump (800); std::cout << n << ": " << describe() << "\n  " << said << std::endl; if (said.isNotEmpty()) shot (page, "audio-problem"); }
            said = page.chooseType ("Windows Audio"); pump (800);
            std::cout << "Back: " << describe() << "  " << said << std::endl;
            check (dm.getCurrentAudioDevice() != nullptr, "and Windows Audio opens again afterwards");
            page.setLookAndFeel (nullptr);
            dm.removeAudioCallback (&play);
            play.setProcessor (nullptr);
        }
        own.reset();
        if (! hadSets) P::setlistFile().deleteFile();
        std::cout << (failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
        return failures;
    }

    if (argc > 2 && juce::String (argv[2]) == "--start")
    {
        const bool hadSets = P::setlistFile().existsAsFile();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        auto own = unlocked();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        own->setRateAndBufferSizeDetails (48000.0, 128); own->prepareToPlay (48000.0, 128); pump (6000);
        startTest (*own);
        own.reset();
        if (! hadSets) P::setlistFile().deleteFile();
        std::cout << (failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
        return failures;
    }

    if (argc > 2 && juce::String (argv[2]) == "--wave") return waveTest();
    if (argc > 2 && juce::String (argv[2]) == "--midi") return midiTest();
    if (argc > 2 && juce::String (argv[2]) == "--asio-lost") return asioLostTest();
    if (argc > 2 && juce::String (argv[2]) == "--shots") return shots();
    if (argc > 2 && juce::String (argv[2]) == "--lock") return lockTest();
    if (argc > 2 && juce::String (argv[2]) == "--names") return namesTest();

    std::cout << "Audio drivers" << std::endl;
    {
        juce::AudioDeviceManager dm;
        bool asio = false;
        for (auto* t : dm.getAvailableDeviceTypes())
        {
            t->scanForDevices();
            std::cout << "        " << t->getTypeName() << ": " << t->getDeviceNames (false).joinIntoString (", ") << std::endl;
            asio = asio || t->getTypeName() == "ASIO";
        }
        check (asio, "ASIO is one of the driver types");
    }

    const auto setFile = P::setlistFile();
    std::cout << "Setlists: " << setFile.getFullPathName() << std::endl;
    const bool had = setFile.existsAsFile();
    const auto keep = had ? setFile.loadFileAsString() : juce::String();

    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
    auto proc = unlocked();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    auto& p = *proc;
    p.setRateAndBufferSizeDetails (48000.0, block);
    p.prepareToPlay (48000.0, block);
    pump (1500);

    std::cout << "Tempo" << std::endl;
    {
        int wrong = 0;
        p.setTempoLock (false);
        for (int i = 0; i < p.getLoops().size(); ++i) { p.selectLoop (i); if (std::abs (p.getTempo() - p.getLoops()[i].bpm) > 0.001 || ! p.isOwnTempo()) ++wrong; }
        check (wrong == 0, "unlocked, every loop has its own tempo", juce::String (wrong) + " wrong of " + juce::String (p.getLoops().size()));
        p.setTempoLock (true); p.setTempo (100.0); wrong = 0;
        for (int i = 0; i < p.getLoops().size(); ++i) { p.selectLoop (i); if (std::abs (p.getTempo() - 100.0) > 0.001) ++wrong; }
        check (wrong == 0, "locked, they all follow one tempo");
        p.setTempoLock (false);
        check (p.isOwnTempo(), "unlocking goes back to the loop's own");
        p.setTempo (90.0);
        const bool changed = std::abs (p.getTempo() - 90.0) < 0.001 && ! p.isOwnTempo();
        p.selectLoop (3);
        check (changed && p.isOwnTempo(), "a changed tempo belongs to that loop only");

        p.selectLoop (9);
        pump (2500);
        p.playLoop(); pump (200);
        const auto& l = p.getLoops().getReference (9);
        const double len = l.lengthBeats() * 60.0 / l.bpm;
        // at the file's own rate, where a loop is a whole number of samples
        p.prepareToPlay (44100.0, block); pump (2500); p.playLoop(); pump (200);
        const auto a = render (p, (len * 2.0 + 0.5) * 44100.0 / 48000.0);
        const int n = juce::roundToInt (len * 44100.0);
        double xy = 0, xx = 0, yy = 0; int quiet = 0, longest = 0;
        const int from = 4800;
        for (int i = from; i + n < a.getNumSamples(); ++i)
        { const double x = a.getSample (0, i), y = a.getSample (0, i + n); xy += x * y; xx += x * x; yy += y * y; }
        for (int i = from; i < a.getNumSamples(); ++i) { quiet = std::abs (a.getSample (0, i)) < 1.0e-5f ? quiet + 1 : 0; longest = juce::jmax (longest, quiet); }
        check (xx > 0 && xy / std::sqrt (xx * yy) > 0.99, "through the whole app, the second time round is the first again",
               l.name + ", likeness " + juce::String (xx > 0 ? xy / std::sqrt (xx * yy) : 0.0, 5) + ", longest silence " + juce::String (longest / 44.1, 2) + " ms");
        p.stopAll(); render (p, 1.0); p.prepareToPlay (48000.0, block); pump (2500); p.playLoop(); render (p, 0.2);
        const int before = p.getPlayingLoop();
        p.selectLoop (12); pump (2500); p.playLoop(); pump (100);
        check (before == 9 && p.getPlayingLoop() == 9 && p.getQueuedLoop() == 12, "another loop waits for the bar");
        render (p, 2.5); pump (100);
        check (p.getPlayingLoop() == 12 && std::abs (p.getTempo() - p.getLoops()[12].bpm) < 0.001, "then plays, at its own tempo");
        p.stopAll(); render (p, 1.5); pump (100);
        check (! p.isLoopPlaying(), "Stop all stops the loop");
    }

    std::cout << "Transitions" << std::endl;
    {
        p.launchOn.store (0);
        p.triggerAux (0, 0); p.triggerAux (0, 4); pump (1500); render (p, 0.3); pump (50);
        check (p.transitionProgress (0) > 0 && p.transitionProgress (4) > 0, "two ring at once");
        p.stopAll(); render (p, 1.0);
        check (p.transitionProgress (0) == ntx::OneShots::idle && p.transitionProgress (4) == ntx::OneShots::idle, "Stop all stops them");
        p.launchOn.store (2);
        p.playLoop(); render (p, 0.25);
        p.triggerAux (0, 6); pump (800); render (p, 0.02);
        const bool waited = p.transitionProgress (6) == ntx::OneShots::waiting;
        render (p, 3.0);
        check (waited && p.transitionProgress (6) != ntx::OneShots::waiting, "set to Bar, one waits and then starts");
        p.launchOn.store (0); p.stopAll(); render (p, 3.0);

        const auto was = p.transitionOrder();
        p.moveTransition (was[5], was[0], false);
        const auto moved = p.transitionOrder();
        check (moved[0] == was[5] && moved[1] == was[0] && moved.size() == was.size(), "a transition moved to the front is first");
        p.moveTransition (was[0], was[3], true);
        const auto later = p.transitionOrder();
        check (later.indexOf (was[0]) == later.indexOf (was[3]) + 1, "and one moved later lands after");
        juce::MemoryBlock state; p.getStateInformation (state);
        P q; q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.transitionOrder() == later, "the order is there after reopening");
        p.resetTransitionOrder();
        check (p.transitionOrder() == was, "and can be put back");
    }

    std::cout << "Outputs" << std::endl;
    {
        juce::AudioProcessor::BusesLayout wide = p.getBusesLayout();
        wide.outputBuses.getReference (0) = juce::AudioChannelSet::discreteChannels (10);
        for (int i = 1; i < wide.outputBuses.size(); ++i) wide.outputBuses.getReference (i) = juce::AudioChannelSet::disabled();
        const auto normal = p.getBusesLayout();
        check (p.setBusesLayout (wide), "the app opens a ten-output interface");
        p.prepareToPlay (48000.0, block);
        check (p.isOutputAvailable (4), "outputs 9-10 can be chosen");
        p.strips[P::fx].output.store (1);
        p.triggerAux (0, 0); pump (600); p.triggerAux (0, 0); pump (600);
        const auto b = render (p, 1.0, 10);
        check (level (b, 2) > 1.0e-4f && level (b, 0) < 1.0e-5f, "transitions sent to 3-4 come out there and nowhere else",
               "1-2: " + juce::String (level (b, 0), 6) + "  3-4: " + juce::String (level (b, 2), 6));
        p.strips[P::fx].output.store (0);
        p.stopAll(); render (p, 1.0, 10);
        p.setBusesLayout (normal);
        p.prepareToPlay (48000.0, block);
    }

    std::cout << "Setlist" << std::endl;
    const bool sounds = p.getPresets().size() > 1;
    {
        p.addSet ("UI test"); 
        const int set = p.getCurrentSet();
        xset::Song a; a.title = "Way Maker"; a.loop = p.getLoops()[40].name; a.texture = p.getAuxSounds (1).isEmpty() ? juce::String() : p.getAuxSounds (1)[0].name;
        xset::Song b; b.title = "Goodness of God"; b.loop = p.getLoops()[60].name; b.bpm = 70.0; b.tempoLock = true;
        xset::Song c; c.title = "Oceans"; 
        if (sounds) { a.pad = p.getPresets()[0].name; a.key = 4; b.pad = p.getPresets()[1].name; b.key = 9; c.pad = p.getPresets()[2].name; c.key = 2; }
        p.addSong (a); p.addSong (b); p.addSong (c);
        p.playSong (0); pump (3000); render (p, 0.5);
        check (p.getPlayingLoop() == 40 && p.isOwnTempo() && (! sounds || (p.getCurrentPadIndex() == 0 && p.getCurrentKey() == 4)), "a song brings back pad, key and loop");
        check (a.texture.isEmpty() || p.isAuxPlaying (1), "and its texture");
        p.stepSong (1); pump (2500); render (p, 8.0); pump (100);
        check (p.getPlayingLoop() == 60 && p.getTempoLock() && std::abs (p.getTempo() - 70.0) < 0.01, "the next one has its own locked tempo",
               juce::String (p.getPlayingLoop()) + " at " + juce::String (p.getTempo()));
        check (! p.isAuxPlaying (1), "and stops a texture it does not use");
        if (p.onSetlistStep) p.onSetlistStep (-1);
        pump (200);
        check (p.getCurrentSong() == 0 && ! p.getTempoLock(), "a footswitch goes back");
        juce::MemoryBlock state; p.getStateInformation (state);
        P q; q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getCurrentSet() == set && q.getSets()[set].songs.size() == 3, "it is there after reopening");
        p.moveSong (0, 2);
        check (p.getSets()[set].songs[2].title == "Way Maker" && p.getCurrentSong() == 2, "moving a song keeps the current one current");
        p.moveSong (2, 0);
    }

    std::cout << "Window" << std::endl;
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<NebulaTideXEditor*> (ed.get());
        check (e->getWidth() == 1100 && e->getHeight() == 680, "the window starts at a size that fits a laptop", juce::String (e->getWidth()) + " x " + juce::String (e->getHeight()));
        e->setSize (900, 560);
        check (p.windowW.load() == 900 && p.windowH.load() == 560, "and its size is remembered");
        e->setSize (1280, 760);
        e->setVisible (true);
        pump (4000);
        auto* nav = find<ntxui::Chips> (*e, [] (ntxui::Chips& c) { return c.getChips().size() == 6 && c.getChips()[0].text == "Transitions"; });
        check (nav != nullptr && nav->selected == 0, "Transitions is the first page");
        p.stopAll();

        for (auto [w, h, tag] : { std::tuple<int, int, const char*> { 1280, 760, "wide" }, { 844, 390, "phone" }, { 640, 340, "least" }, { 1920, 1080, "full" } })
        {
            e->setSize (w, h);
            p.chooseSet (p.getSets().size() - 1);
            if (sounds) p.selectPad (3);
            p.selectLoop (10); pump (900); p.playLoop(); render (p, 1.4);
            p.triggerAux (0, 0); p.triggerAux (0, 4); p.triggerAux (0, 8); pump (200);
            if (p.getAuxSounds (1).size() > 3) p.triggerAux (1, 3);
            pump (500); render (p, 1.1);
            p.selectLoop (15); pump (900);
            for (int i = 0; i < 6; ++i)
            {
                e->showPage (i);
                if (i == 4) { p.playSong (0); pump (200); render (p, 0.6); }
                shot (*e, juce::String (tag) + "-" + juce::String (i + 1));
            }
            e->showPage (4);
            press (*e, "Add what is playing"); shot (*e, juce::String (tag) + "-song");
            e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (150);
            check (find<ntxui::Sheet> (*e, [] (ntxui::Sheet&) { return true; }) == nullptr && p.getCurrentPadIndex() >= (sounds ? 0 : -1), "Esc closes the sheet and leaves the music alone");
            p.stopAll(); render (p, 1.0);
        }

        e->setSize (1280, 760);
        press (*e, "New set"); shot (*e, "sheet-name");
        e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (150);

        auto byTip = [&] (const juce::String& t) { return find<juce::Button> (*e, [&] (juce::Button& b) { return b.getTooltip() == t; }); };
        byTip ("Settings")->triggerClick(); pump (400);
        auto* s = find<SettingsPanel> (*e, [] (SettingsPanel&) { return true; });
        check (s != nullptr, "Settings opens");
        if (s != nullptr) for (int i = 0; i < SettingsPanel::numPages; ++i) { s->setPage (i); shot (*e, "settings-" + juce::String (i + 1)); }
        s->aboutBtn.triggerClick(); pump (150); shot (*e, "about");
        e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (150);
        static_cast<ntxui::Host*> (e)->openStudio(); pump (300); shot (*e, "studio");
        e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (150);
        byTip ("On-screen keyboard")->triggerClick(); e->showPage (0); shot (*e, "keyboard");
        byTip ("On-screen keyboard")->triggerClick(); pump (100);
        static_cast<ntxui::Host*> (e)->say ("Added Summer Rain.", false); shot (*e, "message");
        lookTest (p, *e);
        e->showPage (1);
        if (auto* v = find<juce::Viewport> (*e, [] (juce::Viewport& x) { return x.getViewedComponent() != nullptr && x.getViewedComponent()->getHeight() > x.getHeight(); }))
        { v->setViewPosition (0, 210); pump (200); shot (*e, "scrolled"); v->setViewPosition (0, 0); pump (200); }
        else check (false, "the loops scroll");
        e->showPage (0);

        {
            SleepView night (p);
            night.setLookAndFeel (&e->getLookAndFeel());
            night.setSize (1280, 760); night.enter(); night.resized(); p.setSleepTimer (30); pump (300);
            shot (night, "sleep");
            p.setSleepTimer (0); night.leave(); night.setLookAndFeel (nullptr);
        }

        // the transport
        p.setTempoLock (false);
        press (*e, "Tempo lock"); check (p.getTempoLock(), "Tempo lock turns on from the transport");
        press (*e, "Tempo lock"); check (! p.getTempoLock(), "and off");
        press (*e, "Click");      check (p.getClickOn(), "Click turns on"); press (*e, "Click");
        press (*e, "Stop all");
        e->keyPressed (juce::KeyPress ('1', juce::ModifierKeys(), '1')); pump (500); render (p, 0.1);
        int ringing = 0; for (int i = 0; i < p.getAuxSounds (0).size(); ++i) ringing += p.transitionProgress (i) >= 0 ? 1 : 0;
        check (ringing == 1, "key 1 fires the first transition");
        e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        if (sounds) { e->keyPressed (juce::KeyPress ('d', juce::ModifierKeys(), 'd')); pump (200); check (p.getCurrentPadIndex() >= 0 && p.getCurrentKey() == 4, "key D plays the pad in E"); p.stopAll(); }
        e->showPage (1); pump (100);
        click (*e, 120, 200); pump (1500); render (p, 0.2);
        check (p.isLoopPlaying(), "tapping a loop plays it"); click (*e, 120, 200); render (p, 0.5); pump (50);
        check (! p.isLoopPlaying(), "tapping it again stops it");
        ed.reset();
        p.editorBeingDeleted (nullptr);
    }
    proc.reset();
    if (had) setFile.replaceWithText (keep); else setFile.deleteFile();
    std::cout << (failures == 0 ? "\nALL PASSED" : "\n" + std::to_string (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
