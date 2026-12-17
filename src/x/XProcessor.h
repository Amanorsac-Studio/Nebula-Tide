/*
  ==============================================================================
    Nebula Tide X - the processor.

    Pads in 12 keys, textures, reverb, shimmer, blend, sleep timer and MIDI
    learn come from NebulaTideProcessor. X adds the loop player, the
    transitions (several at once, on the beat or the bar), setlists that
    recall a whole song, a mixer with its own outputs, and its own window.

    Built only when CMake is run with -DNEBULA_BUILD_X=ON, as its own app with
    its own name, bundle id and plugin code, so it installs beside V2.
  ==============================================================================
*/
#pragma once

#include "XWave.h"
#include "../PluginProcessor.h"
#include "LoopEngine.h"
#include "XSetlist.h"
#include "XNotes.h"
#include <map>

class NebulaTideXProcessor : public NebulaTideProcessor,
                             private juce::Timer
{
public:
    // A copy made only to render audio has no waveforms, setlists or timers.
    explicit NebulaTideXProcessor (bool onlyToRender = false);
    ~NebulaTideXProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override                { finishing.store (false); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Nebula Tide X"; }
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    // ── Mixer: one strip per source, each with its own output ────────
    // Output 0 is the main stereo out; 1..4 are the extra pairs. In a host
    // they are buses; in the app they are channels 3-10 of the interface. A
    // strip sent to an output that is not there falls back to the main out.
    // Ids are saved in projects: add new ones at the end.
    enum Strip { pads = 0, loopStrip, fx, click, textures, numStrips };
    static const char* stripName (int s);
    static const char* outputName (int o);   // "Main out", "Out 3-4", ...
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
    bool  isOutputAvailable (int o) const;     // the host or interface has it

    std::atomic<float> masterGain { 1.0f };
    std::atomic<float> masterLevel { 0.0f };

    // ── Click ────────────────────────────────────────────────────────
    ntx::Metronome metronome;
    bool getClickOn() const   { return metronome.on.load(); }
    void setClickOn (bool on) { metronome.on.store (on); }
    // One bar of click before a loop starts from stop.
    std::atomic<bool> countIn { false };

    // ── Loops ────────────────────────────────────────────────────────
    static constexpr int builtInLoopCount = 72;
    const juce::Array<ntx::LoopInfo>& getLoops() const { return loops; }
    int  getSelectedLoop() const                { return selectedLoop; }
    int  getPlayingLoop() const;                // -1 when stopped
    int  getShownLoop() const                   { const int p = getPlayingLoop(); return p >= 0 ? p : selectedLoop; }
    int  getQueuedLoop() const;                 // waiting for the bar, or -1
    void selectLoop (int index);                // takes over on the next bar if one is playing
    void playLoop();
    void stopLoop();
    bool isLoopPlaying() const                  { return loopPlayer.isPlaying(); }
    double loopProgress() const;                // 0..1 through the loop
    double loopPositionBeats() const            { return loopPlayer.position(); }   // negative: counting in
    void prefetchLoop (int index)                { decode (index); }   // about to be chosen: have it ready
    void setLoopRepeat (bool on)                { loopPlayer.loopOn.store (on); }
    bool getLoopRepeat() const                  { return loopPlayer.loopOn.load(); }

    // Adds a loop the person chose; it is copied into their own folder.
    juce::Result importLoop (const juce::File& source);
    juce::Result deleteUserLoop (int index);
    static juce::File userLoopsDir();
    // Where more loops can be bought. Not shown on iOS (App Store 3.1.3).
    static constexpr const char* storeUrl = "https://amanorsac.studio/store";
    static constexpr const char* productUrl = "https://amanorsac.studio/nebulatidex";

    // ── License ──────────────────────────────────────────────────────
    // Locked: silent, deaf to MIDI, and the window shows only the key screen.
    // A license that runs out while something is playing waits for it to end.
    bool isLocked() const { return needsKey.load() && ! license.isLicensed() && ! finishing.load(); }
    std::atomic<bool> needsKey { NEBULA_REQUIRE_LICENSE != 0 };

    // The biggest file that can be brought in: ten minutes at the highest quality, and some room.
    static constexpr juce::int64 maxImportBytes = 600LL * 1024 * 1024;

    // ── Tempo ────────────────────────────────────────────────────────
    // Unlocked, every loop plays at its own tempo, untouched; changing the
    // tempo then is for that loop alone, until another is chosen. Locked,
    // everything follows one tempo, or the host's while it is running.
    bool   getTempoLock() const    { return tempoLock; }
    void   setTempoLock (bool on);
    double getTempo() const;                    // what is heard
    void   setTempo (double bpm);
    void   nudgeTempo (double delta)            { setTempo (std::round (getTempo()) + delta); }
    void   tapTempo (double atMs = 0.0);        // 0 = now
    bool   isOwnTempo() const;                  // the shown loop, untouched
    void   useOwnTempo();
    bool   followingHost() const   { return tempoLock && (hostPlaying.load() || hostKnown.load()); }
    // In a DAW: the lock is on from the start, so loops fit the project, and
    // notes play for as long as they are drawn.
    bool   inHost() const          { return wrapperType != wrapperType_Standalone && wrapperType != wrapperType_Undefined; }

    // ── Transitions: one-shots ───────────────────────────────────────
    // They are the base's FX sounds, played by X so that several can ring at
    // once and each can wait for the beat or the bar.
    void triggerAux (int cat, int index) override;
    void stopAux (int cat) override;
    bool isAuxPlaying (int cat) const override;
    void stopTransition (int index)             { oneShots.stop (index); }
    float transitionProgress (int index) const  { return oneShots.progress (index); }
    std::atomic<int> launchOn { ntx::OneShots::now };
    bool isTransitionLooped (const juce::String& name) const { return loopedFx.contains (name); }
    void setTransitionLooped (const juce::String& name, bool on);
    juce::Result importSound (int cat, const juce::File&);      // shows up straight away
    juce::Result deleteSound (int cat, int index);
    // The order on the page. Keys 1 to 0 and the MIDI actions Transition 1 to 10
    // follow it. Until something is moved, sounds are grouped by kind.
    juce::Array<int> transitionOrder() const;
    void moveTransition (int index, int besideIndex, bool after);
    void resetTransitionOrder()                 { fxOrder.clear(); mapReady(); changed(); }
    bool hasTransitionOrder() const             { return ! fxOrder.isEmpty(); }

    // ── Waveforms, made in the background ────────────────────────────
    struct Thumb { double seconds = 0.0; std::shared_ptr<const ntxui::Wave> wave; };
    const Thumb* loopThumb (int index) const;
    const Thumb* auxThumb (int cat, int index) const;

    // ── Setlist ──────────────────────────────────────────────────────
    const juce::Array<xset::Set>& getSets() const { return sets; }
    int  getCurrentSet() const                  { return currentSet; }
    int  getCurrentSong() const                 { return currentSong; }   // -1 before the first
    void chooseSet (int index);
    void addSet (const juce::String& name);
    void renameSet (const juce::String& name);
    void deleteSet();
    void addSong (const xset::Song&);
    void updateSong (int index, const xset::Song&);
    void removeSong (int index);
    void moveSong (int from, int to);
    xset::Song whatIsPlaying (const juce::String& title) const;
    void playSong (int index);
    void stepSong (int direction);
    juce::String describeSong (const xset::Song&) const;      // "Deep Space in D, Slow Worship 01"
    static juce::File setlistFile();

    // ── Notes: every sound has one of its own (XNotes.h) ─────────────
    // noteGate on: a sound lasts as long as its note, and one-shots ring out.
    // Off: a note is a tap - it starts a sound, and the same note stops it.
    int noteOf (xnotes::Kind, int index) const;                 // -1: it gets one when it is dragged out
    int keepNote (xnotes::Kind, int index, juce::String* lost = nullptr);    // and this is when
    int findSound (xnotes::Kind, const juce::String& name) const;
    juce::String soundName (xnotes::Kind, int index) const;
    const juce::String& getNoteMap() const      { return savedNotes; }
    static juce::File notesFile();
    inline static juce::File notesPlace;                        // somewhere else, for tests
    void screenNote (int note, bool on) override;
    juce::String noteLabel (int note) const override;
    void reset() override                       { letGo.store (true); }

    // ── What was played, whoever played it ───────────────────────────
    // Always listening: there is no record button to forget.
    struct Played
    {
        double at = 0.0, beat = -1.0e9, bpm = 120.0;            // seconds, and the host's beat if it was running
        xnotes::Kind kind = xnotes::none;
        juce::String name;
        int key = 0;                                            // pads
        bool on = false;
    };
    const std::vector<Played>& getPlayed();                     // message thread; since things were last quiet for a while
    double playedUntil();                                       // seconds, on the same clock
    void forgetPlayed();
    bool isSounding() const;

    // ── Rendering ────────────────────────────────────────────────────
    // Another one of these, with the same sounds, notes, mixer, reverb and
    // tempos, for making audio files while this one carries on playing.
    std::unique_ptr<NebulaTideXProcessor> copyToRender() const;
    juce::AudioBuffer<float> stems[numStrips];                  // each strip as it goes into the mix, when wanted
    bool wantStems = false;
    std::unique_ptr<ntx::LoopData> loadLoop (const ntx::LoopInfo&, bool withHits);
    std::unique_ptr<ntx::OneShots::Sound> loadTransition (int index);
    double tempoForLoop (int index) const;                      // as it would play now

    bool dragAudio = false;                                     // what dragging makes: audio, or MIDI
    int  dragBars = 4;                                          // and how long, for what has no end of its own

    // ── Stopping ─────────────────────────────────────────────────────
    void stopAll() override;                    // everything
    void stopFromKeys() override                {}

    // ── MIDI actions X adds after the shared ones ────────────────────
    enum { actLoop = 41, actNextLoop, actPrevLoop, actTap, actClick, actLock,
           actLoopLevel, actClickLevel, actMasterLevel, actStopTransitions, actTransition1 };
    static_assert (actTransition1 + 10 == numMidiActions);

    int blocksDone() const                      { return blocks.load(); }      // counts up while the sound is running

    // The window, remembered with everything else. 0 = not set yet.
    juce::StringArray midiOn, midiOff;                  // inputs switched on or off in Settings, by identifier
    std::atomic<int> windowW { 0 }, windowH { 0 }, windowScale { 100 };

    // ── Favourite pads ───────────────────────────────────────────────
    bool isFavourite (const juce::String& pad) const { return favourites.contains (pad); }
    void toggleFavourite (const juce::String& pad);

    std::function<void()> onContentChanged;     // message thread: lists or waveforms

protected:
    // On the audio thread.
    bool commandNow (int) override;
    bool levelNow (int, float) override;
    bool soundNow (int cat, int index, bool toggle) override;
    bool gateNow() override                     { return true; }       // X lets go of its own notes
    void runMidiCommand (int) override;

private:
    void timerCallback() override;
    void scanLoops();
    void decode (int index);
    void forgetDecoded();
    void trimDecoded();
    void changed()                              { if (onContentChanged) onContentChanged(); }
    juce::AudioFormatReader* readerFor (const ntx::LoopInfo&);
    int findLoop (const juce::String& name) const;
    int indexOfData (const ntx::LoopData*) const;

    juce::AudioFormatManager loopFormats;
    juce::Array<ntx::LoopInfo> loops;
    juce::OwnedArray<ntx::LoopData> decoded;            // oldest first
    juce::OwnedArray<ntx::LoopData> retired;            // freed once the audio thread has let go
    juce::Array<juce::int64> retiredAt;
    std::map<int, ntx::LoopData*> byIndex;
    int selectedLoop = 0, loopGeneration = 0;
    std::atomic<int> blocks { 0 };
    std::atomic<bool> wantPlayWhenReady { false };
    std::atomic<bool> loopReady { false };              // the selected one is decoded and queued or current
    std::atomic<double> loopBar { 4.0 };
    ntx::LoopPlayer loopPlayer;
    juce::ThreadPool decodePool { 2 }, thumbPool { 1 };     // what was tapped never waits for the waveforms
    juce::Array<int> decoding;                          // message thread only

    bool tempoLock = false;
    double lockTempo = 120.0, customTempo = 0.0;        // customTempo belongs to selectedLoop
    std::atomic<double> lockedBpm { 0.0 }, freeBpm { 120.0 };
    std::atomic<bool> hostPlaying { false }, hostKnown { false };
    std::atomic<double> hostTempo { 120.0 };
    double freeBeats = 0.0;                             // audio thread only
    std::vector<double> ownClock;                       // audio thread only
    juce::Array<double> taps;
    std::atomic<double> tapAt { 0.0 };
    void pushTempo();

    ntx::OneShots oneShots;
    struct CachedSound { std::unique_ptr<ntx::OneShots::Sound> sound; };
    std::map<juce::String, CachedSound> fxCache;
    std::vector<std::pair<std::unique_ptr<ntx::OneShots::Sound>, juce::int64>> oldSounds;    // and since when
    // What the audio thread needs to start a transition by itself.
    static constexpr int mostReady = 256;
    std::atomic<const ntx::OneShots::Sound*> fxReady[mostReady] {};
    std::atomic<bool> fxLooped[mostReady] {};
    std::atomic<int> fxAt[10];                          // Transition 1 to 10, as positions in the list
    void mapReady();

    // Notes. The tables are made on the message thread for the audio thread.
    xnotes::Map notes;
    juce::String savedNotes;
    std::atomic<int> noteIndex[128];                    // position in its list, or -1
    std::atomic<ntx::LoopData*> noteLoop[128];          // decoded and ready, or null
    std::atomic<juce::uint32> played[4] {};             // notes used since the timer last looked
    void mapNotes();
    void keepPlayed();
    struct NoteEvent { int at; short note, velocity; int rank; };       // velocity 0 = let go
    static constexpr int mostEvents = 512;
    NoteEvent events[mostEvents];                       // audio thread only, all of these
    int numEvents = 0;
    juce::MidiBuffer otherMidi;
    juce::int64 clockNow = 0, padGate = -1, texGate = -1;       // samples; when to let go unless another note comes
    int loopNoteOn = -1;
    int swellAt[2] { -1, -1 };                          // pads, textures: where in this block a note starts one
    bool wasQuiet[2] { true, true };
    void startOnTime (int which, juce::AudioBuffer<float>&, int n);
    std::atomic<bool> letGo { false };
    juce::AbstractFifo screenFifo { 64 };
    int screenNotes[64] {};
    void addEvent (int at, int note, int velocity);
    void takeNotes (juce::MidiBuffer&, int n);
    void playPads (int n);
    void noteKey (int note);
    void noteLoopEvent (const NoteEvent&, double hostAnchor);
    void noteTransitionEvent (const NoteEvent&);
    bool anyHeld (int lo, int hi) const;
    template <typename F> void hand (F&&);              // to the message thread, or straight away in a bounce
    // Decoded during a bounce, on its own thread, and kept for the next.
    std::vector<std::unique_ptr<ntx::LoopData>> bounceLoops;
    std::map<juce::String, std::unique_ptr<ntx::OneShots::Sound>> bounceFx;
    std::map<juce::String, double> renderTempos;
    ntx::LoopData* loopForBounce (int index, ntx::LoopData* ready);
    const ntx::OneShots::Sound* fxForBounce (int index);
    double lateAnchor = 0.0;

    // The performance, from the audio thread to whoever asks.
    struct Seen { juce::int64 at; double beat, bpm; int kind, index, key; const ntx::LoopData* loop; bool on; };
    static constexpr int mostSeen = 1024;
    juce::AbstractFifo seenFifo { mostSeen };
    Seen seen[mostSeen];
    void watch (int n, double hostBeats, double hostTick, double bpm);          // audio thread
    int seenPad = -1, seenKey = -1, seenTex = -1, seenFx[16];
    const ntx::LoopData* seenLoop = nullptr;
    std::vector<Played> performance;
    void drainSeen();
    std::atomic<juce::int64> samplesDone { 0 };
    bool forRendering = false;
    std::atomic<bool> finishing { false };              // audible in the last block
    juce::StringArray fxOrder;                          // names, as arranged by hand; empty = by kind
    std::atomic<bool> forgetWaiting { false };
    juce::String waitingFx;                             // tapped before it had loaded
    juce::StringArray loopedFx;

    std::map<juce::String, Thumb> thumbs;
    std::map<juce::String, juce::Array<ntx::LoopData::Hit>> knownHits;    // found once per loop
    bool thumbBusy = false;
    void nextThumb();
    static juce::String thumbKey (const char* kind, const juce::String& name) { return juce::String (kind) + name; }

    juce::Array<xset::Set> sets;
    int currentSet = 0, currentSong = -1;
    void saveSets()                                     { xset::save (setlistFile(), sets); }

    juce::StringArray favourites;
    juce::AudioBuffer<float> loopBuf, padBuf, fxBuf, texBuf, clickBuf;
    float heard[numStrips];                             // audio thread only: each strip's level as last applied
    int heardOut[numStrips];
    ntx::Ceiling ceilings[numOutputs];
    std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>> (true) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaTideXProcessor)
};
