// Nebula Tide X - offline checks for the loop engine, run on the real loops.
//
// Build:  cmake --build build-x --config Release --target NebulaXTest
// Run:    build-x/NebulaXTest_artefacts/Release/NebulaXTest.exe [folder for listening copies]
//
// It measures what a listener would notice: a break where the loop comes
// round, a hole between hits, hits that arrive early or late or lose their
// attack. Give it a folder and it also writes stretched examples to listen to.

#include "../../src/x/LoopEngine.h"
#include <iostream>

static int failures = 0;

static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << what;
    if (detail.isNotEmpty()) std::cout << "   [" << detail << "]";
    std::cout << std::endl;
    if (! ok) ++failures;
}

static std::unique_ptr<ntx::LoopData> load (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return {};
    auto d = std::make_unique<ntx::LoopData>();
    d->info = ntx::parseLoopName (f.getFileNameWithoutExtension());
    ntx::fitBars (d->info, (double) r->lengthInSamples / r->sampleRate, true);
    d->audio.setSize (2, (int) r->lengthInSamples);
    r->read (&d->audio, 0, (int) r->lengthInSamples, 0, true, true);
    d->sampleRate = r->sampleRate;
    d->prepare();
    return d;
}

static juce::AudioBuffer<float> play (ntx::LoopData& d, double rate, double seconds, double lockedBpm)
{
    ntx::LoopPlayer p;
    p.prepare (rate, 512);
    p.lockedBpm.store (lockedBpm);
    p.queue (&d);
    p.play();
    juce::AudioBuffer<float> out (2, (int) (seconds * rate));
    out.clear();
    for (int at = 0; at < out.getNumSamples();)
    {
        const int n = juce::jmin (441, out.getNumSamples() - at);
        juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, at, n);
        p.render (part, n);
        at += n;
    }
    return out;
}

static float rms (const juce::AudioBuffer<float>& b, double from, double len)
{
    const int n = b.getNumSamples(), s = juce::jlimit (0, n - 1, (int) from), e = juce::jlimit (s + 1, n, (int) (from + len));
    return std::sqrt (0.5f * (juce::square (b.getRMSLevel (0, s, e - s)) + juce::square (b.getRMSLevel (1, s, e - s))));
}

static void write (const juce::AudioBuffer<float>& b, double rate, const juce::File& f)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    if (auto os = f.createOutputStream())
        if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (os.get(), rate, 2, 24, {}, 0) })
        {
            os.release();
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
}

int main (int argc, char** argv)
{
    const juce::File out = argc > 1 ? juce::File (juce::CharPointer_UTF8 (argv[1])) : juce::File();
    auto files = juce::File (NEBULA_REPO_DIR).getChildFile ("loops").findChildFiles (juce::File::findFiles, false, "*.wav");
    files.sort();
    std::cout << "Nebula Tide X loop engine, " << files.size() << " loops" << std::endl;
    check (files.size() > 0, "found the loops");

    double worstNative = 0.0, worstSeam = 0.0, worstHole = 0.0, worstLate = 0.0, attackSum = 0.0, levelWorst = 0.0;
    juce::String nativeAt, seamAt, holeAt, lateAt, levelAt;
    int wrongLength = 0, hitsSeen = 0, holes = 0, attacks = 0, weakAttacks = 0;

    for (auto& f : files)
    {
        auto d = load (f);
        if (d == nullptr) { check (false, "reads " + f.getFileName()); continue; }
        const int n = d->audio.getNumSamples();
        const double loopSecs = n / d->sampleRate;
        const auto named = ntx::parseLoopName (f.getFileNameWithoutExtension()).bpm;
        if (std::abs (d->info.lengthBeats() * 60.0 / d->info.bpm * d->sampleRate - n) > 1.5 || std::abs (d->info.bpm - named) > 1.6)
        { ++wrongLength; std::cout << "        length: " << f.getFileName() << " " << d->info.bpm << std::endl; }
        hitsSeen += d->hits.size();

        // 1. its own tempo: two and a bit passes must be the file itself, round and round
        {
            auto b = play (*d, d->sampleRate, loopSecs * 2.2, 0.0);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double e = std::abs (b.getSample (0, i) - d->audio.getSample (0, i % n));
                if (e > worstNative) { worstNative = e; nativeAt = f.getFileName() + " @" + juce::String (i); }
            }
            const double step = std::abs (b.getSample (0, n) - b.getSample (0, n - 1));
            if (step > worstSeam) { worstSeam = step; seamAt = f.getFileName(); }
        }

        // 2. stretched: hits on time, with their attack, and nothing missing between
        for (double speed : { 0.80, 0.92, 1.08, 1.25 })
        {
            const double bpm = d->info.bpm * speed;
            auto b = play (*d, d->sampleRate, loopSecs / speed * 1.5, bpm);
            const double w = d->sampleRate * 0.020;
            const float whole = rms (d->audio, 0, n);

            // level in each 20 ms window against the same moment of the original
            int bad = 0, seen = 0;
            for (double at = 0; at + w < n; at += w)
            {
                float lo = 9.0f;
                for (double o = -1.0; o <= 1.0; o += 0.5) lo = juce::jmin (lo, rms (d->audio, juce::jmax (0.0, at + o * w * 1.5), w));
                if (lo < whole * 0.10f) continue;
                ++seen;
                if (rms (b, at / speed, w) < lo * 0.18f) ++bad;
            }
            const double hole = seen > 0 ? 100.0 * bad / seen : 0.0;
            holes += bad;
            if (hole > worstHole) { worstHole = hole; holeAt = f.getFileName() + " x" + juce::String (speed); }

            for (const auto& h : d->hits)
            {
                if (! h.strong) continue;
                // the attack: 1..25 ms into the hit must match the original closely
                const int len = (int) (d->sampleRate * 0.022);
                const int src = h.at + (int) (d->sampleRate * 0.003);
                if (src + len >= n) continue;
                const double dst = h.at / speed + d->sampleRate * 0.003;
                double bestC = -1.0; int bestLag = 0;
                for (int lag = -40; lag <= 40; ++lag)
                {
                    double ab = 0, aa = 1e-12, bb = 1e-12;
                    for (int i = 0; i < len; i += 2)
                    {
                        const int k = (int) std::llround (dst) + lag + i;
                        if (k < 0 || k >= b.getNumSamples()) continue;
                        const double p = d->audio.getSample (0, src + i), q = b.getSample (0, k);
                        ab += p * q; aa += p * p; bb += q * q;
                    }
                    const double c = ab / std::sqrt (aa * bb);
                    if (c > bestC) { bestC = c; bestLag = lag; }
                }
                ++attacks; attackSum += bestC;
                if (bestC < 0.9) ++weakAttacks;
                else if (std::abs (bestLag) / d->sampleRate * 1000.0 > worstLate)
                { worstLate = std::abs (bestLag) / d->sampleRate * 1000.0; lateAt = f.getFileName() + " x" + juce::String (speed); }
            }
            const double diff = std::abs (juce::Decibels::gainToDecibels (rms (b, 0, n / speed) / whole));
            if (diff > levelWorst) { levelWorst = diff; levelAt = f.getFileName() + " x" + juce::String (speed); }
        }
    }
    std::cout << "  " << hitsSeen << " hits found, " << attacks << " attacks compared" << std::endl;
    check (wrongLength == 0, "every loop is whole bars at its own tempo", juce::String (wrongLength) + " wrong");
    check (worstNative < 1.0e-4, "own tempo plays the file untouched, round and round", juce::String (worstNative, 7) + " " + nativeAt);
    check (worstSeam < 0.06, "no jump where the loop comes round", juce::String (worstSeam, 4) + " " + seamAt);
    check (worstHole < 2.0, "no holes when stretched", juce::String (worstHole, 2) + "% worst, " + juce::String (holes) + " in all, " + holeAt);
    check (worstLate < 0.6, "hits land on time when stretched", juce::String (worstLate, 3) + " ms " + lateAt);
    check (weakAttacks < attacks / 50, "hits keep their attack", juce::String (weakAttacks) + " of " + juce::String (attacks) + " changed, average likeness " + juce::String (attackSum / juce::jmax (1, attacks), 4));
    check (levelWorst < 1.5, "level holds when stretched", juce::String (levelWorst, 2) + " dB " + levelAt);

    // 3. a change of loop waits for the bar, then starts at its first sample at its own tempo
    if (files.size() > 2)
    {
        auto a = load (files[0]), c = load (files[files.size() - 1]);
        const double sr = a->sampleRate;
        ntx::LoopPlayer p;
        ntx::Metronome m;
        p.prepare (sr, 300); m.prepare (sr); m.on.store (true);
        p.queue (a.get()); p.play();
        const double bar = a->info.beatsInBar() * 60.0 / a->info.bpm * sr;
        juce::AudioBuffer<float> b (2, (int) (bar * 2.0)), click (2, b.getNumSamples());
        b.clear(); click.clear();
        for (int at = 0; at < b.getNumSamples(); at += 300)
        {
            const int n = juce::jmin (300, b.getNumSamples() - at);
            if (at > bar * 0.4 && at < bar * 0.4 + 301) p.queue (c.get());
            juce::AudioBuffer<float> x (b.getArrayOfWritePointers(), 2, at, n), y (click.getArrayOfWritePointers(), 2, at, n);
            p.render (x, n);
            auto& i = p.current()->info;
            m.beat.store (i.clickBeats()); m.bar.store (i.beatsInBar());
            m.render (y, n, p.clockData(), 120.0);
        }
        const int start = (int) std::llround (bar);
        double worst = 1.0;
        for (int shift = -2; shift <= 2; ++shift)
        {
            double e = 0.0;
            for (int i = 600; i < 4000; ++i) e = juce::jmax (e, (double) std::abs (b.getSample (0, start + shift + i) - c->audio.getSample (0, i)));
            worst = juce::jmin (worst, e);
        }
        check (worst < 1.0e-3, "a queued loop starts on the bar, from its top", juce::String (worst, 6));
        int starts = 0; bool quiet = true;
        for (int i = 0; i < start + (int) (sr * 0.1); ++i)
        {
            const bool on = click.getMagnitude (0, juce::jmax (0, i - 100), 100) > 0.02f;
            if (on && quiet) ++starts;
            quiet = ! on;
        }
        const int want = (int) std::lround (a->info.beatsInBar() / a->info.clickBeats()) + 1;
        check (starts == want, "one click per beat across the change", juce::String (starts) + " of " + juce::String (want));
    }

    // 4. one-shots wait for the bar
    {
        ntx::OneShots s; s.prepare (44100.0);
        ntx::OneShots::Sound snd; snd.audio.setSize (2, 1000); for (int i = 0; i < 1000; ++i) { snd.audio.setSample (0, i, 1.0f); snd.audio.setSample (1, i, 1.0f); }
        s.trigger (3, &snd, false, ntx::OneShots::onBar);
        std::vector<double> clock (4000);
        for (int i = 0; i < 4000; ++i) clock[(size_t) i] = 3.0 + i / 2000.0;
        juce::AudioBuffer<float> b (2, 4000); b.clear();
        check (s.progress (3) == ntx::OneShots::waiting, "a sound set to the bar waits");
        s.render (b, 4000, clock.data(), 1.0, 4.0);
        check (b.getMagnitude (0, 0, 1980) < 1.0e-6f && b.getSample (0, 2100) > 0.9f, "and starts on it");
        check (s.progress (3) == ntx::OneShots::idle, "and ends by itself");
    }

    if (out != juce::File() && out.createDirectory())
        for (auto& f : files)
            for (const char* pick : { "African Praise - Loop 07", "Reggae - Mma Mma", "Slow Worship - Loop 01", "Contemporary Praise - Friend Of God" })
                if (f.getFileName().startsWith (pick))
                {
                    auto d = load (f);
                    const double secs = d->audio.getNumSamples() / d->sampleRate;
                    write (play (*d, d->sampleRate, secs * 2.0, 0.0), d->sampleRate, out.getChildFile (juce::String (pick) + " (own tempo, twice round).wav"));
                    for (double s : { 0.85, 1.15 })
                        write (play (*d, d->sampleRate, secs / s * 2.0, d->info.bpm * s), d->sampleRate,
                               out.getChildFile (juce::String (pick) + " (locked to " + juce::String (juce::roundToInt (d->info.bpm * s)) + " BPM).wav"));
                }

    std::cout << "\n" << (failures == 0 ? juce::String ("ALL PASSED") : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
