#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Setlist.h"
#include "BriefLock.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "NtLibrary.h"
#include "Shimmer.h"
#include "License/LicenseClient.h"

// ── Seamless looping ──────────────────────────────────────────────────────
// Instead of jumping from the last sample back to the first (audible "snap"),
// the final kLoopCrossfadeSeconds of a file are blended into its beginning
// with an equal-power crossfade, so any loop point sounds continuous.
// Adjustable in SETTINGS → LOOP BLEND; applies to pads, FX and textures alike.
inline std::atomic<float> gLoopBlendSeconds { 1.5f };

inline float readInterp (const float* src, int len, double pos) noexcept
{
    const int i0 = (int) pos;
    const int i1 = (i0 + 1 < len) ? i0 + 1 : 0;
    const float f = (float) (pos - i0);
    return src[i0] + f * (src[i1] - src[i0]);
}

// One playing drone pad: a fully-loaded audio buffer looping seamlessly,
// resampled from its native rate to the device rate with linear interpolation.
struct PadVoice
{
    juce::AudioBuffer<float> buffer;
    double sourceSampleRate = 44100.0;
    double position = 0.0;          // fractional read head
    float  gain = 0.0f;             // current crossfade gain
    float  targetGain = 0.0f;       // where the crossfade is heading
    bool   active = false;

    // Which preset this voice belongs to when two are blended: 0 is the main
    // preset, 1 the second. Each layer owns two voice slots, so a key change
    // can crossfade both presets at once.
    int    layer = 0;
    // How fast this voice's own fade runs, per sample, fixed when the voice
    // is started or told to fade out, so changing the crossfade knob mid-fade
    // does not jerk a fade already under way. 0 falls back to the crossfade
    // rate passed to render().
    float  rate = 0.0f;

    void render (juce::AudioBuffer<float>& out, int numSamples,
                 double deviceSampleRate, float fadePerSample, float layerGain = 1.0f);
};

// A single audio source: either a file on disk or an embedded binary resource.
struct PresetSource
{
    juce::File  file;
    const char* data = nullptr;
    int         dataSize = 0;
    juce::String libEntry;      // path inside the encrypted .ntlib container
    bool isValid() const { return file.existsAsFile() || data != nullptr || libEntry.isNotEmpty(); }
};

// A preset (drone pad) with up to 12 key variants. Key index: 0=C .. 11=B.
struct PresetGroup
{
    juce::String name;
    PresetSource keys[12];

    // authored in Nebula Forge (presets/manifest.json)
    juce::Colour colour { 0xff4fe3ff };
    bool  hasReverbDefaults = false;
    int   rType = 2;            // 0 room, 1 plate, 2 hall
    float rMix = 0.4f, rSize = 0.85f, rDamp = 0.45f;
    juce::String defaultFx, defaultTex;   // filenames of default star sounds
    // Made by the person using the app, in their own folder, as plain audio.
    // Only these can be edited or deleted from the Studio dashboard; the
    // shipped library is read-only and stays inside the encrypted container.
    bool isUser = false;
    bool hasKey (int k) const { return k >= 0 && k < 12 && keys[k].isValid(); }
    int firstAvailableKey() const
    {
        for (int k = 0; k < 12; ++k) if (hasKey (k)) return k;
        return -1;
    }
};

namespace keynames
{
    static const char* display[12] = { "C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B" };
}

// A named one-shot sound (FX / texture), from disk or the encrypted container.
struct AuxSound
{
    juce::String name;
    juce::File file;
    juce::String libEntry;
    const char* data = nullptr;   // compiled into the app (Nebula Tide X's built-in FX)
    int dataSize = 0;
};

// One-shot player for FX/textures: plays once, or loops while looping is on.
// Independent of the preset voices — survives preset changes.
struct AuxVoice
{
    juce::AudioBuffer<float> buffer;
    double sourceSampleRate = 44100.0;
    double position = 0.0;
    float  gain = 0.0f;
    float  targetGain = 0.0f;
    bool   active = false;
    std::atomic<bool> looping { true };          // loop on by default
    std::atomic<float> volume { 0.5f };          // per-star volume, 50% default
    float  release = 0.0f;                       // per sample while fading out; 0 = the crossfade's rate

    // attack is a fast fixed 20 ms; release follows the app's crossfade time
    void render (juce::AudioBuffer<float>& out, int numSamples,
                 double deviceSampleRate, float releasePerSample);
};

enum class ReverbType { room = 0, plate, hall };

class NebulaTideProcessor : public juce::AudioProcessor
{
public:
    NebulaTideProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Nebula Tide"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ── sound library (download on first launch for mobile / app-only installs) ──
    bool hasLibrary() const { return ! presets.isEmpty() || ! fxSounds.isEmpty() || ! texSounds.isEmpty(); }
    bool usingTestLibrary = false;              // loaded from a presets/Stems test folder
    void reloadLibrary();                       // rescan after installing (message thread)
    static juce::File userLibraryDir();         // per-user writable presets folder

    // ── User content (v2) ────────────────────────────────────────────
    // Presets people build themselves. Kept deliberately apart from the
    // shipped library: plain audio in a folder they own, so it is theirs to
    // move, back up and delete. Nothing here is encrypted — there is nothing
    // of ours in it to protect.
    static juce::File userContentDir();
    // The name a preset is actually saved under: trimmed, filesystem-safe,
    // at most 48 characters. Studio shows this rather than what was typed.
    static juce::String cleanPresetName (const juce::String& raw);
    struct UserSlot { int key = 0; juce::File file; };
    // Copies the chosen audio into the user folder and rewrites the manifest.
    juce::Result saveUserPreset (const juce::String& name, juce::Colour colour,
                                 const juce::Array<UserSlot>& slots,
                                 int reverbType, float rMix, float rSize, float rDamp,
                                 const juce::String& defaultFx = {},
                                 const juce::String& defaultTex = {});
    juce::Result deleteUserPreset (const juce::String& name);
    juce::Result importAuxSound (int cat, const juce::File& source);   // 0 fx, 1 texture
    juce::Result deleteAuxSound (int cat, const juce::String& name);
    static bool isUserAux (const AuxSound& s);

    // Sounds always ship INSIDE the app — nothing is ever downloaded after install.
    // Android: the library is packed into the APK's assets and copied out into
    // userLibraryDir() on first launch (background thread; progress 0..1).
    bool installBundledLibrary (std::function<void (double)> progress);
    bool installBundledLooseFiles (std::function<void (double)> progress);
    static juce::String librarySearchReport();   // diagnostics for the "not found" panel

    // ── Where the sounds live ────────────────────────────────────────
    // An install can fail to write the shared folder - permissions, disk
    // space, antivirus - and the app then opens with nothing and no way
    // forward. A remembered path fixes that without a reinstall, and also
    // lets people keep 264 MB on a second drive.
    static juce::File userChosenLibraryDir();
    static void setUserChosenLibraryDir (const juce::File& dir);
    static juce::File currentLibraryFile();      // the .ntlib actually in use
    static juce::File defaultLibraryDir();       // where the installer puts it

    // Version notice only — a few hundred bytes, once per launch, never any
    // content. No connection = no check; the app is fully functional offline.
    static constexpr const char* updateUrl = "https://amanorsac.studio/nebulatide/latest.json";

    // ── preset / key control (message thread) ──
    const juce::Array<PresetGroup>& getPresets() const { return presets; }
    int  getCurrentPadIndex() const { return currentPad.load(); }
    int  getCurrentKey() const      { return currentKey.load(); }
    void selectPad (int index);         // crossfades into the chosen pad (current key)
    void selectKey (int keyIndex);      // crossfades current pad into a new key

    // ── Blend: a second preset under the same keys ───────────────────
    // The "blend" parameter sets how much of it is heard. Keys the second
    // preset does not have play the main preset on its own.
    int  getBlendPadIndex() const { return blendPad.load(); }
    void setBlendPad (int index);       // -1 removes it

    // ── Setlist ──────────────────────────────────────────────────────
    // A footswitch or button steps the set; the editor owns the list and
    // hears about steps here, on the message thread.
    std::function<void (int direction)> onSetlistStep;
    // play = false only arms the song: the pad starts on the next key or tap.
    void applySong (const setlist::Song&, bool play = true);
    virtual void stopAll();
    void stopPad();                     // the pad alone; FX and textures carry on
    // On: play and stop act at once, and the crossfade is kept for moving from
    // one sound to another. Off: starting and stopping take the crossfade too.
    // Nebula Tide X turns it on.
    std::atomic<bool> quickStops { false };
    // Letting go of the last key (note gate) or the pad play/stop control.
    // V2 stops everything; X keeps the loop and textures going.
    virtual void stopFromKeys() { stopAll(); }

    // ── Sleep timer ──────────────────────────────────────────────────
    // Counts on the wall clock, so it keeps going with the screen locked, the
    // app in the background, or audio paused by a call. The last two minutes
    // fade; at the end the pad stops and the editor releases the device.
    void   setSleepTimer (int minutes);                  // 0 turns it off
    int    getSleepMinutes() const { return sleepMinutes.load(); }
    double sleepRemainingMs() const;                     // 0 when off
    bool   consumeSleepFinished() { return sleepFinished.exchange (false); }

    // Night: a soft start instead of a hit. Rides on top of the preset
    // crossfade, so it works for any way the pad was started.
    void startFadeIn (float seconds) { fadeInRequest.store (juce::roundToInt (seconds * (float) juce::jmax (1.0, deviceSampleRate))); }
    void startLastPad()                { if (! presets.isEmpty()) selectPad (juce::jlimit (0, presets.size() - 1, lastPad.load())); }

    // Headphones pulled: by default iOS/Android move the sound to the speaker.
    // With this on the pad stops instead, so a loose plug at night stays quiet.
    std::atomic<bool> stopOnHeadphonePull { false };
    void headphonesPulled() { if (stopOnHeadphonePull.load()) stopAll(); }

    // Wake-up: the wall-clock time to fade the last pad back in, 0 = none.
    std::atomic<double> wakeAtMs { 0.0 };

    // performance input (MIDI notes / computer keyboard): play this pitch class —
    // switches key if the drone is running, otherwise starts the last pad in it
    void keyCommand (int pitchClass);
    void toggleAux (int cat);           // star play/stop toggle

    // Kontakt-style note gating: while on, MIDI note-on plays the key and the
    // pad fades out when the last held note is released. Off = notes only
    // switch keys and the pad sustains until stopped.
    std::atomic<bool> noteGate { false };
    std::atomic<bool> showKeyboard { false };   // zoned keyboard strip visible (UI pref, persisted)

    // ── Playing a keyboard that is not meant for us ──────────────────
    // The note zones below sit in normal playing range, so a player whose
    // stage piano is feeding Nebula Tide alongside its own sounds keeps
    // triggering keys and FX just by playing. A customer hit exactly that:
    // a mapped volume fader worked, but the effects changed under her hands.
    //
    //   ignoreNotes   notes stop driving keys, FX and textures altogether.
    //                 Learned mappings still answer - they were asked for -
    //                 as does the aux channel, which hosts' MIDI clips use.
    //   listenChannel 0 listens on every channel; 1..16 listens on that one
    //                 alone, so one keyboard can own Nebula Tide while the
    //                 rest of the rig plays on. The aux channel is never
    //                 filtered out, or dragged MIDI clips would stop working.
    std::atomic<bool> ignoreNotes { false };
    std::atomic<int>  listenChannel { 0 };   // learned controls and everything not below

    // One keyboard split three ways: each zone can answer on its own channel,
    // so the lower octave on channel 2 fires FX while the middle on channel 1
    // changes keys, with nothing crossing over. 0 follows listenChannel.
    std::atomic<int>  keysChannel { 0 }, fxChannel { 0 }, texChannel { 0 };

    // ── Key zones (Kontakt-style keyboard layout) ──
    //   FX       C2..B2  (36..47)  one note per FX sound
    //   KEYS     C3..B4  (48..71)  pitch class = musical key
    //   TEXTURES C5..B5  (72..83)  one note per texture
    enum { fxZoneLo = 36, fxZoneHi = 47, keyZoneLo = 48, keyZoneHi = 71, texZoneLo = 72, texZoneHi = 83 };

    // FX and textures also answer on a channel of their own, in both modes.
    // The note zones sit inside normal playing range, so once chord mode hands
    // the keyboard over to chords there has to be a route nothing can collide
    // with — this is it, and it is what dragged MIDI clips are written to.
    static constexpr int auxMidiChannel = 16;
    static int zoneOf (int note)   // 0 fx, 1 keys, 2 textures, -1 none
    {
        if (note >= fxZoneLo  && note <= fxZoneHi)  return 0;
        if (note >= keyZoneLo && note <= keyZoneHi) return 1;
        if (note >= texZoneLo && note <= texZoneHi) return 2;
        return -1;
    }
    int  lastNoteOn() const  { return lastNote.load(); }   // for the on-screen keyboard
    std::atomic<bool> heldKeys[128] {};                     // currently held MIDI notes
    virtual juce::String noteLabel (int) const { return {}; }
    virtual void screenNote (int, bool) {}                  // X: its on-screen keyboard

    // Host tempo, captured for the drag-to-timeline MIDI clip.
    std::atomic<double> hostBpm { 120.0 };

    // sets the size/damp parameter defaults for a reverb category
    void applyReverbPreset (ReverbType type);

    // ── FX / texture stars: cat 0 = fx, cat 1 = texture ──
    const juce::Array<AuxSound>& getAuxSounds (int cat) const { return cat == 0 ? fxSounds : texSounds; }
    virtual void triggerAux (int cat, int index);     // starts the sound (stops previous in that slot)
    virtual void stopAux (int cat);           // fades the slot out
    virtual bool isAuxPlaying (int cat) const { return auxVoices[cat].active && auxVoices[cat].targetGain > 0.0f; }
    void setAuxLoop (int cat, bool shouldLoop){ auxVoices[cat].looping = shouldLoop; }
    bool getAuxLoop (int cat) const           { return auxVoices[cat].looping; }
    int  getAuxIndex (int cat) const          { return auxIndex[cat].load(); }
    void setAuxIndex (int cat, int i)         { auxIndex[cat].store (i); }
    float getAuxVolume (int cat) const        { return auxVoices[cat].volume.load(); }
    void  setAuxVolume (int cat, float v)     { auxVoices[cat].volume.store (juce::jlimit (0.0f, 1.0f, v)); }

    std::atomic<float> outputLevel { 0.0f };   // for the reactive UI

    // ── MIDI mapping + learn ─────────────────────────────────────────
    // Nebula Tide X adds its own after 40; see XProcessor.h.
    // Actions 0-5 are continuous (parameters), 6-12 are core commands,
    // 13 = pad play/stop, 14-25 = keys C..B, 26-33 = select preset 1..8,
    // 34-35 = shimmer (v2), 36-37 = FX and texture volume, 38 = blend,
    // 39-40 = setlist next / back. New actions are appended so saved v1 maps
    // still load.
   #if NEBULA_X
    enum { numMidiActions = 61 };
   #else
    enum { numMidiActions = 41 };
   #endif
    static const char* midiActionName (int action);
    juce::String bindingText (int action) const;   // "CC 7", "Note C1", "—"
    std::atomic<int> lastMidi { 0 };               // the last note or controller: status, data, data
    void startLearn (int action)   { learnTarget.store (action); }
    void cancelLearn()             { learnTarget.store (-1); }
    int  learningAction() const    { return learnTarget.load(); }
    void clearBinding (int action) { if (action >= 0 && action < numMidiActions) binding[action].store (0); }

    // One client per instance, but one device id, key and proof on disk, so a
    // machine uses one seat however many plugin windows are open (standard R11).
    amanorsacstudio::LicenseClient license;

    juce::AudioProcessorValueTreeState apvts;

protected:
    // Asked on the audio thread, before a MIDI message is handed to the message
    // thread. X does what it can right there, so a press is heard in the same
    // block even while the window is busy drawing. True = done.
    virtual bool commandNow (int) { return false; }
    virtual bool levelNow (int, float) { return false; }
    virtual bool soundNow (int /*cat*/, int /*index*/, bool /*toggle*/) { return false; }
    virtual bool gateNow() { return false; }
    virtual void runMidiCommand (int action);

    // X plays notes itself, each sound having one of its own.
    bool isLearned (int note) const
    {
        for (auto& b : binding) if (b.load() == (0x200 | note)) return true;
        return false;
    }
    int  armedPad() const                  { return lastPad.load(); }      // what the next key starts
    void armPad (int index)                { lastPad.store (index); }
    void armKey (int key)                  { currentKey.store (key); }
    void sawNote (int status, int note, int velocity) { lastMidi.store (status << 16 | note << 8 | velocity); lastNote.store (note); }
    void nowOffline (bool b)               { offlineMode.store (b); }
    void reverbSetFor (int pad)            { reverbFor = pad; }            // the reverb is as the person left it for this pad

    // Used by Nebula Tide X only; V2 never sets either.
    explicit NebulaTideProcessor (const BusesProperties&);
    // When set, the FX and texture stars render here instead of into the pad
    // output, so X can give them a mixer strip of their own. The buffer must
    // be at least as long as the block.
    juce::AudioBuffer<float>* auxRenderTarget = nullptr;
    // For X's own FX player, waveforms and imports. The pool decodes one
    // thing at a time, and is emptied before the library is rescanned.
    juce::Array<AuxSound>& editAuxSounds (int cat) { return cat == 0 ? fxSounds : texSounds; }
    juce::AudioFormatReader* openAux (const AuxSound& s) { return createReaderFor (s); }
    juce::ThreadPool& loaderPool() { return loadPool; }

private:
    void scanPresets();
    void applyManifest();
    void scanUserContent();
    void writeUserManifest();
    // layer 0 is the main preset, 1 the blended second. seconds < 0 means the
    // crossfade setting.
    void startSource (const PresetSource&, int layer = 0, float seconds = -1.0f);
    float stopSeconds (float quick) const   { const float f = fadeSecondsFor ("fade"); return quickStops.load() ? juce::jmin (quick, f) : f; }
    float perSample (float seconds) const   { return 1.0f / (float) juce::jmax (1.0, (double) seconds * deviceSampleRate); }
    float fadeSecondsFor (const char* paramId) const;
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioFormatManager formatManager;
    juce::Array<PresetGroup> presets;
    juce::OwnedArray<ntlib::Reader> libraries;   // encrypted containers, in memory only

    // Opens an audio reader for a source, decrypting from the container when needed.
    juce::AudioFormatReader* createReaderFor (const PresetSource&);
    juce::AudioFormatReader* createReaderFor (const AuxSound&);
    static juce::Array<juce::File> findLibraryFiles();

    // Two slots per layer: the main preset and, when one is blended in, the
    // second. A key change crossfades inside each layer.
    static constexpr int maxVoices = 4;
    PadVoice voices[maxVoices];
    int nextVoice = 0;
    std::atomic<int> currentPad { -1 };
    std::atomic<int> currentKey { 0 };
    std::atomic<int> lastPad { 0 };     // last selected pad, for MIDI-started playback
    std::atomic<int> blendPad { -1 };   // the second preset, or -1 for none

    std::atomic<int>    sleepMinutes { 0 };
    std::atomic<double> sleepEndMs   { 0.0 };   // wall-clock end, 0 = off
    std::atomic<bool>   sleepFinished { false };
    bool  sleepFired = false;                   // audio thread only
    float sleepGain  = 1.0f;                    // audio thread only
    std::atomic<int> fadeInRequest { 0 };       // samples; picked up by the audio thread
    int fadeInLeft = 0, fadeInTotal = 0;        // audio thread only
    void fadeOutLayer (int layer, float seconds);   // takes voiceLock

    juce::Array<AuxSound> fxSounds, texSounds;
    AuxVoice auxVoices[2];
    AuxVoice leaving[2];                 // what a new sound replaced, fading out
    std::atomic<int> auxIndex[2] { { 0 }, { 0 } };

    juce::SpinLock voiceLock;
    juce::Reverb reverb;
    shimmer::Engine shimmerFx;          // v2 — bypassed entirely when amount is 0
    juce::AudioBuffer<float> dryBuf, wetBuf, shimReturn, shimSource, prevTail;
    juce::SmoothedValue<float> dryGainSm, wetGainSm;   // match juce::Reverb's 10 ms ramp
    double deviceSampleRate = 44100.0;

    // Audio decodes happen on this worker so the UI never freezes; generation
    // counters discard stale loads when the user clicks faster than disk reads.
    // One for the pads and one for the textures, so neither waits for the other.
    // Never more than one job at a time each: see startSource.
    juce::ThreadPool loadPool { juce::ThreadPoolOptions().withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::high) };
    juce::ThreadPool auxPool  { juce::ThreadPoolOptions().withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::high) };
    std::atomic<int> padLoadGen { 0 }, blendLoadGen { 0 }, auxLoadGen[2] { { 0 }, { 0 } };
    std::atomic<bool> offlineMode { false };     // host is bouncing: work synchronously
    std::atomic<int> pendingRestorePad { -1 };   // state restore for offline instances

    // binding encoding: 0 = unbound, else 0x200 | (isCC ? 0x100 : 0) | number
    std::atomic<int> binding[numMidiActions] {};
    std::atomic<int> lastCmdVal[numMidiActions] {};   // CC edge detection for commands
    juce::uint32 lastCmdAt[numMidiActions] {};        // audio thread only
    float heardL = -1.0f, heardR = -1.0f;             // audio thread only: the volume as last applied
    std::atomic<int> learnTarget { -1 };
    void applyDefaultBindings();

    int reverbFor = -1;
    std::atomic<int> heldNotes { 0 };   // held KEY-zone notes, for gate release
    std::atomic<int> lastNote { -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaTideProcessor)
};
