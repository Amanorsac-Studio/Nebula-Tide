/*
  ==============================================================================
    Nebula Tide X - loop engine.

    A loop is a short bar-length clip with a known tempo. It plays at any tempo
    without changing pitch by slicing: the clip is cut at every sixteenth note
    and each slice starts on its own sixteenth of the playing tempo, at its
    original speed. Faster tempos trim the end of each slice, slower ones let
    it ring out and fade. At the loop's own tempo the slices meet exactly and
    the audio plays back untouched.

    Threads: the message thread owns every LoopData and never frees one while
    the audio thread could still be reading it (see LoopLibrary::retire). The
    audio thread only reads through atomics.
  ==============================================================================
*/
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <memory>

namespace ntx
{

// What we know about a loop before decoding it.
struct LoopInfo
{
    juce::String name;
    double bpm = 120.0;         // quarter notes per minute
    int    bars = 2;
    int    beatsPerBar = 4;     // numerator
    int    beatUnit = 4;        // denominator
    juce::String key;           // "G", "D", or empty
    bool   isUser = false;
    bool   builtIn = false;
    juce::File file;            // user loops, or empty
    int    builtInIndex = -1;   // index into the compiled-in loops

    juce::String timeSigText() const { return juce::String (beatsPerBar) + "/" + juce::String (beatUnit); }
    double quartersPerBar() const    { return beatsPerBar * 4.0 / juce::jmax (1, beatUnit); }
    double lengthQuarters() const    { return bars * quartersPerBar(); }
};

// Decoded audio, ready for the audio thread.
struct LoopData
{
    LoopInfo info;
    juce::AudioBuffer<float> audio;      // always stereo
    double sampleRate = 44100.0;
    juce::Array<float> peaks;            // 0..1, for the waveform drawing

    void computePeaks (int bins = 400)
    {
        peaks.clearQuick();
        const int n = audio.getNumSamples();
        if (n <= 0) return;
        for (int b = 0; b < bins; ++b)
        {
            const int s0 = (int) ((int64_t) n * b / bins), s1 = juce::jmax (s0 + 1, (int) ((int64_t) n * (b + 1) / bins));
            float m = 0.0f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
                m = juce::jmax (m, audio.getMagnitude (c, s0, s1 - s0));
            peaks.add (juce::jlimit (0.0f, 1.0f, m));
        }
    }
};

// "African Praise - Loop 07 - 135 BPM - 4-4" -> bpm 135, 4/4, name "African Praise - Loop 07"
inline LoopInfo parseLoopName (const juce::String& fileNameNoExt)
{
    LoopInfo info;
    auto parts = juce::StringArray::fromTokens (fileNameNoExt, "-_", "");
    juce::String name = fileNameNoExt;

    // BPM: a number followed by "bpm", anywhere in the name
    {
        auto lower = fileNameNoExt.toLowerCase();
        const int at = lower.indexOf ("bpm");
        if (at > 0)
        {
            int start = at - 1;
            while (start >= 0 && (juce::CharacterFunctions::isDigit (lower[start]) || lower[start] == '.' || lower[start] == ' '))
                --start;
            const double v = lower.substring (start + 1, at).trim().getDoubleValue();
            if (v >= 30.0 && v <= 300.0)
                info.bpm = v;
            name = fileNameNoExt.substring (0, start + 1).trim();
        }
    }
    // Time signature: "4-4", "6-8", "3/4", "9-8" after the BPM
    {
        juce::String rest = fileNameNoExt.fromLastOccurrenceOf ("bpm", false, true);
        if (rest.isEmpty()) rest = fileNameNoExt;
        for (int i = 0; i + 2 < rest.length(); ++i)
        {
            if (juce::CharacterFunctions::isDigit (rest[i]) && (rest[i + 1] == '-' || rest[i + 1] == '/')
                && juce::CharacterFunctions::isDigit (rest[i + 2]))
            {
                const int num = rest.substring (i, i + 1).getIntValue();
                const int den = rest.substring (i + 2).getIntValue();
                if (num >= 2 && num <= 15 && (den == 2 || den == 4 || den == 8 || den == 16))
                {
                    info.beatsPerBar = num;
                    info.beatUnit = den;
                }
                break;
            }
        }
    }
    // tidy the name: drop a leading "07 " track number and trailing separators
    name = name.trimCharactersAtEnd (" -_");
    if (name.length() > 3 && juce::CharacterFunctions::isDigit (name[0]) && juce::CharacterFunctions::isDigit (name[1]) && name[2] == ' ')
        name = name.substring (3);
    info.name = name.isNotEmpty() ? name : fileNameNoExt;
    juce::ignoreUnused (parts);
    return info;
}

// Number of whole bars that best fits the audio at the given tempo; if the
// name gave no tempo, also picks the tempo (closest to 100) that makes the
// clip a whole number of bars.
inline void fitBars (LoopInfo& info, double seconds, bool tempoKnown)
{
    const double qpb = info.quartersPerBar();
    if (tempoKnown)
    {
        // The tempo in a name counts quarter notes. A compound-meter loop
        // (6/8, 9/8, 12/8) may count dotted quarters or eighths instead, so
        // when quarters don't give whole bars, try those and convert the
        // tempo to quarters so playback speed stays right.
        const double beats = seconds * info.bpm / 60.0;
        auto whole = [] (double b) { return b >= 0.95 && std::abs (b - std::round (b)) < 0.05; };
        double bars = beats / qpb;
        if (! whole (bars) && info.beatUnit == 8 && info.beatsPerBar % 3 == 0)
        {
            if (whole (beats * 1.5 / qpb))      { bars = beats * 1.5 / qpb; info.bpm *= 1.5; }
            else if (whole (beats * 0.5 / qpb)) { bars = beats * 0.5 / qpb; info.bpm *= 0.5; }
        }
        info.bars = juce::jmax (1, juce::roundToInt (bars));
        return;
    }
    double best = 1.0e9;
    for (int bars : { 1, 2, 4, 8, 16 })
    {
        const double bpm = bars * qpb * 60.0 / juce::jmax (0.1, seconds);
        if (bpm < 60.0 || bpm > 180.0) continue;
        if (std::abs (bpm - 100.0) < best) { best = std::abs (bpm - 100.0); info.bars = bars; info.bpm = bpm; }
    }
}

//==============================================================================
// Plays one loop at a time, at any tempo, switching on the next bar.
class LoopPlayer
{
public:
    void prepare (double rate) { deviceRate = rate; fadeLen = juce::jmax (16, (int) (rate * 0.004)); }

    // message thread
    void setLoop (LoopData* d, bool startNow)
    {
        pending.store (d);
        switchNow.store (startNow);
    }
    void play (double countInQuarters = 0.0) { countIn.store (countInQuarters); playRequest.store (true); }
    void stop()  { stopRequest.store (true); }
    bool isPlaying() const          { return playing.load(); }
    LoopData* current() const       { return active.load(); }
    LoopData* queued() const        { return pending.load(); }
    // The loop's clock at the start of the last rendered block, in quarter
    // notes (negative while counting in), for the metronome.
    double blockStartClock = 0.0;
    bool   blockClockRunning = false;
    double positionQuarters() const { return posQ.load(); }   // inside the loop
    std::atomic<double> tempo { 120.0 };
    std::atomic<bool> loopOn { true };
    std::atomic<float> gain { 0.8f };

    // audio thread: adds into out. hostQuarters >= 0 locks the phase to the host.
    void render (juce::AudioBuffer<float>& out, int numSamples, double hostQuarters = -1.0)
    {
        if (stopRequest.exchange (false))
        {
            if (playing.load()) { tailFrom = lastSrc; tailGain = 1.0f; tailData = active.load(); }
            playing.store (false);
        }
        if (playRequest.exchange (false))
        {
            if (pending.load() != nullptr && ! playing.load())
                active.store (pending.exchange (nullptr));
            if (active.load() != nullptr)
            {
                playing.store (true);
                quarters = -countIn.load();   // negative = counting in, silent
                sliceIndex = -1;
            }
        }
        else if (auto* p = pending.load(); p != nullptr && (! playing.load() || switchNow.load()))
        {
            active.store (pending.exchange (nullptr));
            if (switchNow.exchange (false) && playing.load()) { quarters = 0.0; sliceIndex = -1; }
        }

        const float g = gain.load();
        auto* data = active.load();
        const int nCh = out.getNumChannels();
        if (nCh == 0) return;

        blockStartClock = playing.load() ? (hostQuarters >= 0.0 ? hostQuarters : quarters) : 0.0;
        blockClockRunning = playing.load() && data != nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            float l = 0.0f, r = 0.0f;

            // fading tail from a stopped loop or the last slice
            if (tailData != nullptr && tailGain > 0.0f)
            {
                readAt (*tailData, tailFrom, l, r, tailGain);
                tailFrom += tailData->sampleRate / deviceRate;
                tailGain -= 1.0f / (float) fadeLen;
            }

            if (playing.load() && data != nullptr)
            {
                const double bpm = juce::jlimit (30.0, 300.0, tempo.load());
                const double len = data->info.lengthQuarters();
                double q = hostQuarters >= 0.0 ? hostQuarters + i * bpm / 60.0 / deviceRate : quarters;
                if (q < 0.0)   // count-in bar: the click plays, the loop waits
                {
                    quarters += bpm / 60.0 / deviceRate;
                    posQ.store (q);
                    out.addSample (0, i, l * g);
                    if (nCh > 1) out.addSample (1, i, r * g);
                    continue;
                }
                double local = std::fmod (q, len);
                if (local < 0) local += len;

                // bar switch for a queued loop
                if (auto* p = pending.load(); p != nullptr)
                {
                    const double qpb = data->info.quartersPerBar();
                    const double prevLocal = std::fmod (q - bpm / 60.0 / deviceRate, len);
                    if (std::floor (local / qpb) != std::floor ((prevLocal < 0 ? prevLocal + len : prevLocal) / qpb))
                    {
                        tailFrom = lastSrc; tailGain = 1.0f; tailData = data;
                        data = p; active.store (p); pending.store (nullptr);
                        quarters = 0.0; q = 0.0; local = 0.0; sliceIndex = -1;
                    }
                }

                // one-shot: stop at the end of the first pass
                if (! loopOn.load() && hostQuarters < 0.0 && q >= len)
                {
                    tailFrom = lastSrc; tailGain = 1.0f; tailData = data;
                    playing.store (false);
                }
                else
                {
                    const double slicesTotal = std::round (len * 4.0);
                    const int    nSrc = data->audio.getNumSamples();
                    const double srcPerSlice = nSrc / slicesTotal;
                    const int    k = juce::jlimit (0, (int) slicesTotal - 1, (int) std::floor (local * 4.0));
                    const double secondsIn = (local * 4.0 - k) * (60.0 / bpm) / 4.0;
                    const double offset = secondsIn * data->sampleRate;

                    if (k != sliceIndex)
                    {
                        // hand the old slice to the tail so the cut is a crossfade
                        if (sliceIndex >= 0) { tailFrom = lastSrc; tailGain = 1.0f; tailData = data; }
                        sliceIndex = k;
                        inGain = sliceIndexFresh ? 1.0f : 0.0f;
                        sliceIndexFresh = false;
                    }
                    const double src = k * srcPerSlice + offset;
                    float env = juce::jmin (1.0f, inGain);
                    inGain += 1.0f / (float) fadeLen;
                    // slower than the loop: past the slice end the next slice's
                    // attack would sound early, so fade out there
                    const double over = offset - srcPerSlice;
                    if (over > 0.0)
                        env *= (float) juce::jmax (0.0, 1.0 - over / (fadeLen * data->sampleRate / deviceRate));
                    if (env > 0.0f)
                        readAt (*data, src, l, r, env);
                    lastSrc = src;
                    posQ.store (local);
                    if (hostQuarters < 0.0)
                        quarters += bpm / 60.0 / deviceRate;
                }
            }

            out.addSample (0, i, l * g);
            if (nCh > 1) out.addSample (1, i, r * g);
        }
        if (! playing.load()) sliceIndexFresh = true;
    }

private:
    static void readAt (const LoopData& d, double pos, float& l, float& r, float env)
    {
        const int n = d.audio.getNumSamples();
        if (n <= 1) return;
        double p = std::fmod (pos, (double) n);
        if (p < 0) p += n;
        const int i0 = (int) p, i1 = (i0 + 1) % n;
        const float f = (float) (p - i0);
        auto* L = d.audio.getReadPointer (0);
        auto* R = d.audio.getReadPointer (d.audio.getNumChannels() > 1 ? 1 : 0);
        l += (L[i0] + (L[i1] - L[i0]) * f) * env;
        r += (R[i0] + (R[i1] - R[i0]) * f) * env;
    }

    double deviceRate = 44100.0;
    int fadeLen = 176;
    std::atomic<LoopData*> active { nullptr }, pending { nullptr };
    std::atomic<bool> playRequest { false }, stopRequest { false }, switchNow { false }, playing { false };
    std::atomic<double> posQ { 0.0 }, countIn { 0.0 };

    // audio thread only
    double quarters = 0.0;
    int sliceIndex = -1;
    bool sliceIndexFresh = true;
    float inGain = 1.0f;
    double lastSrc = 0.0;
    LoopData* tailData = nullptr;
    double tailFrom = 0.0;
    float tailGain = 0.0f;
};

//==============================================================================
// A click on every beat, the first of each bar higher. It follows whatever
// clock is running: the host, the loop (including its count-in), or its own.
class Metronome
{
public:
    void prepare (double rate) { deviceRate = rate; }
    std::atomic<bool>  on { false };
    std::atomic<float> gain { 0.7f };
    std::atomic<int>   beatsPerBar { 4 }, beatUnit { 4 };

    // startQ < -1e8 means "no outside clock": run our own at bpm.
    void render (juce::AudioBuffer<float>& out, int n, double startQ, double bpm)
    {
        const bool ownClock = startQ < -1.0e8;
        if (! on.load())
        {
            freeQ = 0.0; lastBeat = -1;
            if (env <= 0.0f) return;
        }
        const double perSample = juce::jlimit (30.0, 300.0, bpm) / 60.0 / deviceRate;
        const double beatLen = 4.0 / juce::jmax (1, beatUnit.load());          // in quarters
        const double barLen  = beatLen * juce::jmax (1, beatsPerBar.load());
        const float g = gain.load();
        for (int i = 0; i < n; ++i)
        {
            const double q = ownClock ? freeQ : startQ + i * perSample;
            if (on.load())
            {
                const auto beat = (juce::int64) std::floor (q / beatLen + 1.0e-9);
                if (beat != lastBeat)
                {
                    lastBeat = beat;
                    double inBar = std::fmod (q, barLen); if (inBar < 0) inBar += barLen;
                    accent = inBar < beatLen * 0.5;
                    env = 1.0f; phase = 0.0;
                }
            }
            if (env > 0.0f)
            {
                const double f = accent ? 1760.0 : 1180.0;
                const float s = (float) std::sin (phase) * env * env * (accent ? 0.9f : 0.6f) * g;
                phase += juce::MathConstants<double>::twoPi * f / deviceRate;
                env -= (float) (1.0 / (0.035 * deviceRate));
                for (int c = 0; c < out.getNumChannels(); ++c) out.addSample (c, i, s);
            }
            if (ownClock) freeQ += perSample;
        }
    }

private:
    double deviceRate = 44100.0, freeQ = 0.0, phase = 0.0;
    juce::int64 lastBeat = -1;
    float env = 0.0f;
    bool accent = false;
};

} // namespace ntx
