// NebulaXUiTest <folder> --midi: notes in, bounces, clips and audio out.
#pragma once

struct Beats : public juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setIsPlaying (playing);
        i.setPpqPosition ((double) at / 48000.0 * bpm / 60.0); i.setTimeInSamples (at);
        return i;
    }
    double bpm = 100.0; juce::int64 at = 0; bool playing = true;
};
struct Msg { int at; juce::MidiMessage m; };
static Msg on (int at, int note, int ch = 1, int vel = 100) { return { at, juce::MidiMessage::noteOn (ch, note, (juce::uint8) vel) }; }
static Msg off (int at, int note, int ch = 1) { return { at, juce::MidiMessage::noteOff (ch, note) }; }

static std::unique_ptr<P> make (bool plugin)
{
    juce::AudioProcessor::setTypeOfNextNewPlugin (plugin ? juce::AudioProcessor::wrapperType_VST3 : juce::AudioProcessor::wrapperType_Standalone);
    auto p = std::make_unique<P>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    p->setRateAndBufferSizeDetails (48000.0, block);
    p->prepareToPlay (48000.0, block);
    p->wantStems = true;
    return p;
}
struct Heard { juce::AudioBuffer<float> mix, part[P::numStrips]; };
static Heard play (P& p, int samples, const std::vector<Msg>& notes, Beats* beats = nullptr, bool real = false, int size = block)
{
    Heard h;
    h.mix.setSize (2, samples + size); h.mix.clear();
    for (auto& b : h.part) { b.setSize (2, samples + size); b.clear(); }
    juce::AudioBuffer<float> b (2, size);
    juce::MidiBuffer midi;
    p.setPlayHead (beats);
    for (int at = 0; at < samples; at += size)
    {
        b.clear(); midi.clear();
        for (auto& n : notes) if (n.at >= at && n.at < at + size) midi.addEvent (n.m, n.at - at);
        if (beats != nullptr) beats->at = at;
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) { h.mix.copyFrom (c, at, b, c, 0, size); for (int s = 0; s < P::numStrips; ++s) h.part[s].copyFrom (c, at, p.stems[s], c, 0, size); }
        if (real) pump (2);
    }
    p.setPlayHead (nullptr);
    return h;
}
static int first (const juce::AudioBuffer<float>& b, int from = 0, float over = 1.0e-5f)
{
    for (int i = from; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > over || std::abs (b.getSample (1, i)) > over) return i;
    return -1;
}
static float loud (const juce::AudioBuffer<float>& b, int from, int n) { return b.getMagnitude (from, juce::jmin (n, b.getNumSamples() - from)); }
static float apart (const juce::AudioBuffer<float>& a, int ai, const juce::AudioBuffer<float>& b, int bi, int n)
{
    float m = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) m = juce::jmax (m, std::abs (a.getSample (c, ai + i) - b.getSample (c, bi + i))); return m;
}
static juce::String s3 (double v) { return juce::String (v, 6); }

static int midiTest()
{
    using namespace xnotes;
    const auto place = out.getChildFile ("midi-files");
    place.deleteRecursively(); place.createDirectory();
    P::notesPlace = place.getChildFile ("X Notes.txt");
    xline::audioFolderForTests = place.getChildFile ("audio");

    std::cout << "The note map" << std::endl;
    {
        int wrong = 0, total = 0;
        for (int k = 0; k < numMapped; ++k)
            for (int i = 0; i < slotsFor[k]; ++i, ++total) { const auto q = placeOf (noteFor ((Kind) k, i)); wrong += q.kind == k && q.slot == i ? 0 : 1; }
        check (wrong == 0, "every place has a note, and no note has two", juce::String (total) + " places");
        Map m; m.fill (loop, { "a", "b", "c" });
        const auto none = [] (int) { return false; };
        m.keep (loop, "b", none); m.fill (loop, { "x", "c", "b", "a" });
        check (m.find (loop, "b") == 1 && m.nameAt (loop, 0) == "x", "a sound that has been used keeps its note when the list changes");
        Map again; again.fromString (m.toString()); again.fill (loop, { "q", "b" });
        check (again.find (loop, "b") == 1, "and after being saved and loaded");
    }

    auto daw = make (true);
    pump (1500);
    check (daw->noteGate.load() && daw->getTempoLock(), "in a DAW, sounds follow their notes and the project's tempo");
    std::cout << "        " << daw->getLoops().size() << " loops, " << daw->getAuxSounds (0).size() << " transitions, " << daw->getAuxSounds (1).size() << " textures, " << daw->getPresets().size() << " pads" << std::endl;
    const int loopNote = daw->keepNote (loop, 5), fxNote = daw->noteOf (transition, 3), texNote = daw->noteOf (texture, 0), pad1 = daw->noteOf (pad, 1);
    const int lastOne = daw->getLoops().size() - 1;
    check (daw->noteOf (loop, lastOne) < 0, "with more loops than notes, the last has none yet");
    const int lastNote = daw->keepNote (loop, lastOne);
    check (lastNote >= 0 && daw->noteOf (loop, lastOne) == lastNote, "until it is dragged out", noteName (lastNote));
    juce::MemoryBlock state; daw->getStateInformation (state);

    std::cout << "A bounce, straight after opening the project" << std::endl;
    auto fresh = [&state] { auto p = make (true); p->setStateInformation (state.getData(), (int) state.getSize()); p->setNonRealtime (true); return p; };
    {
        auto a = fresh(), b = fresh();
        check (a->noteOf (loop, lastOne) == lastNote && a->noteOf (loop, 5) == loopNote, "the project remembers the notes");
        Beats ta, tb;
        const int at = 10000, shift = 137, end = 48000 * 4;
        std::vector<Msg> notes { on (at, loopNote), on (at, fxNote), on (at, pad1), on (at, 48 + 2), on (at, texNote), off (at + 96000, loopNote), off (at + 96000, 48 + 2), off (at + 96000, texNote), off (at + 24000, fxNote) };
        auto late = notes; for (auto& n : late) n.at += shift;
        const auto x = play (*a, end, notes, &ta), y = play (*b, end, late, &tb);
        for (int s : { (int) P::pads, (int) P::loopStrip, (int) P::fx, (int) P::textures })
            check (first (x.part[s]) >= at, juce::String (P::stripName (s)) + " are in the bounce", "first heard " + juce::String ((first (x.part[s]) - at) / 48.0, 2) + " ms after the note");
        for (int s : { (int) P::loopStrip, (int) P::fx })
        {
            const float d = apart (x.part[s], at, y.part[s], at + shift, 90000);
            check (d < 2.0e-3f && loud (x.part[s], at, 90000) > 0.02f, juce::String (P::stripName (s)) + " start on the note's own sample", "moved by 137, differs " + s3 (d) + " of " + s3 (loud (x.part[s], at, 90000)));
        }
        check (loud (x.part[P::loopStrip], at + 96000 + 4800, 48000) < 1.0e-4f, "a loop ends with its note");
        check (loud (x.part[P::loopStrip], at + 96000 - 24000, 24000) > 0.01f, "and not before");
        check (a->getCurrentPadIndex() < 0 && ! a->isAuxPlaying (1), "pad and texture end with theirs");
        check (loud (x.part[P::fx], at + 24000 + 4800, 4800) > 1.0e-4f, "a transition rings out");

        auto c = fresh(); Beats tc;
        const auto z = play (*c, end, notes, &tc);
        check (apart (x.mix, 0, z.mix, 0, end) < 1.0e-6f, "two bounces are the same, to the sample", s3 (apart (x.mix, 0, z.mix, 0, end)));
        auto d = fresh(); Beats td;
        auto ch = notes; for (auto& n : ch) n.m.setChannel (7);
        const auto w = play (*d, end, ch, &td);
        check (apart (x.mix, 0, w.mix, 0, end) < 1.0e-6f, "whatever channel the clip is on");
    }
    {
        auto a = fresh(); Beats t;
        const auto x = play (*a, 48000 * 4, { on (4800, 48), off (48000, 48), on (48000, 53), off (96000, 53) }, &t);
        float least = 1.0f;
        for (int i = 24000; i < 90000; i += 2400) least = juce::jmin (least, loud (x.part[P::pads], i, 2400));
        check (least > 1.0e-3f, "one key after another crossfades without a gap", "quietest " + s3 (least));
        check (a->getCurrentPadIndex() < 0, "and the last one ends the pad");
        auto b = fresh(); Beats u;
        play (*b, 48000, { on (4800, pad1), off (9600, pad1), on (4800, 50) }, &u);
        check (b->getCurrentPadIndex() == 1 && b->getCurrentKey() == 2, "a pad's note says which pad the key plays", juce::String (b->getCurrentPadIndex()));
        auto c = fresh(); Beats v;
        const auto loudly = play (*c, 48000, { on (0, fxNote, 1, 100) }, &v);
        auto d = fresh(); const auto softly = play (*d, 48000, { on (0, fxNote, 1, 50) }, &v);
        check (std::abs (loud (softly.part[P::fx], 0, 48000) / loud (loudly.part[P::fx], 0, 48000) - 0.5f) < 0.02f, "a softer note is a softer transition");
    }

    std::cout << "Playing live in a DAW" << std::endl;
    {
        auto a = make (true); a->setStateInformation (state.getData(), (int) state.getSize());
        auto b = fresh();
        pump (9000);                                         // everything the project uses is ready by then
        const std::vector<Msg> notes { on (10000, loopNote), off (10000 + 96000, loopNote), on (30001, fxNote), off (31000, fxNote) };
        Beats t, u;
        const auto x = play (*a, 48000 * 3, notes, &t, true), y = play (*b, 48000 * 3, notes, &u);
        for (int s : { (int) P::loopStrip, (int) P::fx })
            check (apart (x.part[s], 0, y.part[s], 0, 48000 * 3) < 1.0e-5f && loud (x.part[s], 0, 48000 * 3) > 0.01f, juce::String (P::stripName (s)) + ": live and bounced are the same", s3 (apart (x.part[s], 0, y.part[s], 0, 48000 * 3)));
        check (a->getSelectedLoop() == 5, "the window follows the loop");
        play (*a, 9600, { on (100, 48 + 4) }, &t, true); pump (200);
        const bool began = a->getCurrentPadIndex() >= 0 && a->getCurrentKey() == 4;
        play (*a, 9600, { off (100, 48 + 4) }, &t, true); pump (100);
        check (began && a->getCurrentPadIndex() < 0, "a key plays the pad while it is held");
        play (*a, 9600, { on (100, 50), on (200, loopNote) }, &t, true); a->reset(); play (*a, 9600, {}, &t, true); pump (100);
        check (a->getCurrentPadIndex() < 0 && ! a->isLoopPlaying(), "nothing hangs when the DAW resets");
    }

    std::cout << "In the app" << std::endl;
    auto app = make (false);
    pump (12000);
    {
        auto& p = *app;
        check (! p.noteGate.load() && ! p.getTempoLock() && p.dragAudio, "a note is a tap, loops keep their own tempo, and dragging makes audio");
        check (p.noteOf (loop, lastOne) == lastNote, "the app gives a loop the note the plug-in did");
        const int n = p.noteOf (loop, 2);
        p.prefetchLoop (2); pump (3000);
        play (p, 24000, { on (0, n), off (200, n) }, nullptr, true); pump (50);
        check (p.isLoopPlaying() && p.getPlayingLoop() == 2, "a note starts a loop, and it stays");
        play (p, 9600, { on (0, n), off (200, n) }, nullptr, true);
        check (! p.isLoopPlaying(), "the same note stops it");
        p.countIn.store (true);
        const auto counted = play (p, 48000 * 4, { on (0, n), off (200, n) }, nullptr, true);
        const double barOf = p.getLoops()[2].beatsInBar() * 60.0 / p.getTempo();
        check (std::abs (first (counted.part[P::loopStrip], 0, 1.0e-4f) / 48000.0 - barOf) < 0.06, "with the count-in on, it waits one bar", s3 (first (counted.part[P::loopStrip], 0, 1.0e-4f) / 48000.0) + " s of " + s3 (barOf));
        p.countIn.store (false); p.stopLoop(); play (p, 9600, {}, nullptr, true);
        play (p, 9600, { on (0, 60), off (200, 60) }, nullptr, true); pump (50);
        const bool on1 = p.getCurrentPadIndex() >= 0;
        play (p, 9600, { on (0, 60), off (200, 60) }, nullptr, true); pump (50);
        std::cout << "        pad after one note " << (int) on1 << ", after the same again " << (p.getCurrentPadIndex() >= 0) << std::endl;
        check (on1, "a key starts the pad, and it stays");
        play (p, 4800, { on (0, 127), off (10, 127) }, nullptr, true); pump (50);
        check (p.getCurrentPadIndex() < 0, "the top note stops everything");
        p.startLearn (6); play (p, 960, { on (0, 40) }, nullptr, true); pump (50);
        const bool learned = p.bindingText (6).contains ("Note") && [&] { for (int i = 0; i < p.getAuxSounds (0).size(); ++i) if (p.noteOf (transition, i) == 40) return false; return true; }();
        check (learned, "a learned note is given up by the sound that had it", p.bindingText (6));
        p.clearBinding (6);
    }

    std::cout << "What was played" << std::endl;
    juce::File whole;
    {
        auto& p = *app;
        play (p, 48000 * 12, {}, nullptr);  p.getPlayed(); p.forgetPlayed();
        p.selectLoop (2); pump (1500);
        const double bpm = p.getTempo(), beat = 48000.0 * 60.0 / bpm;
        p.selectPad (0); pump (300); play (p, 48000, {}, nullptr, true);
        p.playLoop(); play (p, 48000 * 2, {}, nullptr, true);
        p.triggerAux (0, 2); play (p, 48000, {}, nullptr, true);
        p.triggerAux (1, 0); pump (300); play (p, 48000, {}, nullptr, true);
        p.selectKey ((p.getCurrentKey() + 5) % 12); pump (300); play (p, 48000, {}, nullptr, true);
        p.stopAll(); play (p, 48000, {}, nullptr, true);
        const auto c = xline::clipOfPlayed (p);
        int loops = 0, fx = 0, keys = 0, tex = 0, pads = 0; double loopAt = -1, fxAt = -1;
        for (auto& n : c.notes)
        {
            const auto k = placeOf (n.note).kind;
            loops += k == loop; fx += k == transition; keys += k == key; tex += k == texture; pads += k == pad;
            if (k == loop) loopAt = n.at; if (k == transition) fxAt = n.at;
        }
        check (loops == 1 && fx == 1 && keys == 2 && tex == 1 && pads == 1, "a pad, a key change, a loop, a transition and a texture are all there",
               juce::String (pads) + " pad, " + juce::String (keys) + " keys, " + juce::String (loops) + " loop, " + juce::String (fx) + " transition, " + juce::String (tex) + " texture");
        const double bar = p.getLoops()[2].beatsInBar();
        check (loopAt >= 0 && std::abs (loopAt / bar - std::round (loopAt / bar)) < 1.0e-6 && std::abs (c.bpm - bpm) < 0.001, "the loop starts on a bar, at its own tempo", s3 (loopAt));
        check (std::abs ((fxAt - loopAt) * beat - 96000.0) < 2.0 * block, "and the transition comes as long after it as it did", juce::String ((fxAt - loopAt) * beat / 48.0, 1) + " ms");
        check (std::abs (c.beats / bar - std::round (c.beats / bar)) < 1.0e-6, "the clip is whole bars", juce::String (c.beats / bar, 2));

        whole = xline::writeMidi (c, place);
        juce::MidiFile mf; juce::FileInputStream in (whole);
        check (mf.readFrom (in) && mf.getNumTracks() == 1 && mf.getTimeFormat() == 960, "the MIDI file reads back");
        juce::MidiMessageSequence tempos; mf.findAllTempoEvents (tempos);
        int ons = 0; for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
        check (ons == (int) c.notes.size() && tempos.getNumEvents() == 1 && std::abs (60.0 / tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote() - bpm) < 0.01, "with every note and the tempo");
        check (xline::writeMidi (c, place) != whole, "never the same file twice");

        auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto copy = p.copyToRender();
        const double took = juce::Time::getMillisecondCounterHiRes() - t0;
        check (took < 400.0, "a second engine is quick to make", juce::String (took, 0) + " ms");
        juce::AudioBuffer<float> mix, parts[P::numStrips];
        t0 = juce::Time::getMillisecondCounterHiRes();
        check (xline::render (*copy, c, 48000.0, mix, parts), "the performance renders", juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) + " s for " + juce::String (mix.getNumSamples() / 48000.0, 1) + " s of audio");
        int silent = 0; for (int s : { (int) P::pads, (int) P::loopStrip, (int) P::fx, (int) P::textures }) silent += parts[s].getMagnitude (0, parts[s].getNumSamples()) < 0.005f;
        check (silent == 0, "with every part in it", juce::String (silent) + " silent");
        check (std::abs (first (parts[P::loopStrip], 0, 1.0e-4f) - loopAt * beat) < 2400, "the loop where it was");
        p.forgetPlayed();
        check (xline::clipOfPlayed (p).notes.empty(), "starting afresh forgets it");
    }

    std::cout << "Audio files" << std::endl;
    {
        auto& p = *app;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        auto open = [&fm] (const juce::StringArray& f) { return std::unique_ptr<juce::AudioFormatReader> (f.isEmpty() ? nullptr : fm.createReaderFor (juce::File (f[0]))); };
        const auto l = p.getLoops()[7];
        auto r = open (xline::audioOf (p, loop, 7)());
        const double len = l.lengthBeats() * 60.0 / l.bpm;
        check (r != nullptr && std::abs (r->lengthInSamples / r->sampleRate - len) < 0.001 && r->bitsPerSample == 24, "a loop is exactly its bars, 24-bit", r != nullptr ? s3 (r->lengthInSamples / r->sampleRate) + " s of " + s3 (len) : "none");
        check (r != nullptr && std::abs (r->metadataValues[juce::WavAudioFormat::acidTempo].getDoubleValue() - l.bpm * l.tempoUnit) < 0.01, "and says its tempo", r != nullptr ? r->metadataValues[juce::WavAudioFormat::acidTempo] : juce::String());
        p.setTempoLock (true); p.setTempo (93.0);
        r = open (xline::audioOf (p, loop, 7)());
        const double want = l.lengthBeats() * 60.0 / 93.0;
        check (r != nullptr && std::abs (r->lengthInSamples / r->sampleRate - want) < 0.001, "locked to another tempo, it is exactly its bars there", r != nullptr ? s3 (r->lengthInSamples / r->sampleRate) + " s of " + s3 (want) : "none");
        if (r != nullptr)
        {
            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true);
            const float step = std::abs (b.getSample (0, 0) - b.getSample (0, b.getNumSamples() - 1));
            float most = 0; for (int i = 1; i < b.getNumSamples(); ++i) most = juce::jmax (most, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
            check (step <= most, "and joins up with itself", s3 (step) + ", largest inside " + s3 (most));
        }
        p.setTempoLock (false);
        const auto one = xline::audioOf (p, transition, 2)(), two = xline::audioOf (p, transition, 2)();
        r = open (one);
        check (r != nullptr && r->metadataValues[juce::WavAudioFormat::acidOneShot] == "1" && one == two, "a transition is a one-shot, and is not written twice");
        p.dragBars = 2;
        for (auto k : { pad, texture })
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            r = open (xline::audioOf (p, k, 0)());
            const double bars = 8.0 * 60.0 / p.getTempo();
            check (r != nullptr && r->lengthInSamples / r->sampleRate >= bars - 0.001, k == pad ? "a pad is rendered for its bars and rings out" : "so is a texture",
                   (r != nullptr ? juce::String (r->lengthInSamples / r->sampleRate, 2) + " s, " : juce::String()) + "made in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) + " s");
        }
        pump (200);
    }

    std::cout << "Dragging out of the window" << std::endl;
    {
        auto& p = *app;
        p.stopAll(); play (p, 48000, {}, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto& e = *dynamic_cast<NebulaTideXEditor*> (ed.get());
        e.setSize (1280, 760); pump (1500);
        juce::StringArray got; int drops = 0;
        e.out.drop = [&] (juce::StringArray f) { got = f; ++drops; };
        auto pull = [&] (int position)
        {
            auto* t = find<ntxui::Tiles> (e, [] (ntxui::Tiles& x) { return x.isShowing() || x.getWidth() > 0; });
            const auto from = t->gripOf (position).getCentre().toFloat();
            const auto now = juce::Time::getCurrentTime();
            auto ev = [&] (juce::Point<float> at, bool moved) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, t, t, now, from, now, 1, moved); };
            t->mouseMove (ev (from, false)); t->mouseDown (ev (from, false)); t->mouseDrag (ev (from.translated (30, 30), true)); t->mouseUp (ev (from.translated (30, 30), true));
            for (int i = 0; i < 2000 && (e.out.isBusy()); ++i) pump (10);
        };
        for (int audio = 0; audio < 2; ++audio)
            for (int page = 0; page < 4; ++page)
            {
                p.dragAudio = audio == 1; e.showPage (page); pump (400);
                got.clear(); pull (page == 0 ? 2 : 0);
                const bool silent = p.getCurrentPadIndex() < 0 && ! p.isLoopPlaying() && ! p.isAuxPlaying (1) && p.transitionProgress (2) == ntx::OneShots::idle;
                check (got.size() == 1 && juce::File (got[0]).getSize() > 60 && got[0].endsWith (audio ? ".wav" : ".mid") && silent,
                       juce::String (audio ? "audio" : "MIDI") + " from page " + juce::String (page + 1) + ", without playing it", got.isEmpty() ? juce::String ("nothing") : juce::File (got[0]).getFileName());
            }
        e.showPage (1); pump (300); shot (e, "midi-grip");
        p.selectPad (0); p.selectLoop (2); pump (1500); p.playLoop(); play (p, 48000 * 2, {}, nullptr, true); p.triggerAux (0, 2); play (p, 48000, {}, nullptr, true);
        p.dragAudio = false;
        auto* b = find<juce::Button> (e, [] (juce::Button& x) { return x.getTooltip().startsWith ("To your DAW"); });
        check (b != nullptr, "the DAW button is there");
        if (b != nullptr) { b->triggerClick(); pump (500); shot (e, "midi-daw"); }
        p.dragAudio = true; e.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (400);
        if (b != nullptr) { b->triggerClick(); pump (500); shot (e, "midi-daw-audio"); e.setSize (820, 390); pump (200); shot (e, "midi-daw-phone"); e.setSize (1280, 760); }
        e.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); pump (400);
        if (auto* k = find<juce::Button> (e, [] (juce::Button& x) { return x.getTooltip() == "On-screen keyboard"; })) { k->triggerClick(); pump (300); shot (e, "midi-keys"); k->triggerClick(); pump (200); }
        if (auto* k = find<juce::Button> (e, [] (juce::Button& x) { return x.getTooltip() == "Settings"; }))
        {
            k->triggerClick(); pump (400);
            if (auto* s = find<SettingsPanel> (e, [] (SettingsPanel&) { return true; })) { s->setPage (SettingsPanel::pageMidi); pump (200); shot (e, "midi-settings"); s->setPage (SettingsPanel::pageHelp); pump (200); shot (e, "midi-help"); }
        }
        ed.reset(); p.editorBeingDeleted (nullptr);
    }
    daw.reset(); app.reset(); pump (300);
    std::cout << (failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
    return failures;
}
