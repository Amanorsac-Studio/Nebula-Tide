/*
  ==============================================================================
    Nebula Tide X - notes in, and what was played out.

    The first half turns MIDI notes into sounds: on the audio thread, on the
    sample the note is on, and in a bounce without waiting for anything else to
    have loaded them first. The second half remembers what was played.
  ==============================================================================
*/
#include "XProcessor.h"

using ntx::OneShots;
using xnotes::Kind;
using xnotes::Place;

namespace
{
constexpr double grace = 0.04;      // seconds: a note straight after another carries on rather than stops
constexpr int releaseLast = 3;
}

//==============================================================================
// The map (message thread)
juce::File NebulaTideXProcessor::notesFile()
{
    return notesPlace != juce::File() ? notesPlace : userContentDir().getSiblingFile ("X Notes.txt");
}

juce::String NebulaTideXProcessor::soundName (Kind k, int i) const
{
    switch (k)
    {
        case xnotes::transition: return juce::isPositiveAndBelow (i, getAuxSounds (0).size()) ? getAuxSounds (0).getReference (i).name : juce::String();
        case xnotes::texture:    return juce::isPositiveAndBelow (i, getAuxSounds (1).size()) ? getAuxSounds (1).getReference (i).name : juce::String();
        case xnotes::loop:       return juce::isPositiveAndBelow (i, loops.size()) ? loops.getReference (i).name : juce::String();
        case xnotes::pad:        return juce::isPositiveAndBelow (i, getPresets().size()) ? getPresets().getReference (i).name : juce::String();
        default:                 return {};
    }
}

int NebulaTideXProcessor::findSound (Kind k, const juce::String& name) const
{
    const int n = k == xnotes::transition ? getAuxSounds (0).size() : k == xnotes::texture ? getAuxSounds (1).size()
                : k == xnotes::loop ? loops.size() : k == xnotes::pad ? getPresets().size() : 0;
    if (name.isNotEmpty())
        for (int i = 0; i < n; ++i) if (soundName (k, i) == name) return i;
    return -1;
}

void NebulaTideXProcessor::mapNotes()
{
    auto names = [this] (Kind k, int n) { juce::StringArray a; for (int i = 0; i < n; ++i) a.add (soundName (k, i)); return a; };
    juce::StringArray fx;
    for (int i : transitionOrder()) fx.add (soundName (xnotes::transition, i));
    notes.fill (xnotes::transition, fx);
    notes.fill (xnotes::texture, names (xnotes::texture, getAuxSounds (1).size()));
    notes.fill (xnotes::loop,    names (xnotes::loop, loops.size()));
    notes.fill (xnotes::pad,     names (xnotes::pad, getPresets().size()));
    for (int n = 0; n < 128; ++n)
    {
        const auto p = xnotes::placeOf (n);
        const int i = p.kind >= 0 && p.kind < xnotes::numMapped ? findSound (p.kind, notes.nameAt (p.kind, p.slot)) : -1;
        noteIndex[n].store (i);
        if (p.kind != xnotes::loop) continue;
        auto it = byIndex.find (i);
        noteLoop[n].store (i >= 0 && it != byIndex.end() ? it->second : nullptr);
    }
}

int NebulaTideXProcessor::noteOf (Kind k, int index) const
{
    const int slot = notes.find (k, soundName (k, index));
    const int note = slot < 0 ? -1 : xnotes::noteFor (k, slot);
    return isLearned (note) ? -1 : note;
}

juce::String NebulaTideXProcessor::noteLabel (int note) const
{
    const auto p = xnotes::placeOf (note);
    const auto name = xnotes::noteName (note) + "  ";
    if (p.kind == xnotes::key)             return name + "Key of " + keynames::display[p.slot % 12];
    if (p.kind == xnotes::stopTransitions) return name + "Stop transitions";
    if (p.kind == xnotes::stopEverything)  return name + "Stop everything";
    if (p.kind == xnotes::none)            return name;
    return name + notes.nameAt (p.kind, p.slot);
}

int NebulaTideXProcessor::keepNote (Kind k, int index, juce::String* lost)
{
    const auto name = soundName (k, index);
    if (const int had = notes.find (k, name); had >= 0 && notes.isKept (k, had) && ! isLearned (xnotes::noteFor (k, had))) return xnotes::noteFor (k, had);
    xnotes::Map shared;                                      // as the app and the other plug-ins have it
    shared.fromString (notesFile().loadFileAsString());
    if (! inHost()) { shared.merge (notes); notes = shared; }
    const int slot = notes.keep (k, name, [this] (int n) { return isLearned (n); }, lost, shared.find (k, name));
    if (slot < 0) return -1;
    mapNotes();
    if (const auto now = notes.toString(); now != savedNotes)
    {
        savedNotes = now;
        if (forRendering) return xnotes::noteFor (k, slot);
        shared.merge (notes);
        notesFile().replaceWithText (inHost() ? shared.toString() : now);
    }
    return xnotes::noteFor (k, slot);
}

// In a project, a note that has been used means that sound from then on. And
// what a project uses is loaded before it is needed.
void NebulaTideXProcessor::keepPlayed()
{
    for (int w = 0; w < 4; ++w)
        if (auto bits = played[w].exchange (0); bits != 0 && inHost())
            for (int b = 0; b < 32; ++b)
                if ((bits >> b & 1u) != 0)
                    if (const auto p = xnotes::placeOf (w * 32 + b); p.kind >= 0 && p.kind < xnotes::numMapped)
                        if (const int i = noteIndex[w * 32 + b].load(); i >= 0) keepNote (p.kind, i);
    if (inHost())
        for (int s = 0; s < xnotes::slotsFor[xnotes::loop]; ++s)
            if (notes.isKept (xnotes::loop, s))
                if (const int i = noteIndex[xnotes::noteFor (xnotes::loop, s)].load(); i >= 0) decode (i);
}

void NebulaTideXProcessor::screenNote (int note, bool on)
{
    const auto w = screenFifo.write (1);
    if (w.blockSize1 + w.blockSize2 == 1) screenNotes[w.blockSize1 == 1 ? w.startIndex1 : w.startIndex2] = on ? note | 0x100 : note;
}

//==============================================================================
// From here on, the audio thread.
template <typename F> void NebulaTideXProcessor::hand (F&& f)
{
    if (isNonRealtime()) { f(); return; }
    juce::MessageManager::callAsync ([living = alive, go = std::forward<F> (f)] { if (living->load()) go(); });
}

bool NebulaTideXProcessor::anyHeld (int lo, int hi) const
{
    for (int n = lo; n <= hi; ++n) if (heldKeys[n].load()) return true;
    return false;
}

// In order of time. At the same moment: what ends, then which pad, then what begins.
void NebulaTideXProcessor::addEvent (int at, int note, int velocity)
{
    if (numEvents >= mostEvents) return;
    const auto kind = xnotes::placeOf (note).kind;
    int rank = velocity == 0 ? 0 : kind == xnotes::pad ? 1 : 2;
    if (velocity == 0)                                       // a note with no length still ends after it began
        for (int i = 0; i < numEvents; ++i)
            if (events[i].at == at && events[i].note == note && events[i].velocity > 0 && ! heldKeys[note].load()) rank = releaseLast;
    int i = numEvents++;
    for (; i > 0 && (events[i - 1].at > at || (events[i - 1].at == at && events[i - 1].rank > rank)); --i) events[i] = events[i - 1];
    events[i] = { at, (short) note, (short) velocity, rank };
}

void NebulaTideXProcessor::takeNotes (juce::MidiBuffer& midi, int n)
{
    numEvents = 0;
    if (letGo.exchange (false))
        for (int k = 0; k < 128; ++k) if (heldKeys[k].load()) addEvent (0, k, 0);
    {
        const auto r = screenFifo.read (screenFifo.getNumReady());
        r.forEach ([this] (int i) { addEvent (0, screenNotes[i] & 0x7f, (screenNotes[i] & 0x100) != 0 ? 100 : 0); });
    }
    if (midi.isEmpty() || learningAction() >= 0) return;     // the next note is wanted for something else

    otherMidi.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = juce::jlimit (0, n - 1, meta.samplePosition);
        if (m.isAllNotesOff() || m.isAllSoundOff())
            for (int k = 0; k < 128; ++k) if (heldKeys[k].load()) addEvent (at, k, 0);
        if (! m.isNoteOnOrOff()) { otherMidi.addEvent (m, meta.samplePosition); continue; }

        const int note = m.getNoteNumber(), ch = m.getChannel();
        if (isLearned (note)) { otherMidi.addEvent (m, meta.samplePosition); continue; }
        if (m.isNoteOn()) sawNote (m.getRawData()[0], note, m.getVelocity());
        const auto kind = xnotes::placeOf (note).kind;
        if (kind == xnotes::none) continue;
        // A keyboard that is not meant for us, or not for this. Letting go always counts.
        if (m.isNoteOn() && ch != auxMidiChannel)
        {
            const int own = kind == xnotes::transition ? fxChannel.load() : kind == xnotes::texture ? texChannel.load()
                          : kind == xnotes::key || kind == xnotes::pad ? keysChannel.load() : 0;
            const int wanted = own > 0 ? own : listenChannel.load();
            if (ignoreNotes.load() || (wanted > 0 && ch != wanted)) continue;
        }
        addEvent (at, note, m.isNoteOn() ? m.getVelocity() : 0);
    }
    midi.swapWith (otherMidi);
}

// A pad or texture starts with the block its note is in. Out of silence, it must
// not be heard before the note; when one follows another they crossfade anyway.
void NebulaTideXProcessor::startOnTime (int which, juce::AudioBuffer<float>& b, int n)
{
    const int at = std::exchange (swellAt[which], -1);
    const bool quiet = b.getMagnitude (0, n) < 1.0e-6f;
    if (wasQuiet[which] && ! quiet && at > 0)
    {
        b.clear (0, at);
        const int ramp = juce::jmin (n - at, 240);
        b.applyGainRamp (at, ramp, 0.0f, 1.0f);
    }
    wasQuiet[which] = quiet;
}

void NebulaTideXProcessor::playPads (int n)
{
    const bool hold = noteGate.load();
    const auto wait = (juce::int64) (grace * getSampleRate());
    auto due = [this] (juce::int64 now)
    {
        if (padGate >= 0 && now >= padGate) { padGate = -1; stopPad(); }
        if (texGate >= 0 && now >= texGate) { texGate = -1; NebulaTideProcessor::stopAux (1); }
    };
    for (int e = 0; e < numEvents; ++e)
    {
        const auto& ev = events[e];
        const int note = ev.note, index = noteIndex[note].load();
        const bool on = ev.velocity > 0;
        const auto p = xnotes::placeOf (note);
        const auto now = clockNow + ev.at;
        due (now);
        heldKeys[note].store (on);
        if (on) played[note / 32].fetch_or (1u << (note % 32));

        if (p.kind == xnotes::key)
        {
            if (on)
            {
                padGate = -1;
                if (swellAt[0] < 0) swellAt[0] = ev.at;
                hand ([this, note] { noteKey (note); });
            }
            else if (hold && ! anyHeld (keyZoneLo, keyZoneHi)) padGate = now + wait;
        }
        else if (p.kind == xnotes::pad && on && index >= 0)
        {
            if (! hold) { hand ([this, index] { if (getCurrentPadIndex() == index) stopPad(); else selectPad (index); }); continue; }
            bool keyToo = padGate >= 0;                      // then the key starts it
            for (int k = e + 1; k < numEvents && events[k].at == ev.at; ++k)
                keyToo = keyToo || (events[k].velocity > 0 && xnotes::placeOf (events[k].note).kind == xnotes::key);
            hand ([this, index, keyToo] { if (! keyToo && getCurrentPadIndex() >= 0) { if (getCurrentPadIndex() != index) selectPad (index); } else armPad (index); });
        }
        else if (p.kind == xnotes::texture && index >= 0)
        {
            if (on && swellAt[1] < 0) swellAt[1] = ev.at;
            if (! hold)
            {
                if (on) hand ([this, index] { if (isAuxPlaying (1) && getAuxIndex (1) == index) stopAux (1); else triggerAux (1, index); });
            }
            else if (on)
            {
                const bool carriesOn = texGate >= 0 && getAuxIndex (1) == index;
                texGate = -1;
                if (! carriesOn) hand ([this, index, note] { if (heldKeys[note].load() || isNonRealtime()) triggerAux (1, index); });
            }
            else if (! anyHeld (texZoneLo, texZoneHi)) texGate = now + wait;
        }
        else if (p.kind == xnotes::stopEverything && on)
        {
            padGate = texGate = -1;
            NebulaTideProcessor::stopAll();
            wantPlayWhenReady.store (false);
        }
    }
    clockNow += n;
    due (clockNow);
}

// Message thread, or a bounce: the pad in this key, changing pad if another was chosen.
void NebulaTideXProcessor::noteKey (int note)
{
    const bool hold = noteGate.load();
    if (hold && ! heldKeys[note].load() && ! isNonRealtime()) return;      // let go before it could start
    const int key = note % 12, now = getCurrentPadIndex(), want = armedPad();
    if (now >= 0 && want != now && juce::isPositiveAndBelow (want, getPresets().size())) { armKey (key); selectPad (want); }
    else if (! (hold && now >= 0 && getCurrentKey() == key)) keyCommand (key);
}

void NebulaTideXProcessor::noteLoopEvent (const NoteEvent& ev, double hostAnchor)
{
    const int note = ev.note;
    const auto kind = xnotes::placeOf (note).kind;
    if (kind == xnotes::stopEverything && ev.velocity > 0) { loopPlayer.stop(); loopNoteOn = -1; return; }
    if (kind != xnotes::loop) return;
    const int index = noteIndex[note].load();
    const bool hold = noteGate.load();
    if (ev.velocity == 0)
    {
        if (! hold || loopNoteOn != note) return;
        loopNoteOn = -1;
        wantPlayWhenReady.store (false);
        loopPlayer.stop();
        return;
    }
    if (index < 0) return;
    auto* d = noteLoop[note].load();
    if (isNonRealtime()) d = loopForBounce (index, d);
    if (! hold)
    {
        // the same as tapping it on the page
        if (d != nullptr && isLoopPlaying() && loopPlayer.current() == d && loopPlayer.queued() == nullptr) { loopPlayer.stop(); return; }
        if (d != nullptr && ! isLoopPlaying()) { loopPlayer.queue (d); loopPlayer.play (countIn.load() && ! (lockedBpm.load() > 0.0 && hostPlaying.load()) ? d->info.beatsInBar() : 0.0); }
        if (! isNonRealtime()) hand ([this, index] { selectLoop (index); playLoop(); });
        return;
    }
    loopNoteOn = note;
    if (d != nullptr)
    {
        loopPlayer.startNow (d, hostAnchor);
        if (! isNonRealtime()) hand ([this, index, d] { if (loopPlayer.current() == d && isLoopPlaying()) selectLoop (index); });     // the window follows
        return;
    }
    hand ([this, index, note, hostAnchor]                    // never used before: it comes in as soon as it is read, in time
    {
        if (! heldKeys[note].load()) return;
        stopLoop();
        selectLoop (index);
        lateAnchor = hostAnchor;
        playLoop();
    });
}

void NebulaTideXProcessor::noteTransitionEvent (const NoteEvent& ev)
{
    const int note = ev.note, index = noteIndex[note].load();
    const auto kind = xnotes::placeOf (note).kind;
    const bool hold = noteGate.load();
    if ((kind == xnotes::stopTransitions || kind == xnotes::stopEverything) && ev.velocity > 0)
    {
        forgetWaiting.store (true);
        oneShots.stop (-1, kind == xnotes::stopEverything ? 0.15 : 0.06);
        return;
    }
    if (kind != xnotes::transition || ! juce::isPositiveAndBelow (index, mostReady)) return;
    const bool looped = fxLooped[index].load();
    if (ev.velocity == 0)
    {
        if (hold && looped) oneShots.stop (index);           // the others ring out, as drums do
        return;
    }
    const auto* s = fxReady[index].load();
    if (isNonRealtime() && s == nullptr) s = fxForBounce (index);
    if (! hold && oneShots.progress (index) != OneShots::idle) { oneShots.stop (index); return; }
    if (s == nullptr) { hand ([this, index] { triggerAux (0, index); }); return; }
    setAuxIndex (0, index);
    // On a timeline the note is already where it should be, and as loud as it is drawn.
    oneShots.trigger (index, s, looped || (forRendering && loopedFx.contains (soundName (xnotes::transition, index))),
                      hold ? (int) OneShots::now : launchOn.load(), hold ? juce::jmin (1.0f, (float) ev.velocity / 100.0f) : 1.0f);
}

ntx::LoopData* NebulaTideXProcessor::loopForBounce (int index, ntx::LoopData* ready)
{
    if (ready != nullptr)
    {
        for (int i = 0; i < 2000 && ! ready->analysed.load(); ++i) juce::Thread::sleep (5);     // its hits are still being found
        return ready;
    }
    const auto& info = loops.getReference (index);
    for (auto& d : bounceLoops) if (d->info.name == info.name && d->info.file == info.file) return d.get();
    auto d = loadLoop (info, true);
    if (d == nullptr) return nullptr;
    if (auto it = renderTempos.find (info.name); it != renderTempos.end()) d->customBpm.store (it->second);
    bounceLoops.push_back (std::move (d));
    return bounceLoops.back().get();
}

const OneShots::Sound* NebulaTideXProcessor::fxForBounce (int index)
{
    auto& s = bounceFx[soundName (xnotes::transition, index)];
    if (s == nullptr) s = loadTransition (index);
    return s.get();
}

//==============================================================================
// What was played. The audio thread notes what changed in the block...
void NebulaTideXProcessor::watch (int n, double hostBeats, double hostTick, double bpm)
{
    const auto start = samplesDone.load();
    samplesDone.store (start + n);
    auto tell = [&] (Kind kind, int index, int key, const ntx::LoopData* loop, bool on, int at)
    {
        if (isNonRealtime()) return;
        const auto w = seenFifo.write (1);
        if (w.blockSize1 + w.blockSize2 == 1)
            seen[w.blockSize1 == 1 ? w.startIndex1 : w.startIndex2] = { start + at, hostBeats > -1.0e8 ? hostBeats + at * hostTick : -1.0e9, bpm, kind, index, key, loop, on };
    };

    if (const int pad = getCurrentPadIndex(), key = getCurrentKey(); pad != seenPad || (pad >= 0 && key != seenKey))
    {
        tell (xnotes::pad, pad >= 0 ? pad : seenPad, key, nullptr, pad >= 0, 0);
        seenPad = pad; seenKey = key;
    }
    const auto* loop = loopPlayer.sounding();
    if (loopPlayer.startedAt >= 0 && loop != nullptr) tell (xnotes::loop, -1, 0, loop, true, loopPlayer.startedAt);
    else if (seenLoop != nullptr && loop == nullptr)  tell (xnotes::loop, -1, 0, seenLoop, false, 0);
    seenLoop = loop;
    loopPlayer.startedAt = -1;
    if (const int tex = NebulaTideProcessor::isAuxPlaying (1) ? getAuxIndex (1) : -1; tex != seenTex)
    {
        tell (xnotes::texture, tex >= 0 ? tex : seenTex, 0, nullptr, tex >= 0, 0);
        seenTex = tex;
    }
    for (auto& id : seenFx)
        if (id >= 0 && oneShots.progress (id) == OneShots::idle) { tell (xnotes::transition, id, 0, nullptr, false, 0); id = -1; }
    for (int i = 0; i < oneShots.numBegan; ++i)
    {
        const auto b = oneShots.began[i];
        tell (xnotes::transition, b.id, 0, nullptr, true, b.at);
        int slot = -1;
        for (int k = 0; k < 16; ++k) if (seenFx[k] == b.id || (slot < 0 && seenFx[k] < 0)) slot = k;
        if (slot >= 0) seenFx[slot] = b.id;
    }
    oneShots.numBegan = 0;
}

// ...and the message thread gives it names, before anything can be renamed or removed.
void NebulaTideXProcessor::drainSeen()
{
    const double rate = juce::jmax (1.0, getSampleRate());
    const auto r = seenFifo.read (seenFifo.getNumReady());
    r.forEach ([&] (int i)
    {
        const auto& s = seen[i];
        Played p;
        p.at = (double) s.at / rate; p.beat = s.beat; p.bpm = s.bpm; p.kind = (Kind) s.kind; p.key = s.key; p.on = s.on;
        p.name = s.loop != nullptr ? s.loop->info.name : soundName (p.kind, s.index);
        if (p.name.isEmpty()) return;
        if (p.on && ! performance.empty())
        {
            // a new performance, if it has been quiet for a while
            int sounding = 0;
            std::map<juce::String, bool> state;
            for (auto& q : performance) state[juce::String ((int) q.kind) + (q.kind == xnotes::transition ? q.name : juce::String())] = q.on;
            for (auto& [what, on] : state) sounding += on ? 1 : 0;
            if (sounding == 0 && p.at - performance.back().at > 8.0) performance.clear();
        }
        if (! p.on && performance.empty()) return;
        performance.push_back (p);
        if (performance.size() > 5000) performance.erase (performance.begin(), performance.begin() + 1000);
    });
}

const std::vector<NebulaTideXProcessor::Played>& NebulaTideXProcessor::getPlayed() { drainSeen(); return performance; }
double NebulaTideXProcessor::playedUntil() { return (double) samplesDone.load() / juce::jmax (1.0, getSampleRate()); }

// Whatever is sounding now stays in, as if it had started just now.
void NebulaTideXProcessor::forgetPlayed()
{
    drainSeen();
    std::map<juce::String, Played> state;
    for (auto& q : performance) state[juce::String ((int) q.kind) + (q.kind == xnotes::transition ? q.name : juce::String())] = q;
    performance.clear();
    for (auto& [what, q] : state)
        if (q.on && q.kind != xnotes::transition) { q.at = playedUntil(); q.beat = -1.0e9; performance.push_back (q); }
}

bool NebulaTideXProcessor::isSounding() const
{
    return getCurrentPadIndex() >= 0 || isLoopPlaying() || NebulaTideProcessor::isAuxPlaying (1);
}

//==============================================================================
double NebulaTideXProcessor::tempoForLoop (int index) const
{
    if (! juce::isPositiveAndBelow (index, loops.size())) return getTempo();
    if (tempoLock) return getTempo();
    if (index == selectedLoop && customTempo > 0.0) return customTempo;
    if (auto it = byIndex.find (index); it != byIndex.end() && it->second->customBpm.load() > 0.0) return it->second->customBpm.load();
    return loops.getReference (index).bpm;
}

std::unique_ptr<NebulaTideXProcessor> NebulaTideXProcessor::copyToRender() const
{
    auto c = std::make_unique<NebulaTideXProcessor> (true);
    c->apvts.replaceState (const_cast<NebulaTideXProcessor*> (this)->apvts.copyState());
    c->notes = notes;
    c->savedNotes = savedNotes;
    c->fxOrder = fxOrder;
    c->loopedFx = loopedFx;
    for (int s = 0; s < numStrips; ++s) c->strips[s].gain.store (strips[s].gain.load());
    c->masterGain.store (masterGain.load());
    for (int i = 0; i < 2; ++i) { c->setAuxVolume (i, getAuxVolume (i)); c->setAuxLoop (i, getAuxLoop (i)); }
    c->setBlendPad (getBlendPadIndex());
    c->quickStops.store (quickStops.load());
    c->noteGate.store (true);
    c->tempoLock = tempoLock;
    c->lockTempo = getTempo();
    c->pushTempo();
    for (int i = 0; i < loops.size(); ++i)
        if (const double t = tempoForLoop (i); ! tempoLock && std::abs (t - loops.getReference (i).bpm) > 0.001) c->renderTempos[loops.getReference (i).name] = t;
    c->reverbSetFor (juce::isPositiveAndBelow (getCurrentPadIndex(), getPresets().size()) ? getCurrentPadIndex() : armedPad());
    c->armPad (armedPad());
    c->mapNotes();
    return c;
}
