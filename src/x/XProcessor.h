/*
  ==============================================================================
    Nebula Tide X - the processor.

    Everything Nebula Tide 2 does (pads in 12 keys, FX and texture stars,
    reverb, shimmer, blend, setlists, sleep timer, MIDI learn) comes from
    NebulaTideProcessor unchanged. X adds a loop player on top, scenes that
    recall a whole moment of a set, and its own window.

    Built only when CMake is run with -DNEBULA_BUILD_X=ON, as its own app with
    its own name, bundle id and plugin code, so it installs beside V2.
  ==============================================================================
*/
#pragma once

#include "../PluginProcessor.h"
#include "LoopEngine.h"

class NebulaTideXProcessor : public NebulaTideProcessor,
                             private juce::Timer
{
public:
    NebulaTideXProcessor();
    ~NebulaTideXProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Nebula Tide X"; }
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    // ── Mixer: one strip per source, each with its own output ────────
    // Output 0 is the main stereo out; 1..4 are the dedicated stereo outs
    // (Pads 3-4, Loops 5-6, FX 7-8, Click 9-10). A strip sent to an output
    // the host or interface hasn't enabled falls back to the main out.
    enum Strip { pads = 0, loopStrip, fx, click, numStrips };
    static const char* stripName (int s);
    static const char* outputName (int o);   // "Main", "Out 3-4", ...
    static constexpr int numOutputs = 5;
    struct StripState
    {
        std::atomic<float> gain { 0.8f };
        std::atomic<bool>  mute { false }, solo { false };
        std::atomic<int>   output { 0 };
        std::atomic<float> level { 0.0f };
    };
    StripState strips[numStrips];
    float getStripGain (int s) const;          // pads read the Volume parameter
    void  setStripGain (int s, float v);
    bool  isOutputAvailable (int o) const;     // enabled by the host / interface

    // ── Metronome ────────────────────────────────────────────────────
    ntx::Metronome metronome;
    bool getClickOn() const   { return metronome.on.load(); }
    void setClickOn (bool on) { metronome.on.store (on); }
    // One bar of click before a loop starts from stop.
    std::atomic<bool> countIn { false };

    // ── Loops ────────────────────────────────────────────────────────
    static constexpr int builtInLoopCount = 10;
    const juce::Array<ntx::LoopInfo>& getLoops() const { return loops; }
    int  getSelectedLoop() const { return selectedLoop; }
    void selectLoop (int index);                // queues it for the next bar if one is playing
    void playLoop();
    void stopLoop();
    void toggleLoop()                           { if (loopPlayer.isPlaying()) stopLoop(); else playLoop(); }
    bool isLoopPlaying() const                  { return loopPlayer.isPlaying(); }
    ntx::LoopData* currentLoopData() const;     // decoded, or nullptr while loading
    double loopPositionQuarters() const         { return loopPlayer.positionQuarters(); }
    void setLoopRepeat (bool on)                { loopPlayer.loopOn.store (on); }
    bool getLoopRepeat() const                  { return loopPlayer.loopOn.load(); }

    // Adds a loop the person chose; it is copied into their own folder.
    juce::Result importLoop (const juce::File& source);
    juce::Result deleteUserLoop (int index);
    static juce::File userLoopsDir();
    // Where more loops can be bought. Not shown on iOS (App Store 3.1.3).
    static constexpr const char* storeUrl = "https://amanorsac.studio/store";

    // ── Tempo ────────────────────────────────────────────────────────
    double getTempo() const        { return tempo; }
    void   setTempo (double bpm);
    bool   followingHost() const   { return hostPlaying.load(); }
    void   tapTempo();
    void   halfTime()     { setTempo (tempo * 0.5); }
    void   doubleTime()   { setTempo (tempo * 2.0); }
    void   nudgeTempo (double delta) { setTempo (tempo + delta); }
    // Snap the tempo to the loop's own, where it sounds untouched.
    void   matchLoopTempo();

    // ── Scenes: a saved moment (pad, key, loop, tempo) ───────────────
    struct Scene { juce::String name; bool saved = false; int pad = -1; int key = 0; int loop = -1; bool loopPlaying = false; double tempo = 120.0; };
    static constexpr int numScenes = 5;
    const Scene& getScene (int i) const { return scenes[juce::jlimit (0, numScenes - 1, i)]; }
    void saveScene (int i);
    void recallScene (int i);
    void clearScene (int i);
    int  lastScene = -1;

    // ── Favourite pads ───────────────────────────────────────────────
    bool isFavourite (const juce::String& pad) const { return favourites.contains (pad); }
    void toggleFavourite (const juce::String& pad);

    // ── Master bus (after the loop is mixed in) ──────────────────────
    std::atomic<float> masterGain { 1.0f };
    std::atomic<float> masterLevel { 0.0f };
    std::atomic<float> loopLevel { 0.0f };

    std::function<void()> onLoopsChanged;   // message thread

private:
    void timerCallback() override;
    void scanLoops();
    void decode (int index);
    juce::AudioFormatReader* readerFor (const ntx::LoopInfo&);

    juce::AudioFormatManager loopFormats;
    juce::Array<ntx::LoopInfo> loops;
    juce::OwnedArray<ntx::LoopData> decoded;            // never freed while the audio thread may read it
    juce::OwnedArray<ntx::LoopData> retired;
    juce::Array<juce::int64> retiredAt;
    juce::HashMap<int, ntx::LoopData*> byIndex;
    int selectedLoop = 0;
    bool wantPlayWhenReady = false;
    ntx::LoopPlayer loopPlayer;
    juce::ThreadPool decodePool { 1 };
    juce::CriticalSection decodeLock;
    juce::Array<int> decoding;

    double tempo = 120.0;
    std::atomic<bool> hostPlaying { false };
    juce::Array<double> taps;

    Scene scenes[numScenes];
    juce::StringArray favourites;
    juce::AudioBuffer<float> loopBuf, padBuf, fxBuf, clickBuf;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaTideXProcessor)
};
