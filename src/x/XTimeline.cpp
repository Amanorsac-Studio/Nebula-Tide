#include "XTimeline.h"

using P = NebulaTideXProcessor;
using namespace xnotes;

namespace xline
{
juce::File audioFolderForTests;

juce::File audioFolder()
{
    return audioFolderForTests != juce::File() ? audioFolderForTests : P::userContentDir().getSiblingFile ("X Audio");
}

static juce::String fileName (const juce::String& s)
{
    return juce::File::createLegalFileName (s.trim().replaceCharacters ("/\\:", "---")).substring (0, 80).trim();
}

static double secondsOf (const P& p, Kind k, int index)
{
    const auto* t = k == loop ? p.loopThumb (index) : p.auxThumb (k == texture ? 1 : 0, index);
    return t != nullptr ? t->seconds : 0.0;
}

static juce::String title (P& p, Kind k, int index)
{
    const auto n = p.soundName (k, index).trim();
    return k == pad ? P::cleanPresetName (n) : n.substring (0, 1).toUpperCase() + n.substring (1);
}

//==============================================================================
static void addPad (P& p, Clip& c, int index, int key, double at, double length, bool choose, juce::String* lost = nullptr)
{
    if (choose)                                             // which pad, then the key it plays in
        if (const int n = p.keepNote (pad, index, lost); n >= 0) c.notes.push_back ({ n, at, juce::jmin (0.25, length) });
    c.notes.push_back ({ noteFor (Kind::key, key), at, length });
}

Clip clipOf (P& p, Kind k, int index, juce::String* lost)
{
    Clip c;
    c.name = title (p, k, index);
    c.bpm = p.getTempo();
    c.beats = p.dragBars * 4.0;
    if (k == loop)
    {
        const auto& l = p.getLoops().getReference (index);
        c.bpm = p.tempoForLoop (index);
        c.num = l.beatsPerBar; c.den = l.beatUnit;
        c.beats = l.lengthBeats();
    }
    if (k == pad) { addPad (p, c, index, p.getCurrentKey(), 0.0, c.beats, true, lost); return c; }
    if (k == transition && ! p.isTransitionLooped (p.soundName (k, index)))
        if (const double s = secondsOf (p, k, index); s > 0.0) c.beats = juce::jmax (0.25, std::ceil (s * c.bpm / 60.0 * 4.0) / 4.0);
    if (const int n = p.keepNote (k, index, lost); n >= 0) c.notes.push_back ({ n, 0.0, c.beats });
    return c;
}

Clip clipOfNow (P& p)
{
    Clip c;
    c.name = "Nebula Tide X";
    c.bpm = p.getTempo();
    c.beats = p.dragBars * 4.0;
    const int l = p.getPlayingLoop();
    if (l >= 0)
    {
        const auto& info = p.getLoops().getReference (l);
        c.num = info.beatsPerBar; c.den = info.beatUnit;
        // whole times round, whatever was chosen
        c.beats = info.lengthBeats() * juce::jmax (1.0, std::ceil (p.dragBars / (double) juce::jmax (1, info.bars)));
        c.notes.push_back ({ p.keepNote (loop, l), 0.0, c.beats });
    }
    if (const int i = p.getCurrentPadIndex(); i >= 0) addPad (p, c, i, p.getCurrentKey(), 0.0, c.beats, true);
    if (p.isAuxPlaying (1)) c.notes.push_back ({ p.keepNote (texture, p.getAuxIndex (1)), 0.0, c.beats });
    return c;
}

Clip clipOfPlayed (P& p, int kinds)
{
    const auto all = p.getPlayed();                         // a copy: giving out notes may change things
    const double end = p.playedUntil();
    Clip c;
    c.name = "Nebula Tide X";
    c.beats = 0.0;
    if (all.empty()) return c;

    // The tempo of the first loop, or of the DAW, and one bar of it.
    double bar = 4.0;
    const P::Played* first = nullptr;
    for (auto& e : all) if (first == nullptr && e.kind == loop && e.on) first = &e;
    c.bpm = first != nullptr ? first->bpm : all.front().bpm;
    if (first != nullptr)
        if (const int i = p.findSound (loop, first->name); i >= 0)
        {
            const auto& l = p.getLoops().getReference (i);
            bar = l.beatsInBar(); c.num = l.beatsPerBar; c.den = l.beatUnit;
        }

    // Where the DAW was, if it was running all the way through without jumping back.
    bool hosted = true;
    for (size_t i = 0; i < all.size(); ++i) hosted = hosted && all[i].beat > -1.0e8 && (i == 0 || all[i].beat >= all[i - 1].beat - 1.0e-6);
    const double perSecond = c.bpm / 60.0;
    double zero = all.front().at;
    if (first != nullptr)                                   // bars are counted from the loop
    {
        const double before = (first->at - zero) * perSecond;
        zero -= (std::ceil (before / bar - 1.0e-6) * bar - before) / perSecond;
    }
    const double hostZero = hosted ? std::floor (all.front().beat / bar + 1.0e-6) * bar : 0.0;
    auto when = [&] (const P::Played& e) { return juce::jmax (0.0, hosted ? e.beat - hostZero : (e.at - zero) * perSecond); };
    const double last = hosted ? when (all.back()) + (end - all.back().at) * perSecond : (end - zero) * perSecond;

    auto wanted = [kinds] (Kind k) { return (kinds & just (k)) != 0; };
    const P::Played *padOn = nullptr, *loopOn = nullptr, *texOn = nullptr;
    std::map<juce::String, const P::Played*> fxOn;
    juce::String chosen;                                    // the pad the keys play by now
    auto finish = [&] (const P::Played*& e, double to)
    {
        if (e == nullptr) return;
        const double at = when (*e), length = juce::jmax (0.02, to - at);
        const int index = p.findSound (e->kind, e->name);
        if (index >= 0 && wanted (e->kind))
        {
            if (e->kind == pad) { addPad (p, c, index, e->key, at, length, e->name != chosen); chosen = e->name; }
            else if (const int n = p.keepNote (e->kind, index); n >= 0) c.notes.push_back ({ n, at, length });
        }
        e = nullptr;
    };
    for (auto& e : all)
    {
        const double t = when (e);
        if (e.kind == transition)
        {
            auto& on = fxOn[e.name];
            if (on != nullptr && ! e.on && ! p.isTransitionLooped (e.name))
            {
                // stopped by hand before its end: say so, unless that would stop others too
                const double whole = secondsOf (p, transition, p.findSound (transition, e.name));
                int others = 0;
                for (auto& [name, x] : fxOn) others += x != nullptr && name != e.name ? 1 : 0;
                if (wanted (transition) && others == 0 && whole > 0.0 && e.at - on->at < whole - 0.25)
                    c.notes.push_back ({ noteFor (stopTransitions, 0), t, 0.1 });
            }
            finish (on, t);
            if (e.on) on = &e;
            continue;
        }
        auto& on = e.kind == pad ? padOn : e.kind == loop ? loopOn : texOn;
        finish (on, t);
        if (e.on) on = &e;
    }
    double tail = last;
    for (auto& [name, on] : fxOn)
        if (on != nullptr) tail = juce::jmax (tail, when (*on) + 0.25);
    for (auto* on : { &padOn, &loopOn, &texOn }) finish (*on, tail);
    for (auto& [name, on] : fxOn) finish (on, tail);
    for (auto& n : c.notes) c.beats = juce::jmax (c.beats, n.at + n.length);
    c.beats = std::ceil (c.beats / bar - 1.0e-6) * bar;
    return c;
}

//==============================================================================
juce::File writeMidi (const Clip& c, const juce::File& folder)
{
    constexpr int ticks = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, c.name), 0.0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / juce::jmax (20.0, c.bpm))), 0.0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (c.num, c.den), 0.0);
    for (auto& n : c.notes)
    {
        const double a = std::round (n.at * ticks), b = juce::jmax (a + 1.0, std::round ((n.at + n.length) * ticks));
        seq.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) 100), a);
        seq.addEvent (juce::MidiMessage::noteOff (1, n.note), b);
    }
    // at the same tick, what ends comes before what begins, and the pad before its key
    juce::MidiMessageSequence sorted;
    std::vector<juce::MidiMessage> list;
    for (auto* e : seq) list.push_back (e->message);
    auto rank = [] (const juce::MidiMessage& m) { return m.isMetaEvent() ? 0 : m.isNoteOff() ? 1 : placeOf (m.getNoteNumber()).kind == pad ? 2 : 3; };
    std::stable_sort (list.begin(), list.end(), [&rank] (const auto& a, const auto& b)
    { return a.getTimeStamp() != b.getTimeStamp() ? a.getTimeStamp() < b.getTimeStamp() : rank (a) < rank (b); });
    for (auto& m : list) sorted.addEvent (m);
    sorted.addEvent (juce::MidiMessage::endOfTrack(), std::round (c.beats * ticks));

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ticks);
    mf.addTrack (sorted);
    folder.createDirectory();
    // Never the same file twice: a DAW may still be reading the last one.
    const auto f = folder.getNonexistentChildFile (fileName (c.name), ".mid", true);
    juce::FileOutputStream out (f);
    return out.openedOk() && mf.writeTo (out) ? f : juce::File();
}

bool writeWav (const juce::AudioBuffer<float>& b, double rate, const juce::File& f, const juce::StringPairArray& about)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    auto out = std::make_unique<juce::FileOutputStream> (f);
    if (! out->openedOk()) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (out.get(), rate, (unsigned int) b.getNumChannels(), 24, about, 0) };
    if (w == nullptr) return false;
    out.release();
    return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

// What DAWs read to fit a loop to the project, and to leave a hit alone.
static juce::StringPairArray tempoTag (bool oneShot, double beats, double bpm, int num, int den)
{
    using W = juce::WavAudioFormat;
    juce::StringPairArray a;
    a.set (oneShot ? W::acidOneShot : W::acidStretch, "1");
    if (! oneShot) a.set (W::acidizerFlag, "1");
    a.set (W::acidBeats, juce::String (juce::roundToInt (beats)));
    a.set (W::acidNumerator, juce::String (num));
    a.set (W::acidDenominator, juce::String (den));
    a.set (W::acidTempo, juce::String (bpm, 4));
    return a;
}

//==============================================================================
namespace
{
struct Transport : public juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm); i.setIsPlaying (true); i.setPpqPosition (beat); i.setTimeInSamples (sample);
        return i;
    }
    double bpm = 120.0, beat = 0.0;
    juce::int64 sample = 0;
};
}

bool render (P& r, const Clip& c, double rate, juce::AudioBuffer<float>& mix, juce::AudioBuffer<float>* parts)
{
    constexpr int block = 512;
    const double perBeat = 60.0 / c.bpm * rate;
    const auto end = (juce::int64) std::ceil (c.beats * perBeat), most = end + (juce::int64) (rate * 15.0);
    if (c.notes.empty() || end <= 0 || end > (juce::int64) (rate * 3600.0)) return false;

    struct Event { juce::int64 at; int rank, note; bool on; };
    std::vector<Event> events;
    for (auto& n : c.notes)
    {
        const auto a = (juce::int64) std::llround (n.at * perBeat);
        events.push_back ({ a, placeOf (n.note).kind == pad ? 1 : 2, n.note, true });
        events.push_back ({ juce::jmax (a + 1, (juce::int64) std::llround ((n.at + n.length) * perBeat)), 0, n.note, false });
    }
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.at != b.at ? a.at < b.at : a.rank < b.rank; });

    Transport t;
    t.bpm = c.bpm;
    r.setPlayHead (&t);
    r.setRateAndBufferSizeDetails (rate, block);
    r.setNonRealtime (true);
    r.prepareToPlay (rate, block);
    r.wantStems = true;
    const int channels = r.getTotalNumOutputChannels();
    juce::AudioBuffer<float> b (juce::jmax (2, channels), block);
    juce::MidiBuffer midi;

    auto room = [] (juce::AudioBuffer<float>& a, juce::int64 n)
    { if (a.getNumSamples() < n) a.setSize (2, (int) (n + n / 8), true, true, false); };
    mix.setSize (2, (int) (end + block)); mix.clear();
    if (parts != nullptr) for (int s = 0; s < P::numStrips; ++s) { parts[s].setSize (2, (int) (end + block)); parts[s].clear(); }

    size_t next = 0;
    juce::int64 at = 0, heard = 0;
    for (; at < most; at += block)
    {
        midi.clear();
        for (; next < events.size() && events[next].at < at + block; ++next)
        {
            const auto& e = events[next];
            midi.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, e.note), (int) (e.at - at));
        }
        t.beat = (double) at / perBeat; t.sample = at;
        b.clear();
        r.processBlock (b, midi);
        room (mix, at + block);
        for (int ch = 0; ch < 2; ++ch) mix.copyFrom (ch, (int) at, b, ch, 0, block);
        if (parts != nullptr)
            for (int s = 0; s < P::numStrips; ++s)
            {
                room (parts[s], at + block);
                for (int ch = 0; ch < 2; ++ch) parts[s].copyFrom (ch, (int) at, r.stems[s], ch, 0, block);
            }
        if (b.getMagnitude (0, block) > 1.0e-4f) heard = at + block;
        if (at + block >= end && next >= events.size() && at - heard > (juce::int64) (rate * 0.5)) break;
    }
    r.setPlayHead (nullptr);

    // To the end of the bar, and on to the end of whatever was still ringing.
    const int length = (int) juce::jmax (end, juce::jmin (heard, most));
    auto finish = [&] (juce::AudioBuffer<float>& a)
    {
        a.setSize (2, length, true, true, false);
        if (heard >= most) a.applyGainRamp (length - (int) rate, (int) rate, 1.0f, 0.0f);
        ntx::Ceiling top; top.prepare (rate);
        top.process (a.getWritePointer (0), a.getWritePointer (1), length);
    };
    finish (mix);
    if (parts != nullptr) for (int s = 0; s < P::numStrips; ++s) finish (parts[s]);
    return heard > 0;
}

//==============================================================================
// Built on the message thread, where it must also be taken apart.
static std::shared_ptr<P> copyOf (P& p)
{
    return { p.copyToRender().release(), [] (P* c) { juce::MessageManager::callAsync ([c] { delete c; }); } };
}

Job audioOfClip (P& p, Clip c, bool eachPart)
{
    auto copy = copyOf (p);
    const double rate = p.getSampleRate() > 8000.0 ? p.getSampleRate() : 48000.0;
    return [copy, c, eachPart, rate]() -> juce::StringArray
    {
        juce::AudioBuffer<float> mix, parts[P::numStrips];
        if (! render (*copy, c, rate, mix, eachPart ? parts : nullptr)) return {};
        const auto folder = audioFolder();
        folder.createDirectory();
        juce::StringArray files;
        auto add = [&] (const juce::AudioBuffer<float>& b, const juce::String& name)
        {
            const auto f = folder.getNonexistentChildFile (fileName (name), ".wav", true);
            if (writeWav (b, rate, f, {})) files.add (f.getFullPathName());
        };
        if (! eachPart) add (mix, c.name);
        else
            for (int s = 0; s < P::numStrips; ++s)
                if (parts[s].getMagnitude (0, parts[s].getNumSamples()) > 1.0e-4f) add (parts[s], c.name + " - " + P::stripName (s));
        return files;
    };
}

Job audioOf (P& p, Kind k, int index)
{
    if (k == pad || k == texture)
    {
        auto c = clipOf (p, k, index);
        c.name << (k == pad ? juce::String (" in ") + keynames::display[p.getCurrentKey()] : juce::String()) << " " << p.dragBars << " bars";
        return audioOfClip (p, c, false);
    }
    const auto name = title (p, k, index);
    const double bpm = k == loop ? p.tempoForLoop (index) : 120.0;
    auto keep = [] (const juce::AudioBuffer<float>& b, double rate, const juce::String& n, const juce::StringPairArray& about) -> juce::StringArray
    {
        // The sound itself never changes, so a file already made is used again.
        auto f = audioFolder().getChildFile (fileName (n) + ".wav");
        if (f.existsAsFile())
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatReader> r { wav.createReaderFor (f.createInputStream().release(), true) };
            if (r != nullptr && r->lengthInSamples == b.getNumSamples() && std::abs (r->sampleRate - rate) < 0.5)
            {
                juce::AudioBuffer<float> old (2, b.getNumSamples());
                r->read (&old, 0, b.getNumSamples(), 0, true, true);
                float off = 0.0f;
                for (int c = 0; c < 2; ++c) { old.addFrom (c, 0, b, c, 0, b.getNumSamples(), -1.0f); off = juce::jmax (off, old.getMagnitude (c, 0, b.getNumSamples())); }
                if (off < 1.0e-5f || off < b.getMagnitude (0, b.getNumSamples()) * 1.0e-5f) return { f.getFullPathName() };
            }
            f = audioFolder().getNonexistentChildFile (fileName (n), ".wav", true);
        }
        return writeWav (b, rate, f, about) ? juce::StringArray (f.getFullPathName()) : juce::StringArray();
    };

    // Read here, not on the other thread: the lists may change while that runs.
    if (k == transition)
    {
        std::shared_ptr<ntx::OneShots::Sound> s { p.loadTransition (index) };
        return [s, name, keep]() -> juce::StringArray
        { return s != nullptr ? keep (s->audio, s->sampleRate, name, tempoTag (true, 0, 120.0, 4, 4)) : juce::StringArray(); };
    }
    std::shared_ptr<ntx::LoopData> d { p.loadLoop (p.getLoops().getReference (index), false) };
    return [d, name, bpm, keep]() -> juce::StringArray
    {
        if (d == nullptr) return {};
        const auto& l = d->info;
        // beats as a DAW counts them: quarter notes
        const double quarters = l.lengthBeats() * l.tempoUnit, tempo = bpm * l.tempoUnit;
        const auto file = name + " " + (std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1)) + " BPM";
        const auto tag = tempoTag (false, quarters, tempo, l.beatsPerBar, l.beatUnit);
        if (std::abs (bpm - l.bpm) < 0.001) return keep (d->audio, d->sampleRate, file, tag);

        // At another tempo: the second time round, so the end runs into the beginning.
        d->analyse();
        const double exact = l.lengthBeats() * 60.0 / bpm * d->sampleRate;
        const int n = juce::roundToInt (exact), skip = juce::roundToInt (exact);
        ntx::LoopPlayer player;
        player.prepare (d->sampleRate, 512);
        player.lockedBpm.store (bpm);
        player.startNow (d.get(), 0.0);
        juce::AudioBuffer<float> all (2, skip + n);
        all.clear();
        for (int at = 0; at < all.getNumSamples(); at += 512)
        {
            const int m = juce::jmin (512, all.getNumSamples() - at);
            juce::AudioBuffer<float> part (all.getArrayOfWritePointers(), 2, at, m);
            player.render (part, m);
        }
        juce::AudioBuffer<float> once (2, n);
        for (int c = 0; c < 2; ++c) once.copyFrom (c, 0, all, c, skip, n);
        return keep (once, d->sampleRate, file, tag);
    };
}

//==============================================================================
DragOut::~DragOut() { stopTimer(); pool.removeAllJobs (true, 60000); }

void DragOut::start (const juce::String& k, Job job)
{
    key = k;
    busy = true;
    waited = 0;
    result = std::make_shared<Result>();
    if (auto it = made.find (k); it != made.end())
    {
        bool there = juce::Time::getMillisecondCounter() - it->second.at < 60000;
        for (auto& f : it->second.files) there = there && juce::File (f).existsAsFile();
        if (there) { result->files = it->second.files; result->done = true; }
        made.erase (it);
    }
    if (! result->done) pool.addJob ([r = result, job = std::move (job)] { r->files = job(); r->done = true; });
    startTimer (15);
}

void DragOut::begin (juce::Component& from, const juce::String& k, Job job, bool quick)
{
    if (busy) return;
    source = &from;
    show = false;
    if (! quick) { start (k, std::move (job)); return; }
    key = k;
    result = std::make_shared<Result>();
    result->files = job();
    result->done = true;
    busy = true;
    go();
}

void DragOut::save (const juce::String& k, Job job)
{
    if (busy) return;
    show = true;
    start (k, std::move (job));
}

void DragOut::timerCallback()
{
    if (! result->done)
    {
        if (++waited == 25 && say) say (show ? "Making the file..." : "Making the audio. Keep hold of it...", false);
        return;
    }
    stopTimer();
    go();
}

void DragOut::go()
{
    const auto files = result->files;
    busy = false;
    if (files.isEmpty()) { if (say) say ("Couldn't make the file. Is there room on the disk?", true); return; }
    if (show)
    {
        juce::File (files[0]).revealToUser();
        return;
    }
    if (drop) { drop (files); return; }
    if (! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
    {
        made[key] = { files, juce::Time::getMillisecondCounter() };
        if (say) say ("It's ready now. Drag it again.", false);
        return;
    }
    if (source == nullptr) return;
    *dragging = true;
    if (! juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, source.getComponent(), [d = dragging] { *d = false; }))
    {
        *dragging = false;
        if (say) say ("This DAW doesn't take it. Choose Make a MIDI file or Make an audio file from the menu.", true);
    }
}
} // namespace xline
