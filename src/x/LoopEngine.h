/*
  ==============================================================================
    Nebula Tide X - loop engine.

    A loop is a bar-length clip with a known tempo.

    At its own tempo a loop is simply read round and round: no slicing, no
    processing, the last sample runs straight into the first.

    At any other tempo (tempo lock, or a host) the Warper keeps every hit
    intact. Hits are found once, when the loop is decoded. Each one starts at
    its exact place in the new tempo and plays at its original speed and
    pitch; only the space between hits is lengthened or shortened, by short
    overlaps placed where the waveform lines up with itself, with the natural
    decay carried on. So nothing is cut into a grid and no gap is left.

    Threads: the message thread owns every LoopData and never frees one while
    the audio thread could still be reading it (see the retired list in
    NebulaTideXProcessor). The audio thread only reads, through atomics.
  ==============================================================================
*/
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "../BriefLock.h"
#include <atomic>
#include <limits>
#include <memory>
#include <vector>

namespace ntx
{

// What we know about a loop before decoding it.
struct LoopInfo
{
    juce::String name;
    double bpm = 120.0;         // beats per minute, exactly as the audio runs
    double tempoUnit = 1.0;     // the note that tempo counts, in quarters (1.5 = dotted quarter)
    int    bars = 2;
    int    beatsPerBar = 4;     // numerator
    int    beatUnit = 4;        // denominator
    juce::String key;           // "G", "D", or empty
    bool   isUser = false;
    bool   builtIn = false;
    juce::File file;            // user loops, or empty
    int    builtInIndex = -1;   // index into the compiled-in loops

    juce::String timeSigText() const { return juce::String (beatsPerBar) + "/" + juce::String (beatUnit); }
    // Positions are counted in the beats the tempo counts: quarter notes for
    // nearly every loop, dotted quarters for a few fast 6/8 ones.
    double beatsInBar() const        { return beatsPerBar * 4.0 / juce::jmax (1, beatUnit) / tempoUnit; }
    double lengthBeats() const       { return bars * beatsInBar(); }
    double clickBeats() const        { return 4.0 / juce::jmax (1, beatUnit) / tempoUnit; }
};

// Decoded audio, ready for the audio thread.
struct LoopData
{
    LoopInfo info;
    juce::AudioBuffer<float> audio;      // always stereo, exactly one pass of the loop
    double sampleRate = 44100.0;
    juce::Array<float> peaks;            // 0..1, for the waveform drawing
    juce::Array<float> mono;             // for finding where the waveform lines up
    struct Hit { int at; bool strong; };
    juce::Array<Hit> hits;               // where each hit begins, ascending; kept if already known
    // A tempo the person dialled in for this loop alone, 0 = its own.
    std::atomic<double> customBpm { 0.0 };

    // False until the hits are known. Its own tempo does not need them, so a
    // loop can already be playing while they are being found.
    std::atomic<bool> analysed { false };

    // Call once after filling `audio`.
    void prepare() { prepareSound(); analyse(); }
    void analyse()
    {
        if (hits.isEmpty()) findHits();      // by far the longest step
        analysed.store (true);
    }
    void prepareSound()
    {
        fitLength();
        smoothSeam();
        computePeaks();
        const int n = audio.getNumSamples();
        mono.resize (n);
        for (int i = 0; i < n; ++i) mono.setUnchecked (i, 0.5f * (audio.getSample (0, i) + audio.getSample (1, i)));
    }

    void computePeaks (int bins = 600)
    {
        peaks.clearQuick();
        const int n = audio.getNumSamples();
        if (n <= 0) return;
        for (int b = 0; b < bins; ++b)
        {
            const int s0 = (int) ((juce::int64) n * b / bins);
            const int s1 = juce::jlimit (s0 + 1, juce::jmax (s0 + 1, n), (int) ((juce::int64) n * (b + 1) / bins));
            float m = 0.0f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
                m = juce::jmax (m, audio.getMagnitude (c, s0, juce::jmin (s1, n) - s0));
            peaks.add (juce::jlimit (0.0f, 1.0f, m));
        }
    }

private:
    // A clip that runs past its last bar (a ringing tail, a little silence from
    // the export) would pause before coming round again. Keep whole bars only.
    void fitLength()
    {
        const int want = (int) std::llround (info.lengthBeats() * 60.0 / juce::jmax (1.0, info.bpm) * sampleRate);
        if (want > 64 && std::abs (want - audio.getNumSamples()) > 1)
            audio.setSize (audio.getNumChannels(), want, true, true, false);
    }

    // Some clips were cut mid-wave: ease the last millisecond and a half onto
    // the first sample so the join does not tick.
    void smoothSeam()
    {
        const int n = audio.getNumSamples(), len = juce::jmin (n / 4, (int) (sampleRate * 0.0015));
        if (len < 8) return;
        for (int c = 0; c < audio.getNumChannels(); ++c)
        {
            auto* x = audio.getWritePointer (c);
            const float step = x[0] - x[n - 1];
            if (std::abs (step) < 0.004f) continue;
            for (int i = 0; i < len; ++i)
            {
                const float t = (float) (i + 1) / (float) len;
                x[n - len + i] += step * t * t * (3.0f - 2.0f * t);
            }
        }
    }

    // Spectral flux: a hit is a sudden rise across many frequencies at once.
    void findHits()
    {
        hits.clearQuick();
        const int n = mono.size();
        constexpr int order = 10, size = 1 << order, hop = 256, half = size / 2;
        if (n < size * 2) return;
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) size), buf ((size_t) size * 2), last ((size_t) half, 0.0f), prev ((size_t) half, 0.0f), flux;
        for (int i = 0; i < size; ++i)
            win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
        float top = 1.0e-6f;
        for (float v : mono) top = juce::jmax (top, std::abs (v));
        const int frames = n / hop;
        // two frames early, so the rise into the first hit (round the join) is seen
        for (int f = -2; f < frames; ++f)
        {
            const int start = f * hop - half;
            for (int i = 0; i < size; ++i)
            {
                int at = (start + i) % n;
                if (at < 0) at += n;
                buf[(size_t) i] = mono.getUnchecked (at) / top * win[(size_t) i];
            }
            std::fill (buf.begin() + size, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            float sum = 0.0f;
            for (size_t k = 2; k < (size_t) half; ++k)
            {
                const float m = std::log1p (20.0f * buf[k]);
                sum += juce::jmax (0.0f, m - prev[k]);
                prev[k] = last[k];
                last[k] = m;
            }
            if (f >= 0) flux.push_back (sum / (float) half);
        }
        float most = 1.0e-6f;
        for (float v : flux) most = juce::jmax (most, v);

        for (int f = 0; f < frames; ++f)
        {
            auto at = [&] (int k) { return flux[(size_t) ((f + k + frames * 4) % frames)]; };
            const float v = at (0);
            bool peak = true;
            for (int k = -3; k <= 3 && peak; ++k)
                if (k != 0 && (at (k) > v || (k < 0 && at (k) == v))) peak = false;
            if (! peak) continue;
            float mean = 0.0f;
            for (int k = -10; k <= 10; ++k) mean += at (k) / 21.0f;
            if (v < mean * 1.35f + most * 0.035f) continue;

            // the moment the hit starts, to the sample: the loudest point of
            // the brightened signal near the frame, then back to its foot
            const int c = f * hop, reach = hop * 3, w = juce::jmax (8, (int) (sampleRate * 0.001));
            auto energy = [&] (int p)
            {
                float e = 0.0f;
                for (int i = 0; i < w; ++i)
                {
                    const int a = ((p + i) % n + n) % n, b = (a + n - 1) % n;
                    const float d = mono.getUnchecked (a) - 0.7f * mono.getUnchecked (b);
                    e += d * d;
                }
                return e;
            };
            float loud = 0.0f;
            int loudAt = c;
            for (int p = c - reach; p < c + reach; p += w / 2)
            {
                const float e = energy (p);
                if (e > loud) { loud = e; loudAt = p; }
            }
            int foot = loudAt;
            while (foot > c - reach && energy (foot) > loud * 0.06f) foot -= juce::jmax (1, w / 8);
            const int start = ((foot - (int) (sampleRate * 0.0015)) % n + n) % n;
            hits.add ({ start, v > most * 0.22f });
        }

        std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.at < b.at; });
        const int gap = (int) (sampleRate * 0.045);
        for (int i = hits.size(); --i > 0;)
            if (hits[i].at - hits[i - 1].at < gap)
            {
                hits.getReference (i - 1).strong = hits[i - 1].strong || hits[i].strong;
                hits.remove (i);
            }
        if (hits.size() > 1 && hits.getFirst().at + n - hits.getLast().at < gap) hits.removeLast();
    }
};

// "African Praise - Loop 07 - 135 BPM - 4-4" -> bpm 135, 4/4, name "African Praise - Loop 07"
inline LoopInfo parseLoopName (const juce::String& fileNameNoExt)
{
    LoopInfo info;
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
    return info;
}

// Works out how many whole bars the audio is, and from that the exact tempo it
// runs at (names round it, and a few are a beat per minute out). Without a
// tempo in the name it picks the bar count that lands closest to 100.
inline void fitBars (LoopInfo& info, double seconds, bool tempoKnown)
{
    seconds = juce::jmax (0.05, seconds);
    const double bar = info.beatsPerBar * 4.0 / juce::jmax (1, info.beatUnit);   // quarters
    if (tempoKnown)
    {
        const double beats = seconds * info.bpm / 60.0;
        auto whole = [] (double b) { return b >= 0.95 && std::abs (b - std::round (b)) < 0.05; };
        info.tempoUnit = 1.0;
        // In 6/8, 9/8 and 12/8 the tempo may count dotted quarters or eighths.
        if (! whole (beats / bar) && info.beatUnit == 8 && info.beatsPerBar % 3 == 0)
            for (double unit : { 1.5, 0.5 })
                if (whole (beats * unit / bar)) { info.tempoUnit = unit; break; }
        info.bars = juce::jmax (1, juce::roundToInt (beats * info.tempoUnit / bar));
        // Within a couple of percent the audio is right and the name is rounded.
        // Further out the clip carries extra; LoopData keeps whole bars of it.
        const double exact = info.lengthBeats() * 60.0 / seconds;
        if (std::abs (exact / info.bpm - 1.0) < 0.02) info.bpm = exact;
        return;
    }
    double best = 1.0e9;
    for (int bars : { 1, 2, 4, 8, 16 })
    {
        const double bpm = bars * bar * 60.0 / seconds;
        if (bpm < 60.0 || bpm > 180.0) continue;
        if (std::abs (bpm - 100.0) < best) { best = std::abs (bpm - 100.0); info.bars = bars; info.bpm = bpm; }
    }
    if (best > 1.0e8) { info.bars = 1; info.bpm = bar * 60.0 / seconds; }
}

//==============================================================================
// Clean reading between samples (a 16-point windowed sinc), so a 44.1 kHz loop
// keeps its top end on a 48 kHz interface. Reading on a whole sample returns
// that sample untouched.
class SincReader
{
public:
    static constexpr int taps = 16, phases = 512;

    void prepare (double cutoff)
    {
        const double pi = juce::MathConstants<double>::pi;
        table.resize ((size_t) ((phases + 1) * taps));
        for (int p = 0; p <= phases; ++p)
        {
            double sum = 0.0;
            for (int t = 0; t < taps; ++t)
            {
                const double x = t - (taps / 2 - 1) - (double) p / phases;
                const double a = pi * x * cutoff;
                const double s = std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a;
                const double u = x / (taps / 2);
                const double w = std::abs (u) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos (pi * u) + 0.08 * std::cos (2.0 * pi * u);
                table[(size_t) (p * taps + t)] = (float) (s * w);
                sum += s * w;
            }
            for (int t = 0; t < taps; ++t)
                table[(size_t) (p * taps + t)] /= (float) sum;
        }
    }

    // The audio repeats past its ends when circular, and is silent there otherwise.
    void read (const juce::AudioBuffer<float>& b, double pos, float& l, float& r, bool circular) const
    {
        l = r = 0.0f;
        const int n = b.getNumSamples();
        if (n < taps) return;
        const double whole = std::floor (pos);
        const double fr = (pos - whole) * phases;
        const int ph = juce::jlimit (0, phases - 1, (int) fr);
        const float mix = (float) (fr - ph);
        const float* a = &table[(size_t) (ph * taps)];
        const float* c = a + taps;
        auto i0 = (juce::int64) whole - (taps / 2 - 1);
        if (circular) { i0 %= n; if (i0 < 0) i0 += n; }
        const float* L = b.getReadPointer (0);
        const float* R = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
        for (int t = 0; t < taps; ++t)
        {
            auto i = i0 + t;
            if (i >= n) { if (! circular) break; i -= n; }
            if (i < 0) continue;
            const float w = a[t] + (c[t] - a[t]) * mix;
            l += L[i] * w;
            r += R[i] * w;
        }
    }

private:
    std::vector<float> table;
};

//==============================================================================
// Reads one loop so that it is always where the beat clock says it should be.
class Warper
{
public:
    void start (const LoopData* d, double at, bool softly)
    {
        data = d; pos = at; gain = 1.0f; gainStep = 0.0f; fade = 0; releasing = 0; alike = 0.0f;
        level = softly ? 0.0f : 1.0f;
        native = false;
        locate (at);
    }
    void release (int samples)
    {
        if (data != nullptr && releasing == 0) releasing = releaseLen = juce::jmax (1, samples);
    }
    const LoopData* source() const { return data; }

    // `ideal` is where the clock wants to be, in source samples, not wrapped.
    // `speed` is the playing tempo over the loop's own tempo.
    void next (const SincReader& reader, double ideal, double speed, double perSample, float& l, float& r)
    {
        if (data == nullptr) return;
        if (releasing == 0)
        {
            const double sr = data->sampleRate;
            if (std::abs (pos - ideal) > sr * 0.2)          // the host jumped
            {
                splice (ideal, 0.005);
                locate (ideal);
            }
            if (std::abs (speed - 1.0) < 1.0e-5 || ! data->analysed.load())
            {
                // its own tempo: ride the clock exactly
                if (! native && fade == 0)
                {
                    if (std::abs (pos - ideal) > 0.01) splice (ideal, 0.008);
                    native = true;
                }
                if (native) pos = ideal;
            }
            else
            {
                if (native) { native = false; locate (ideal); }
                warp (ideal, speed, perSample, sr);
            }
        }

        float a = 0.0f, b = 0.0f;
        if (gain > 0.0f)
        {
            reader.read (data->audio, pos, a, b, true);
            a *= gain; b *= gain;
            gain = juce::jmin (1.0f, gain + gainStep);
        }
        if (fade > 0)
        {
            float oa = 0.0f, ob = 0.0f;
            reader.read (data->audio, oldPos, oa, ob, true);
            const float t = 1.0f - (float) fade / (float) fadeLen;
            const float in = t * t * (3.0f - 2.0f * t), out = 1.0f - in;
            // hold the level steady whether or not the two sides line up
            const float norm = 1.0f / std::sqrt (juce::jmax (0.25f, in * in + out * out + 2.0f * alike * in * out));
            a = (a * in + oa * oldGain * out) * norm;
            b = (b * in + ob * oldGain * out) * norm;
            oldPos += perSample;
            --fade;
        }
        pos += perSample;
        if (level < 1.0f) { level = juce::jmin (1.0f, level + 1.0f / 64.0f); a *= level; b *= level; }
        if (releasing > 0)
        {
            const float g = (float) releasing / (float) releaseLen;
            a *= g; b *= g;
            if (--releasing == 0) data = nullptr;
        }
        l += a; r += b;
    }

private:
    // the hits either side of a position, unwrapped
    void locate (double at)
    {
        lastHit = -1.0e18; nextHit = 1.0e18; nextStrong = false;
        const double n = data->audio.getNumSamples();
        const double base = std::floor (at / n) * n;
        for (int lap = -1; lap <= 1; ++lap)
            if (data->analysed.load()) for (const auto& h : data->hits)
            {
                const double p = base + lap * n + h.at;
                if (p <= at) lastHit = juce::jmax (lastHit, p);
                else if (p < nextHit) { nextHit = p; nextStrong = h.strong; }
            }
    }

    // crossfades from where we are to somewhere else
    void splice (double to, double seconds, float newGain = 1.0f, float likeness = 0.0f)
    {
        oldPos = pos; oldGain = gain;
        pos = to; gain = newGain; alike = likeness; gainStep = 0.0f;
        fadeLen = fade = juce::jmax (8, (int) (seconds * data->sampleRate));
    }

    void warp (double ideal, double speed, double perSample, double sr)
    {
        if (ideal >= nextHit)
        {
            // the hit lands now, whatever was going on before it
            const bool strong = nextStrong;
            if (std::abs (pos - ideal) > sr * 0.0004 || gain < 0.98f)
                splice (std::floor (ideal + 0.5), strong ? 0.0016 : 0.004);   // on a whole sample, so the attack is untouched
            locate (ideal);
            return;
        }
        if (fade > 0) return;
        const double xf = sr * 0.010;
        if (speed < 1.0)
        {
            // Slower: we run ahead. Before spilling into the next hit, or once
            // 30 ms early, step back to where the waveform matches.
            const double room = nextHit - pos;
            if (room > xf + perSample && pos - ideal < sr * 0.030) return;
            const double longest = juce::jmin (sr * 0.070, pos - (lastHit + sr * 0.012));   // never replay the hit itself
            if (room < xf * 0.5 || longest < sr * 0.006) { dieAway(); return; }
            // far enough back that the overlap is over before the hit comes near again
            step (-1, juce::jmin (longest, sr * 0.012), longest, juce::jmin (xf, room - 1.0), sr);
        }
        else
        {
            // Faster: we fall behind. Skip ahead in the decay, not in the hit.
            const double behind = ideal - pos;
            if (behind < sr * 0.030 || pos < lastHit + sr * 0.040) return;
            const double longest = juce::jmin (behind + sr * 0.015, nextHit - xf - pos);
            if (longest < sr * 0.010) return;
            step (+1, sr * 0.010, longest, xf, sr);
        }
    }

    // nothing left to lengthen: silence until the hit
    void dieAway() { if (gain > 0.0f) splice (pos, 0.004, 0.0f); }

    // moves by the distance, within the range, where both sides look most alike
    void step (int dir, double shortest, double longest, double window, double sr)
    {
        const int n = data->mono.size(), w = juce::jmax (32, (int) window);
        const float* x = data->mono.begin();
        auto wrap = [n] (double p) { auto i = (juce::int64) std::floor (p) % n; return (int) (i < 0 ? i + n : i); };
        const int here = wrap (pos);
        float ratio = 1.0f;
        auto compare = [&] (int dist, int stride)
        {
            int a = here, b = wrap (pos + dir * dist);
            float ab = 0.0f, aa = 1.0e-9f, bb = 1.0e-9f;
            for (int i = 0; i < w; i += stride)
            {
                const float p = x[a], q = x[b];
                ab += p * q; aa += p * p; bb += q * q;
                a += stride; if (a >= n) a -= n;
                b += stride; if (b >= n) b -= n;
            }
            ratio = std::sqrt (aa / bb);
            return ab / std::sqrt (aa * bb);
        };
        const int lo = (int) shortest, hi = juce::jmax (lo + 1, (int) longest);
        float best = -9.0f;
        int rough = hi;
        for (int d = lo; d <= hi; d += 3)
        {
            const float s = compare (d, 4) + 0.12f * (float) d / (float) hi;   // longer steps mean fewer of them
            if (s > best) { best = s; rough = d; }
        }
        float c = -9.0f, level2 = 1.0f;
        int at = rough;
        for (int d = juce::jmax (lo, rough - 2); d <= juce::jmin (hi, rough + 2); ++d)
        {
            const float s = compare (d, 1);
            if (s > c) { c = s; at = d; level2 = ratio; }
        }
        // stepping back into a decay would make it swell again: carry the level on
        const float g = dir < 0 ? juce::jlimit (0.0f, 1.0f, gain * level2) : gain;
        splice (pos + dir * at, window / sr, g, juce::jlimit (0.0f, 1.0f, c));
        // and hand back to the recording's own level by the time it moves on
        gainStep = dir < 0 ? (1.0f - g) / (float) at : 0.0f;
    }

    const LoopData* data = nullptr;
    double pos = 0.0, oldPos = 0.0, lastHit = 0.0, nextHit = 0.0;
    float gain = 1.0f, gainStep = 0.0f, oldGain = 1.0f, alike = 0.0f, level = 1.0f;
    int fade = 0, fadeLen = 1, releasing = 0, releaseLen = 1;
    bool nextStrong = false, native = false;
};

//==============================================================================
// Plays one loop at a time and changes loop on the next bar.
class LoopPlayer
{
public:
    void prepare (double rate, int maxBlock)
    {
        deviceRate = rate;
        full.prepare (1.0);
        down.prepare (0.9);
        clock.resize ((size_t) juce::jmax (64, maxBlock));
    }

    // message thread
    void queue (LoopData* d)                 { pending.store (d); }   // next bar, or at once when stopped
    // hostAnchor: the host's beat the loop begins on. 0 keeps it on the host's own bars.
    void play (double countInBeats = 0.0, double hostAnchor = 0.0) { anchor.store (hostAnchor); countIn.store (countInBeats); stopRequest.store (false); playRequest.store (true); }
    void stop()                              { playRequest.store (false); stopRequest.store (true); }
    bool isPlaying() const                   { return ! stopRequest.load() && (playing.load() || playRequest.load()); }
    LoopData* current() const                { return active.load(); }
    LoopData* queued() const                 { return pending.load(); }
    double position() const                  { return posBeats.load(); }   // inside the loop, in beats; negative = counting in

    // Audio thread, between two calls to render: this loop, from its first beat, now.
    void startNow (LoopData* d, double hostAnchor)
    {
        if (playing.load()) halt();
        pending.store (nullptr);
        active.store (d);
        play (0.0, hostAnchor);
    }
    LoopData* sounding() const               { return playing.load() && begun ? active.load() : nullptr; }    // audio thread
    int startedAt = -1;                      // audio thread: where in the block a loop began, for whoever wants to know; they set it back

    std::atomic<double> lockedBpm { 0.0 };   // 0 = every loop at its own tempo
    std::atomic<bool>   loopOn { true };

    // The beat clock for each sample of the last block, for the click and for
    // launching sounds on the beat. Only meaningful while running.
    const double* clockData() const          { return clock.data(); }
    bool clockRunning() const                { return ran; }

    static double tempoOf (const LoopData& d, double locked)
    {
        const double own = d.customBpm.load();
        return juce::jlimit (20.0, 400.0, locked > 0.0 ? locked : (own > 0.0 ? own : d.info.bpm));
    }

    // Audio thread: adds into out. hostBeats > -1e8 follows the host's position.
    // A block can be done in pieces: offset is where in it this one begins.
    void render (juce::AudioBuffer<float>& out, int numSamples, double hostBeats = -1.0e9, int offset = 0)
    {
        if ((int) clock.size() < offset + numSamples) clock.resize ((size_t) (offset + numSamples));
        const bool host = hostBeats > -1.0e8;
        if (stopRequest.exchange (false) && playing.load()) halt();
        if (playRequest.load() && playing.load()) halt();       // stopped and started again within one block

        if (playRequest.exchange (false) && ! playing.load())
        {
            if (auto* p = pending.exchange (nullptr)) active.store (p);
            if (active.load() != nullptr)
            {
                setClock (-countIn.load());
                begun = false;
                playing.store (true);
            }
        }
        else if (! playing.load())
            if (auto* p = pending.exchange (nullptr)) active.store (p);

        auto* d = active.load();
        ran = playing.load() && d != nullptr;
        const double locked = lockedBpm.load();
        double bpm = d != nullptr ? tempoOf (*d, locked) : 120.0;
        float* L = out.getWritePointer (0);
        float* R = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            float l = 0.0f, r = 0.0f;
            if (d != nullptr && playing.load())
            {
                const double perTick = bpm / 60.0 / deviceRate;
                if (perTick != tick) { setClock (origin + (double) ticks * tick); tick = perTick; }
                double b = host ? hostBeats - anchor.load() + i * perTick : origin + (double) ticks * tick;
                if (begun)
                    if (auto* p = pending.load(); p != nullptr)
                    {
                        const double bar = d->info.beatsInBar(), before = b - perTick;
                        if (std::floor ((b + 1.0e-7) / bar) != std::floor ((before + 1.0e-7) / bar))
                        {
                            pending.compare_exchange_strong (p, nullptr);
                            voice().release ((int) (deviceRate * 0.006));
                            which ^= 1;
                            d = p; active.store (d);
                            bpm = tempoOf (*d, locked);
                            begun = false;
                            if (! host) { setClock (0.0); tick = bpm / 60.0 / deviceRate; b = 0.0; }
                        }
                    }

                const double len = d->info.lengthBeats();
                clock[(size_t) (offset + i)] = b;
                if (b < 0.0 && ! host)
                    posBeats.store (b);                       // counting in: only the click
                else if (! loopOn.load() && ! host && b >= len)
                    halt();
                else
                {
                    const double n = d->audio.getNumSamples();
                    const double ideal = b / len * n;
                    const double perSample = d->sampleRate / deviceRate;
                    if (! begun)
                    {
                        voice().start (d, ideal, std::abs (std::fmod (ideal, n)) > 2.0);
                        begun = true;
                        startedAt = offset + i;
                    }
                    voice().next (perSample > 1.001 ? down : full, ideal, bpm / d->info.bpm, perSample, l, r);
                    double in = std::fmod (b, len);
                    if (in < 0.0) in += len;
                    posBeats.store (in);
                }
                if (host) setClock (b + perTick);   // carry on from here if the host stops
                else ++ticks;
            }
            else clock[(size_t) (offset + i)] = offset + i > 0 ? clock[(size_t) (offset + i) - 1] : 0.0;

            // whatever was stopped or replaced, dying away
            for (auto& v : voices)
                if (v.source() != nullptr && (&v != &voice() || ! playing.load()))
                {
                    const double step = v.source()->sampleRate / deviceRate;
                    v.next (step > 1.001 ? down : full, 0.0, 1.0, step, l, r);
                }

            L[i] += l;
            if (R != nullptr) R[i] += r;
        }
    }

private:
    Warper& voice() { return voices[which]; }
    void halt()
    {
        voice().release ((int) (deviceRate * 0.012));
        which ^= 1;
        begun = false;
        playing.store (false);
        posBeats.store (0.0);
    }

    double deviceRate = 44100.0;
    SincReader full, down;
    std::vector<double> clock;
    std::atomic<LoopData*> active { nullptr }, pending { nullptr };
    std::atomic<bool> playRequest { false }, stopRequest { false }, playing { false };
    std::atomic<double> posBeats { 0.0 }, countIn { 0.0 }, anchor { 0.0 };

    // audio thread only
    Warper voices[2];
    int which = 0;
    // Counted from an origin rather than added up, so it cannot drift.
    double origin = 0.0, tick = 0.0;
    juce::int64 ticks = 0;
    void setClock (double beats) { origin = beats; ticks = 0; }
    bool begun = false, ran = false;
};

//==============================================================================
// A click on every beat, the first of each bar higher. It follows the loop's
// clock, the host's, or its own when nothing else is running.
class Metronome
{
public:
    void prepare (double rate) { deviceRate = rate; }
    std::atomic<bool> on { false };
    std::atomic<double> beat { 1.0 }, bar { 4.0 };   // lengths, in tempo beats

    // clock: one position per sample, or nullptr to run free at bpm
    void render (juce::AudioBuffer<float>& out, int n, const double* clock, double bpm)
    {
        const bool wanted = on.load();
        const bool playing = wanted || (clock != nullptr && n > 0 && clock[0] < 0.0);   // always heard counting in
        if (! playing)
        {
            own = 0.0; last = none;
            if (env <= 0.0f) return;
        }
        if (clock != nullptr) own = 0.0;
        const double step = juce::jlimit (20.0, 400.0, bpm) / 60.0 / deviceRate;
        const double beatLen = juce::jmax (0.01, beat.load()), barLen = juce::jmax (0.01, bar.load());
        for (int i = 0; i < n; ++i)
        {
            const double q = clock != nullptr ? clock[i] : own;
            if (playing)
            {
                const auto now = (juce::int64) std::floor (q / beatLen + 1.0e-6);
                if ((now != last || q < before - beatLen * 0.5) && (wanted || q < 0.0))
                {
                    last = now;
                    double in = std::fmod (q + 1.0e-6 * beatLen, barLen);
                    if (in < 0) in += barLen;
                    accent = in < beatLen * 0.5;
                    env = 1.0f; phase = 0.0;
                }
                before = q;
            }
            if (env > 0.0f)
            {
                const float s = (float) std::sin (phase) * env * env * (accent ? 0.9f : 0.6f);
                phase += juce::MathConstants<double>::twoPi * (accent ? 1760.0 : 1180.0) / deviceRate;
                env -= (float) (1.0 / (0.035 * deviceRate));
                for (int c = 0; c < out.getNumChannels(); ++c) out.addSample (c, i, s);
            }
            if (clock == nullptr) own += step;
        }
    }

private:
    static constexpr juce::int64 none = (std::numeric_limits<juce::int64>::min)();
    double deviceRate = 44100.0, own = 0.0, phase = 0.0, before = 0.0;
    juce::int64 last = none;
    float env = 0.0f;
    bool accent = false;
};

//==============================================================================
// Risers, drops, impacts: several can ring at once, and each can wait for the
// next beat or bar of whatever is playing.
class OneShots
{
public:
    enum Launch { now = 0, onBeat, onBar };
    static constexpr int maxVoices = 20, mostAtOnce = 12;       // the rest are for sounds being replaced
    static constexpr float idle = -1.0f, waiting = -2.0f;
    struct Sound { juce::AudioBuffer<float> audio; double sampleRate = 44100.0; };

    void prepare (double rate) { deviceRate = rate; full.prepare (1.0); down.prepare (0.9); }

    // message thread
    void trigger (int id, const Sound* s, bool loop, int launch, float level = 1.0f)
    {
        if (s == nullptr || s->audio.getNumSamples() == 0) return;
        const juce::SpinLock::ScopedLockType sl (lock);
        Voice *pick = nullptr, *oldest = nullptr;
        int busy = 0;
        for (auto& v : voices)
        {
            if (v.sound == nullptr) { if (pick == nullptr) pick = &v; continue; }
            if (v.fadeStep > 0.0f) continue;
            ++busy;
            if (oldest == nullptr || v.pos > oldest->pos) oldest = &v;
        }
        if (busy >= mostAtOnce && oldest != nullptr)           // too many: the one furthest along bows out
            oldest->fadeStep = 1.0f / (float) juce::jmax (1.0, 0.02 * deviceRate);
        if (pick == nullptr)
            for (auto& v : voices) if (pick == nullptr || v.gain < pick->gain || (v.gain == pick->gain && v.pos > pick->pos)) pick = &v;
        *pick = Voice();
        pick->id = id; pick->sound = s; pick->loop = loop; pick->wait = launch; pick->level = level;
    }
    void stop (int id, double seconds = 0.06)                  // id < 0 stops them all
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto& v : voices)
            if (v.sound != nullptr && (id < 0 || v.id == id) && v.fadeStep == 0.0f)
            {
                if (v.wait != now) v = Voice();
                else v.fadeStep = 1.0f / (float) juce::jmax (1.0, seconds * deviceRate);
            }
    }
    // 0..1 while sounding, or idle, or waiting for the beat
    float progress (int id) const
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        float p = idle;
        for (auto& v : voices)
            if (v.sound != nullptr && v.id == id && v.fadeStep == 0.0f)
            {
                if (v.wait == now) p = juce::jmax (p, (float) (v.pos / v.sound->audio.getNumSamples()));
                else if (p < 0.0f) p = waiting;
            }
        return p;
    }
    bool uses (const Sound* s) const
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto& v : voices) if (v.sound == s) return true;
        return false;
    }

    // Audio thread: adds into out. clock as for the metronome; without one,
    // anything waiting goes straight away.
    // offset: where in the block this piece begins, only used to say when a sound began.
    struct Began { int id, at; };
    Began began[16]; int numBegan = 0;                          // audio thread; whoever reads them sets the number back
    void render (juce::AudioBuffer<float>& out, int n, const double* clock, double beatLen, double barLen, int offset = 0)
    {
        const BriefLock sl (lock);
        if (! sl.held) return;
        for (auto& v : voices)
        {
            if (v.sound == nullptr) continue;
            const double step = v.sound->sampleRate / deviceRate;
            const int len = v.sound->audio.getNumSamples();
            const auto& reader = step > 1.001 ? down : full;
            for (int i = 0; i < n; ++i)
            {
                if (v.wait != now)
                {
                    if (clock != nullptr)
                    {
                        const double unit = v.wait == onBar ? barLen : beatLen;
                        const double at = std::floor (clock[i] / unit + 1.0e-6);
                        const bool first = ! v.seen, same = at == v.unitAt;
                        v.unitAt = at; v.seen = true;
                        if (first || same) continue;
                    }
                    v.wait = now;
                }
                float l = 0.0f, r = 0.0f;
                if (! v.told) { v.told = true; if (numBegan < 16) began[numBegan++] = { v.id, offset + i }; }
                reader.read (v.sound->audio, v.pos, l, r, v.loop);
                if (v.fadeStep > 0.0f && (v.gain -= v.fadeStep) <= 0.0f) { v = Voice(); break; }
                out.addSample (0, i, l * v.gain * v.level);
                if (out.getNumChannels() > 1) out.addSample (1, i, r * v.gain * v.level);
                v.pos += step;
                if (v.pos >= len)
                {
                    if (v.loop) v.pos -= len;
                    else { v = Voice(); break; }
                }
            }
        }
    }

private:
    struct Voice
    {
        int id = -1;
        const Sound* sound = nullptr;
        double pos = 0.0, unitAt = 0.0;
        float gain = 1.0f, fadeStep = 0.0f, level = 1.0f;
        bool loop = false, seen = false, told = false;
        int wait = 0;
    };
    Voice voices[maxVoices];
    mutable juce::SpinLock lock;
    double deviceRate = 44100.0;
    SincReader full, down;
};

//==============================================================================
// The last thing before the interface. Pads, a loop and a drop together can go
// past full scale, which a converter turns into a crackle. This turns the pair
// down just enough, at once, and lets it back up over a moment. Below full
// scale it does nothing at all, and it adds no delay.
class Ceiling
{
public:
    void prepare (double rate) { up = (float) std::exp (-1.0 / (0.12 * rate)); gain = 1.0f; }
    void process (float* l, float* r, int n)
    {
        constexpr float top = 0.985f;
        for (int i = 0; i < n; ++i)
        {
            const float a = juce::jmax (std::abs (l[i]), std::abs (r[i]));
            const float want = a > top ? top / a : 1.0f;
            gain = want < gain ? want : juce::jmin (want, 1.0f - (1.0f - gain) * up);
            if (gain > 0.99999f) { gain = 1.0f; continue; }
            l[i] *= gain; r[i] *= gain;
        }
    }
private:
    float gain = 1.0f, up = 0.999f;
};

} // namespace ntx
