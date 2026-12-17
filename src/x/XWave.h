#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace ntxui
{
// What a waveform is drawn from: the lowest and highest sample and the energy of
// every short stretch of the decoded audio. Built once, on a worker thread,
// never changed afterwards, and shared with whatever draws it.
struct Wave
{
    struct Block { float low, high, square; };
    std::vector<Block> blocks;
    int samplesPerBlock = 1, samples = 0;
    float peak = 0.0f;

    // Columns of a drawing `count` wide. Every sample lands in one, none is skipped.
    struct Column { float low, high, rms; };
    std::vector<Column> columns (int count) const
    {
        std::vector<Column> out ((size_t) juce::jmax (0, count), Column { 0.0f, 0.0f, 0.0f });
        // the loudest sample reaches the edge; what is next to silent stays flat
        const float gain = peak > 0.001f ? 1.0f / peak : 0.0f;
        if (blocks.empty() || gain == 0.0f) return out;
        const double perColumn = (double) samples / samplesPerBlock / count;
        for (int c = 0; c < count; ++c)
        {
            const int a = juce::jlimit (0, (int) blocks.size() - 1, (int) (c * perColumn));
            const int b = juce::jlimit (a + 1, (int) blocks.size(), (int) std::ceil ((c + 1) * perColumn));
            float low = blocks[(size_t) a].low, high = blocks[(size_t) a].high, sum = 0.0f;
            for (int i = a; i < b; ++i)
            {
                const auto& k = blocks[(size_t) i];
                low = juce::jmin (low, k.low); high = juce::jmax (high, k.high); sum += k.square;
            }
            out[(size_t) c] = { low * gain, high * gain, std::sqrt (sum / (float) (b - a)) * gain };
        }
        return out;
    }

    static std::shared_ptr<const Wave> from (const juce::AudioBuffer<float>& audio)
    {
        auto w = std::make_shared<Wave>();
        const int n = audio.getNumSamples(), channels = audio.getNumChannels();
        if (n <= 0 || channels <= 0) return w;
        w->samples = n;
        w->samplesPerBlock = juce::jmax (16, (n + 8191) / 8192);         // finer than any card or bar is wide
        for (int s = 0; s < n; s += w->samplesPerBlock)
        {
            const int len = juce::jmin (w->samplesPerBlock, n - s);
            Block b { audio.getSample (0, s), audio.getSample (0, s), 0.0f };
            for (int c = 0; c < channels; ++c)
            {
                const auto* d = audio.getReadPointer (c, s);
                const auto range = juce::FloatVectorOperations::findMinAndMax (d, len);
                b.low = juce::jmin (b.low, range.getStart());
                b.high = juce::jmax (b.high, range.getEnd());
                for (int i = 0; i < len; ++i) b.square += d[i] * d[i];
            }
            b.square /= (float) (len * channels);
            w->peak = juce::jmax (w->peak, std::abs (b.low), std::abs (b.high));
            w->blocks.push_back (b);
        }
        return w;
    }
};
using WavePtr = std::shared_ptr<const Wave>;
} // namespace ntxui
