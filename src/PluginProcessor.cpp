#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "UserContent.h"

#if NEBULA_HAS_EMBEDDED_PRESETS
 #include "BinaryData.h"
#endif

// Documents/Amanorsac Studio/<Product>/ - defined further down, declared here
// because the library paths above need it.
static juce::File productDataDir();

//==============================================================================
void PadVoice::render (juce::AudioBuffer<float>& out, int numSamples,
                       double deviceSampleRate, float fadePerSample, float layerGain)
{
    if (! active || buffer.getNumSamples() == 0)
        return;

    if (rate > 0.0f)
        fadePerSample = rate;

    const double ratio = sourceSampleRate / deviceSampleRate;
    const int srcLen = buffer.getNumSamples();
    const int srcChans = buffer.getNumChannels();
    const int outChans = out.getNumChannels();

    // loop crossfade region: the tail [xfStart, len) blends into the head [0, xf)
    const double xf = juce::jmin ((double) srcLen * 0.25, (double) gLoopBlendSeconds.load() * sourceSampleRate);
    const double xfStart = (double) srcLen - xf;

    for (int i = 0; i < numSamples; ++i)
    {
        if (gain < targetGain)      gain = juce::jmin (targetGain, gain + fadePerSample);
        else if (gain > targetGain) gain = juce::jmax (targetGain, gain - fadePerSample);

        const bool inXf = xf > 1.0 && position >= xfStart;
        float gOut = 1.0f, gIn = 0.0f;
        double headPos = 0.0;
        if (inXf)
        {
            const double t = juce::jlimit (0.0, 1.0, (position - xfStart) / xf);
            gOut = (float) std::cos (t * juce::MathConstants<double>::halfPi);   // equal-power
            gIn  = (float) std::sin (t * juce::MathConstants<double>::halfPi);
            headPos = position - xfStart;
        }

        for (int ch = 0; ch < outChans; ++ch)
        {
            const float* src = buffer.getReadPointer (juce::jmin (ch, srcChans - 1));
            float sample = readInterp (src, srcLen, position);
            if (inXf)
                sample = sample * gOut + readInterp (src, srcLen, headPos) * gIn;
            out.addSample (ch, i, sample * gain * layerGain);
        }

        position += ratio;
        if (position >= srcLen)
            position -= xfStart;   // continue from where the head blend left off
    }

    if (gain <= 0.0001f && targetGain <= 0.0001f)
        active = false;
}

//==============================================================================
void AuxVoice::render (juce::AudioBuffer<float>& out, int numSamples,
                       double deviceSampleRate, float releasePerSample)
{
    if (! active || buffer.getNumSamples() == 0)
        return;

    const double ratio = sourceSampleRate / deviceSampleRate;
    const int srcLen = buffer.getNumSamples();
    const int srcChans = buffer.getNumChannels();
    const int outChans = out.getNumChannels();
    const float attackPerSample = 1.0f / (float) (0.02 * deviceSampleRate);   // 20 ms anti-click

    const bool loop = looping.load();
    const double xf = loop ? juce::jmin ((double) srcLen * 0.25, (double) gLoopBlendSeconds.load() * sourceSampleRate) : 0.0;
    const double xfStart = (double) srcLen - xf;

    for (int i = 0; i < numSamples; ++i)
    {
        if (gain < targetGain)      gain = juce::jmin (targetGain, gain + attackPerSample);
        else if (gain > targetGain) gain = juce::jmax (targetGain, gain - releasePerSample);

        const bool inXf = xf > 1.0 && position >= xfStart;
        float gOut = 1.0f, gIn = 0.0f;
        double headPos = 0.0;
        if (inXf)
        {
            const double t = juce::jlimit (0.0, 1.0, (position - xfStart) / xf);
            gOut = (float) std::cos (t * juce::MathConstants<double>::halfPi);
            gIn  = (float) std::sin (t * juce::MathConstants<double>::halfPi);
            headPos = position - xfStart;
        }

        const float vol = volume.load();
        for (int ch = 0; ch < outChans; ++ch)
        {
            const float* src = buffer.getReadPointer (juce::jmin (ch, srcChans - 1));
            float sample = readInterp (src, srcLen, position);
            if (inXf)
                sample = sample * gOut + readInterp (src, srcLen, headPos) * gIn;
            out.addSample (ch, i, sample * gain * vol);
        }

        position += ratio;
        if (position >= srcLen)
        {
            if (loop)
                position -= xfStart;   // continue from where the head blend left off
            else
            {
                active = false;
                gain = 0.0f;
                targetGain = 0.0f;
                return;
            }
        }
    }

    if (gain <= 0.0001f && targetGain <= 0.0001f)
        active = false;
}

//==============================================================================
// Naming lives in UserContent.h so it can be tested without launching the app.
using usercontent::splitNameAndKey;

//==============================================================================
// Locates the sound library. Walks upward from the running binary (so it works
// from inside a .vst3/.component bundle), then falls back to the shared
// per-machine library the installer writes. First existing folder wins.
// A "Stems" subfolder inside the library acts as a TEST library: when it
// contains audio, the app loads from it instead (same layout: pads in the
// root, fx/ and textures/ inside). Rename or delete it to go back.
static juce::File preferTestLibrary (juce::File dir)
{
    const auto stems = dir.getChildFile ("Stems");
    if (! stems.isDirectory()) return dir;
    const char* audio = "*.flac;*.wav;*.mp3;*.ogg;*.aiff";
    const int n = stems.getNumberOfChildFiles (juce::File::findFiles, audio)
                + stems.getChildFile ("fx").getNumberOfChildFiles (juce::File::findFiles, audio)
                + stems.getChildFile ("textures").getNumberOfChildFiles (juce::File::findFiles, audio);
    return n > 0 ? stems : dir;   // only an actual test library takes over
}

static juce::File findPresetsDir()
{
    // sounds bundled inside the app itself (iOS app root / macOS .app Resources)
    const auto app = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
    for (auto c : { app.getChildFile ("presets"),
                    app.getChildFile ("Contents").getChildFile ("Resources").getChildFile ("presets") })
        if (c.isDirectory()) return preferTestLibrary (c);

    auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    for (int up = 0; up < 6 && dir.exists(); ++up)
    {
        const auto candidate = dir.getChildFile ("presets");
        // Version 1 up to 1.1.7 kept its sounds beside the installed plug-ins.
        const auto above = dir.getParentDirectory().getFileName();
        const bool sharedPluginFolder = above == "Common Files" || above == "Plug-Ins";
        if (candidate.isDirectory() && ! sharedPluginFolder) return preferTestLibrary (candidate);
        dir = dir.getParentDirectory();
    }

    for (auto candidate : {
        // macOS: the installer writes /Library/Application Support/Nebula Tide V2/presets
        // (JUCE's commonApplicationDataDirectory is /Library on Mac, so add both)
        juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
            .getChildFile ("Application Support").getChildFile ("Nebula Tide V2").getChildFile ("presets"),
        juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("Application Support").getChildFile ("Nebula Tide V2").getChildFile ("presets"),
        juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
            .getChildFile ("Nebula Tide V2").getChildFile ("presets"),           // ProgramData / Library
        juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
            .getChildFile ("Nebula Tide V2").getChildFile ("presets"),           // Program Files install
        juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("Nebula Tide V2").getChildFile ("presets") })        // per-user
        if (candidate.isDirectory()) return preferTestLibrary (candidate);

    return {};
}

juce::File NebulaTideProcessor::userLibraryDir()
{
    return productDataDir().getChildFile ("Library");
}

void NebulaTideProcessor::reloadLibrary()
{
    stopAll();
    // A decode in flight is reading the containers scanPresets() deletes.
    loadPool.removeAllJobs (true, 30000);
    scanPresets();          // clears and rescans pads, fx, textures, manifest
}

#if JUCE_ANDROID
 #include <android/asset_manager.h>
 #include <android/asset_manager_jni.h>

// Copies the encrypted container out of the APK assets into the app's private
// data folder on first launch. Runs on a background thread.
bool NebulaTideProcessor::installBundledLibrary (std::function<void (double)> progress)
{
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (env == nullptr || context.get() == nullptr) return false;

    jclass ctxClass = env->GetObjectClass (context.get());
    jmethodID getAssets = env->GetMethodID (ctxClass, "getAssets", "()Landroid/content/res/AssetManager;");
    jobject assetMgrObj = env->CallObjectMethod (context.get(), getAssets);
    AAssetManager* mgr = AAssetManager_fromJava (env, assetMgrObj);
    if (mgr == nullptr) return false;

    const auto dest = userLibraryDir().getParentDirectory();   // .../Nebula Tide/
    dest.createDirectory();
    const auto target = dest.getChildFile ("NebulaTide.ntlib");

    // Written under another name and renamed only once complete, so a copy cut
    // short (app closed, phone full) is never mistaken for the library.
    const auto partial = dest.getChildFile ("NebulaTide.ntlib.part");

    bool ok = false;
    if (AAsset* a = AAssetManager_open (mgr, "NebulaTide.ntlib", AASSET_MODE_STREAMING))
    {
        const juce::int64 expected = (juce::int64) AAsset_getLength64 (a);
        const juce::int64 total = juce::jmax ((juce::int64) 1, expected);
        partial.deleteFile();
        juce::int64 written = 0;
        bool writeFailed = false;
        {
            juce::FileOutputStream out (partial);
            if (out.openedOk())
            {
                std::vector<char> buf (1 << 16);
                int n;
                while ((n = AAsset_read (a, buf.data(), buf.size())) > 0)
                {
                    if (! out.write (buf.data(), (size_t) n)) { writeFailed = true; break; }
                    written += n;
                    if (progress) progress ((double) written / (double) total);
                }
                out.flush();
                writeFailed = writeFailed || out.getStatus().failed();
            }
            else
            {
                writeFailed = true;
            }
        }
        AAsset_close (a);

        if (! writeFailed && written > 0 && written == expected)
        {
            target.deleteFile();
            ok = partial.moveFileTo (target);
        }
        if (! ok)
            partial.deleteFile();
    }
    env->DeleteLocalRef (assetMgrObj);
    return ok;
}

// (legacy loose-file installer, kept for reference)
bool NebulaTideProcessor::installBundledLooseFiles (std::function<void (double)> progress)
{
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (env == nullptr || context.get() == nullptr) return false;

    jclass ctxClass = env->GetObjectClass (context.get());
    jmethodID getAssets = env->GetMethodID (ctxClass, "getAssets", "()Landroid/content/res/AssetManager;");
    jobject assetMgrObj = env->CallObjectMethod (context.get(), getAssets);
    AAssetManager* mgr = AAssetManager_fromJava (env, assetMgrObj);
    if (mgr == nullptr) return false;

    const juce::File dest = userLibraryDir();
    dest.createDirectory();
    const char* dirs[] = { "presets", "presets/fx", "presets/textures" };

    int total = 0;
    for (auto* d : dirs)
        if (AAssetDir* ad = AAssetManager_openDir (mgr, d))
        {
            while (AAssetDir_getNextFileName (ad) != nullptr) ++total;
            AAssetDir_close (ad);
        }

    int done = 0;
    std::vector<char> buf (1 << 16);
    for (auto* d : dirs)
    {
        AAssetDir* ad = AAssetManager_openDir (mgr, d);
        if (ad == nullptr) continue;
        const juce::String sub = juce::String (d).fromFirstOccurrenceOf ("presets", false, false).trimCharactersAtStart ("/");
        while (const char* name = AAssetDir_getNextFileName (ad))
        {
            const juce::String assetPath = juce::String (d) + "/" + name;
            if (AAsset* a = AAssetManager_open (mgr, assetPath.toRawUTF8(), AASSET_MODE_STREAMING))
            {
                auto target = (sub.isEmpty() ? dest : dest.getChildFile (sub)).getChildFile (name);
                target.getParentDirectory().createDirectory();
                target.deleteFile();
                juce::FileOutputStream out (target);
                if (out.openedOk())
                {
                    int n;
                    while ((n = AAsset_read (a, buf.data(), buf.size())) > 0)
                        out.write (buf.data(), (size_t) n);
                }
                AAsset_close (a);
            }
            ++done;
            if (progress) progress (total > 0 ? (double) done / (double) total : 1.0);
        }
        AAssetDir_close (ad);
    }
    env->DeleteLocalRef (assetMgrObj);
    return done > 0;
}
#else
bool NebulaTideProcessor::installBundledLibrary (std::function<void (double)>) { return false; }
#endif

// Where the app looked for its library — shown in the "not found" panel so a
// single screenshot from a user tells us exactly what went wrong.
juce::String NebulaTideProcessor::librarySearchReport()
{
    juce::StringArray lines;
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    lines.add ("binary: " + exe.getFullPathName());

    const auto pick = userChosenLibraryDir();
    lines.add ("chosen folder: " + (pick == juce::File() ? juce::String ("(none set)")
                                                         : pick.getFullPathName()));
    for (auto base : { defaultLibraryDir(),
                       juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                           .getChildFile ("Application Support").getChildFile ("Nebula Tide"),
                       juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                           .getChildFile ("Nebula Tide"),
                       juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                           .getChildFile ("Application Support").getChildFile ("Nebula Tide") })
        lines.add ((base.isDirectory() ? juce::String ("found dir: ") : juce::String ("missing:   ")) + base.getFullPathName());
    return lines.joinIntoString ("\n");
}

// For checking an installed copy: with NEBULA_SOUND_REPORT set to a file name,
// each instance adds a line saying which library it found and what is in it.
// Without the variable, which is always so for customers, nothing happens.
static void writeSoundReport (const juce::String& line)
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("NEBULA_SOUND_REPORT", {});
    if (juce::File::isAbsolutePath (path))
        juce::File (path).appendText (line + "\n", false, false, "\n");
}

//==============================================================================
NebulaTideProcessor::NebulaTideProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "params", createLayout())
{
    formatManager.registerBasicFormats();
    // Slots 0-1 carry the main preset, 2-3 the blended second.
    for (int i = 0; i < maxVoices; ++i)
        voices[i].layer = i / 2;
    scanPresets();
    applyDefaultBindings();
    {
        int pads = 0;
        for (const auto& g : presets)
            if (! g.isUser) for (const auto& k : g.keys)
                if (k.isValid()) ++pads;
        const int fx = [&] { int n = 0; for (const auto& s : getAuxSounds (0)) if (! isUserAux (s)) ++n; return n; }(), tex = [&] { int n = 0; for (const auto& s : getAuxSounds (1)) if (! isUserAux (s)) ++n; return n; }();
        const auto libs = findLibraryFiles();
        writeSoundReport (juce::String (JucePlugin_Name) + " " NEBULA_VERSION
                          + " | " + juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName()
                          + " | sounds=" + juce::String (pads + fx + tex)
                          + " pads=" + juce::String (pads) + " fx=" + juce::String (fx) + " textures=" + juce::String (tex)
                          + " | " + (libs.isEmpty() ? juce::String ("no library") : libs.getFirst().getFullPathName()));
    }
    // in a DAW, piano-roll notes should gate the pad like a sampler does;
    // standalone performers usually want tap-and-sustain
    noteGate.store (wrapperType != wrapperType_Standalone);
}

//==============================================================================
// MIDI mapping

static const char* const midiParamIds[6] = { "volume", "pan", "rmix", "rsize", "rdamp", "fade" };

// v2 adds continuous actions at the end of the list rather than in the middle,
// so MIDI maps saved by v1 still load against the right actions.
static const char* paramIdForAction (int a)
{
    if (a >= 0 && a < 6) return midiParamIds[a];
    if (a == 34)         return "shim";
    if (a == 35)         return "shimbloom";
    if (a == 38)         return "blend";
    return nullptr;
}

const char* NebulaTideProcessor::midiActionName (int action)
{
    static const char* names[numMidiActions] = {
        "Volume", "Pan", "Reverb Mix", "Reverb Size", "Reverb Damp", "Crossfade",
        "FX Star Toggle", "Texture Star Toggle", "Stop Everything",
        "Next Preset", "Previous Preset", "Next FX Sound", "Next Texture",
        "Pad Play / Stop",
        "Key C", "Key Db", "Key D", "Key Eb", "Key E", "Key F",
        "Key Gb", "Key G", "Key Ab", "Key A", "Key Bb", "Key B",
        "Select Preset 1", "Select Preset 2", "Select Preset 3", "Select Preset 4",
        "Select Preset 5", "Select Preset 6", "Select Preset 7", "Select Preset 8",
        "Shimmer", "Shimmer Bloom",
        "FX Volume", "Texture Volume",
        "Blend", "Setlist Next", "Setlist Back"
    };
    return (action >= 0 && action < numMidiActions) ? names[action] : "";
}

void NebulaTideProcessor::applyDefaultBindings()
{
    auto cc   = [] (int n) { return 0x200 | 0x100 | n; };
    auto note = [] (int n) { return 0x200 | n; };
    binding[0].store (cc (7));     // volume
    binding[1].store (cc (10));    // pan
    binding[2].store (cc (91));    // reverb mix
    binding[6].store (note (24));  // C1  fx toggle
    binding[7].store (note (25));  // C#1 texture toggle
    binding[8].store (note (28));  // E1  stop all
    binding[11].store (note (26)); // D1  next fx
    binding[12].store (note (27)); // D#1 next texture
    // Setlist stepping on CC 80 and 81, the general-purpose buttons most
    // footswitches offer. Not the sustain pedal: the app drops that on purpose.
    binding[39].store (cc (80));   // setlist next
    binding[40].store (cc (81));   // setlist back
}

juce::String NebulaTideProcessor::bindingText (int action) const
{
    const int b = (action >= 0 && action < numMidiActions) ? binding[action].load() : 0;
    if ((b & 0x200) == 0) return "-";
    const int num = b & 0xFF;
    return (b & 0x100) != 0 ? "CC " + juce::String (num)
                            : "Note " + juce::MidiMessage::getMidiNoteName (num, true, true, 3);
}

void NebulaTideProcessor::runMidiCommand (int action)
{
    switch (action)
    {
        case 6:  toggleAux (0); break;
        case 7:  toggleAux (1); break;
        case 8:  stopAll(); break;
        case 9:  if (! presets.isEmpty()) selectPad ((lastPad.load() + 1) % presets.size()); break;
        case 10: if (! presets.isEmpty()) selectPad ((lastPad.load() - 1 + presets.size()) % presets.size()); break;
        case 11: { const int n = getAuxSounds (0).size();
                   if (n > 0) { const int i = (getAuxIndex (0) + 1) % n;
                                if (isAuxPlaying (0)) triggerAux (0, i); else setAuxIndex (0, i); } break; }
        case 12: { const int n = getAuxSounds (1).size();
                   if (n > 0) { const int i = (getAuxIndex (1) + 1) % n;
                                if (isAuxPlaying (1)) triggerAux (1, i); else setAuxIndex (1, i); } break; }
        case 13:                                   // pad play / stop
            if (currentPad.load() >= 0) stopAll();
            else if (! presets.isEmpty()) selectPad (juce::jlimit (0, presets.size() - 1, lastPad.load()));
            break;
        case 39: if (onSetlistStep) onSetlistStep (1);  break;
        case 40: if (onSetlistStep) onSetlistStep (-1); break;
        default:
            if (action >= 14 && action <= 25)      // musical keys
                keyCommand (action - 14);
            else if (action >= 26 && action <= 33) // direct preset select
                if (action - 26 < presets.size())
                    selectPad (action - 26);
            break;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout NebulaTideProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<P> ("volume",  "Volume",       0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<P> ("pan",     "Pan",         -1.0f, 1.0f, 0.0f));
    layout.add (std::make_unique<P> ("fade",    "Crossfade",    0.5f, 12.0f, 4.0f));
    layout.add (std::make_unique<P> ("rmix",    "Reverb Mix",   0.0f, 1.0f, 0.4f));
    layout.add (std::make_unique<P> ("rsize",   "Reverb Size",  0.0f, 1.0f, 0.85f));
    layout.add (std::make_unique<P> ("rdamp",   "Reverb Damp",  0.0f, 1.0f, 0.45f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        "rtype", "Reverb Type", juce::StringArray { "Room", "Plate", "Hall" }, 2)); // default Hall

    // ── v2: shimmer. Defaults to 0 so an upgraded v1 session sounds identical.
    layout.add (std::make_unique<P> ("shim",      "Shimmer",       0.0f, 1.0f, 0.0f));
    layout.add (std::make_unique<P> ("shimbloom", "Shimmer Bloom", 0.0f, 1.0f, 0.55f));
    layout.add (std::make_unique<P> ("shimtone",  "Shimmer Tone",  0.0f, 1.0f, 0.45f));
    layout.add (std::make_unique<P> ("shimsize",  "Shimmer Size",  0.0f, 1.0f, 0.70f));
    layout.add (std::make_unique<P> ("shimdensity", "Shimmer Density", 0.0f, 1.0f, 0.75f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        "shimmanual", "Shimmer Manual", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        "shimpitch", "Shimmer Pitch",
        juce::StringArray { "Octave", "Fifth", "Octave + Fifth", "High", "Sub + Octave" }, 0));

    // ── 2.1: a second preset blended under the first. Defaults leave a 2.0
    // session as it was.
    layout.add (std::make_unique<P> ("blend", "Blend", 0.0f, 1.0f, 0.35f));
    return layout;
}

void NebulaTideProcessor::applyReverbPreset (ReverbType type)
{
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    switch (type)
    {
        case ReverbType::room:  set ("rsize", 0.35f); set ("rdamp", 0.55f); break;
        case ReverbType::plate: set ("rsize", 0.60f); set ("rdamp", 0.15f); break;
        case ReverbType::hall:  set ("rsize", 0.85f); set ("rdamp", 0.45f); break;
    }
    if (auto* p = apvts.getParameter ("rtype"))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) type));
}

void NebulaTideProcessor::scanPresets()
{
    presets.clear();

    auto addSource = [this] (const juce::String& stem, PresetSource src)
    {
        juce::String name;
        int key = 0;
        splitNameAndKey (stem, name, key);

        for (auto& g : presets)
            if (g.name.equalsIgnoreCase (name))
            {
                if (! g.keys[key].isValid())
                    g.keys[key] = src;
                return;
            }
        PresetGroup g;
        g.name = name;
        g.keys[key] = src;
        presets.add (g);
    };

    // Disk first — a "presets" folder near the executable always wins, so pads
    // can be updated without rebuilding the app.
    const auto presetsDir = findPresetsDir();
    usingTestLibrary = presetsDir.getFileName() == "Stems";
    if (presetsDir.isDirectory())
        for (auto& f : presetsDir.findChildFiles (juce::File::findFiles, false, "*.wav;*.mp3;*.ogg;*.flac;*.aiff;*.aif"))
        {
            PresetSource src;
            src.file = f;
            addSource (f.getFileNameWithoutExtension(), src);
        }

#if NEBULA_HAS_EMBEDDED_PRESETS
    // Embedded audio fills any slots the disk didn't provide.
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        int size = 0;
        const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        if (data == nullptr) continue;

        const juce::String orig (BinaryData::getNamedResourceOriginalFilename (BinaryData::namedResourceList[i]));
        const auto ext = orig.fromLastOccurrenceOf (".", false, false).toLowerCase();
        if (ext != "wav" && ext != "mp3" && ext != "ogg" && ext != "flac" && ext != "aiff")
            continue;

        PresetSource src;
        src.data = data;
        src.dataSize = size;
        addSource (orig.upToLastOccurrenceOf (".", false, false), src);
    }
#endif

    // ── encrypted containers: used when no plain folder supplied the sounds ──
    fxSounds.clear();
    texSounds.clear();
    if (presets.isEmpty())
    {
        libraries.clear();
        juce::File libraryFolder;
        for (auto& lib : findLibraryFiles())
        {
            auto reader = std::make_unique<ntlib::Reader>();
            if (! reader->open (lib)) continue;

            // One folder supplies the library. Adding a second one, such as
            // version 1's, would list its effects and textures twice.
            if (! libraries.isEmpty() && lib.getParentDirectory() != libraryFolder) break;
            libraryFolder = lib.getParentDirectory();

            for (const auto& e : reader->getEntries())
            {
                const auto name = e.path.fromLastOccurrenceOf ("/", false, false);
                if (name.equalsIgnoreCase ("manifest.json")) continue;

                PresetSource src;
                src.libEntry = e.path;
                const auto stem = name.upToLastOccurrenceOf (".", false, false);

                if (e.path.startsWithIgnoreCase ("fx/"))
                    fxSounds.add ({ stem.replaceCharacters ("_-", "  "), {}, e.path });
                else if (e.path.startsWithIgnoreCase ("textures/"))
                    texSounds.add ({ stem.replaceCharacters ("_-", "  "), {}, e.path });
                else if (! e.path.containsChar ('/'))
                    addSource (stem, src);
            }
            libraries.add (reader.release());
        }
    }

    applyManifest();

    // The shipped library is loaded above; the person's own presets are added
    // on top of it, never instead of it. Scanning them before this point would
    // have made one user preset suppress the whole encrypted container, since
    // that is only opened when nothing else supplied any sounds.
    scanUserContent();

    // ── FX / texture sounds from a plain folder (author mode) ──
    if (presetsDir.isDirectory())
    {
        auto scanCat = [] (const juce::File& sub, juce::Array<AuxSound>& into)
        {
            if (! sub.isDirectory()) return;
            for (auto& f : sub.findChildFiles (juce::File::findFiles, false, "*.wav;*.mp3;*.ogg;*.flac;*.aiff"))
                into.add ({ f.getFileNameWithoutExtension().replaceCharacters ("_-", "  "), f, {} });
        };
        scanCat (presetsDir.getChildFile ("fx"), fxSounds);
        scanCat (presetsDir.getChildFile ("textures"), texSounds);
    }
}

// Every .ntlib the app can see: beside/inside its own bundle first (so a plugin
// always finds the copy shipped with it), then the shared install location.
// The path the person picked, remembered across launches and shared by the
// app and every plugin format. Kept with the other per-user settings rather
// than in the library folder, which may be the very thing that is missing.
static juce::File libraryPointerFile()
{
    return productDataDir().getChildFile ("library-path.txt");
}

juce::File NebulaTideProcessor::userChosenLibraryDir()
{
    const auto f = libraryPointerFile();
    if (! f.existsAsFile()) return {};
    const juce::File dir (f.loadFileAsString().trim());
    if (! dir.isDirectory()) return {};

    // Installers up to 2.2.4 always wrote this file, so the folder shared with
    // version 1 is not a choice anyone made. Once version 2 has its own copy,
    // that is the one to use.
    if (dir == sharedLibraryDir()
        && defaultLibraryDir().getNumberOfChildFiles (juce::File::findFiles, "*.ntlib") > 0)
        return {};
    return dir;
}

void NebulaTideProcessor::setUserChosenLibraryDir (const juce::File& dir)
{
    const auto f = libraryPointerFile();
    f.getParentDirectory().createDirectory();
    if (dir == juce::File()) f.deleteFile();
    else                     f.replaceWithText (dir.getFullPathName());
}

static juce::File machineLibraryDir (const char* product)
{
    const auto common = juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory);
   #if JUCE_MAC
    return common.getChildFile ("Application Support").getChildFile (product);   // /Library/...
   #else
    return common.getChildFile (product);                                        // ProgramData
   #endif
}

juce::File NebulaTideProcessor::defaultLibraryDir() { return machineLibraryDir ("Nebula Tide V2"); }

// Version 1's folder, which version 2 also used up to 2.2.4.
juce::File NebulaTideProcessor::sharedLibraryDir()  { return machineLibraryDir ("Nebula Tide"); }

juce::File NebulaTideProcessor::currentLibraryFile()
{
    const auto all = findLibraryFiles();
    return all.isEmpty() ? juce::File() : all.getFirst();
}

juce::Array<juce::File> NebulaTideProcessor::findLibraryFiles()
{
    juce::Array<juce::File> found;
    auto addFrom = [&found] (const juce::File& dir)
    {
        if (! dir.isDirectory()) return;
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.ntlib"))
            if (! found.contains (f)) found.add (f);
    };

    // A folder the person chose themselves is searched first and wins: it is
    // the deliberate answer to whatever went wrong with the install.
    addFrom (userChosenLibraryDir());

    // inside this binary's bundle (VST3/AU/app), walking up a few levels
    auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    for (int up = 0; up < 6 && dir.exists(); ++up)
    {
        addFrom (dir);
        addFrom (dir.getChildFile ("Resources"));
        addFrom (dir.getChildFile ("Contents").getChildFile ("Resources"));
        addFrom (dir.getChildFile ("sounds"));
        dir = dir.getParentDirectory();
    }

    // the app bundle itself (iOS/macOS standalone)
    const auto app = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
    addFrom (app);
    addFrom (app.getChildFile ("Contents").getChildFile ("Resources"));

    // shared install locations
    const auto common = juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory);
    const auto user   = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    addFrom (defaultLibraryDir());

    // Only for a copy updated without its installer: version 1's folder, which
    // version 2 shared up to 2.2.4.
    for (auto base : { common, user })
    {
        addFrom (base.getChildFile ("Nebula Tide"));
        addFrom (base.getChildFile ("Application Support").getChildFile ("Nebula Tide"));
    }
    addFrom (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                 .getChildFile ("Nebula Tide"));

   #if JUCE_ANDROID
    // Where installBundledLibrary() unpacks the library on first launch. It was
    // never searched, so even a successful copy would not have been found.
    addFrom (userLibraryDir().getParentDirectory());
   #endif

    return found;
}

// Reads presets/manifest.json (authored in Nebula Forge) and applies colour,
// reverb defaults, and ordering to the scanned preset groups.
void NebulaTideProcessor::applyManifest()
{
    juce::String text;

    const auto manifest = findPresetsDir().getChildFile ("manifest.json");
    if (manifest.existsAsFile())
        text = manifest.loadFileAsString();

    if (text.isEmpty())                       // from an encrypted container
        for (auto* lib : libraries)
        {
            const auto block = lib->read ("manifest.json");
            if (block.getSize() > 0)
            {
                text = juce::String::fromUTF8 ((const char*) block.getData(), (int) block.getSize());
                break;
            }
        }

#if NEBULA_HAS_EMBEDDED_PRESETS
    if (text.isEmpty())
    {
        int size = 0;
        if (const char* data = BinaryData::getNamedResource ("manifest_json", size))
            text = juce::String::fromUTF8 (data, size);
    }
#endif

    if (text.isEmpty())
        return;

    const auto parsed = juce::JSON::parse (text);
    const auto* arr = parsed.getProperty ("presets", {}).getArray();
    if (arr == nullptr)
        return;

    juce::Array<PresetGroup> ordered;
    for (const auto& entry : *arr)
    {
        const juce::String name = entry.getProperty ("name", "").toString()
                                       .replaceCharacters ("_-", "  ").trim();
        for (int i = 0; i < presets.size(); ++i)
        {
            if (! presets.getReference (i).name.equalsIgnoreCase (name))
                continue;

            auto g = presets.getReference (i);
            const juce::String hex = entry.getProperty ("colour", "").toString();
            if (hex.startsWithChar ('#') && hex.length() == 7)
                g.colour = juce::Colour::fromString ("ff" + hex.substring (1));

            g.defaultFx  = entry.getProperty ("fx", "").toString();
            g.defaultTex = entry.getProperty ("texture", "").toString();

            const auto rv = entry.getProperty ("reverb", {});
            if (rv.isObject())
            {
                g.hasReverbDefaults = true;
                const juce::String type = rv.getProperty ("type", "hall").toString();
                g.rType = type == "room" ? 0 : (type == "plate" ? 1 : 2);
                g.rMix  = (float) (double) rv.getProperty ("mix",  0.4);
                g.rSize = (float) (double) rv.getProperty ("size", 0.85);
                g.rDamp = (float) (double) rv.getProperty ("damp", 0.45);
            }

            ordered.add (g);
            presets.remove (i);
            break;
        }
    }

    // any groups not in the manifest keep default styling, listed after
    for (auto& g : presets)
        ordered.add (g);
    presets = std::move (ordered);
}

void NebulaTideProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    deviceSampleRate = sampleRate;
    reverb.setSampleRate (sampleRate);
    shimmerFx.prepare (sampleRate);

    // Sized and zeroed before any audio arrives, so nothing downstream can
    // read scratch memory that has not been written yet.
    const int block = juce::jmax (1, samplesPerBlock);
    dryBuf.setSize (2, block);    dryBuf.clear();
    wetBuf.setSize (2, block);    wetBuf.clear();
    shimReturn.setSize (2, block); shimReturn.clear();
    dryGainSm.reset (sampleRate, 0.01);
    wetGainSm.reset (sampleRate, 0.01);
}

// Audio comes either from a plain file (author mode) or is decrypted out of the
// container into memory — it is never written to disk in playable form.
juce::AudioFormatReader* NebulaTideProcessor::createReaderFor (const PresetSource& src)
{
    if (src.file.existsAsFile())
        return formatManager.createReaderFor (src.file);

    if (src.data != nullptr)
        return formatManager.createReaderFor (
            std::make_unique<juce::MemoryInputStream> (src.data, (size_t) src.dataSize, false));

    if (src.libEntry.isNotEmpty())
        for (auto* lib : libraries)
        {
            auto block = lib->read (src.libEntry);
            if (block.getSize() > 0)
                return formatManager.createReaderFor (
                    std::make_unique<juce::MemoryInputStream> (std::move (block)));
        }
    return nullptr;
}

juce::AudioFormatReader* NebulaTideProcessor::createReaderFor (const AuxSound& s)
{
    if (s.file.existsAsFile())
        return formatManager.createReaderFor (s.file);

    if (s.libEntry.isNotEmpty())
        for (auto* lib : libraries)
        {
            auto block = lib->read (s.libEntry);
            if (block.getSize() > 0)
                return formatManager.createReaderFor (
                    std::make_unique<juce::MemoryInputStream> (std::move (block)));
        }
    return nullptr;
}

float NebulaTideProcessor::fadeSecondsFor (const char* paramId) const
{
    if (auto* p = apvts.getRawParameterValue (paramId))
        return juce::jmax (0.01f, p->load());
    return 4.0f;
}

void NebulaTideProcessor::fadeOutLayer (int layer, float seconds)
{
    const juce::SpinLock::ScopedLockType sl (voiceLock);
    const float rate = 1.0f / (float) juce::jmax (1.0, (double) seconds * deviceSampleRate);
    for (auto& v : voices)
        if (v.layer == layer) { v.targetGain = 0.0f; v.rate = rate; }
    (layer == 0 ? padLoadGen : blendLoadGen).fetch_add (1);   // and drop one still loading
}

void NebulaTideProcessor::startSource (const PresetSource& src, int layer, float seconds)
{
    // Decode on the worker thread: the current sound keeps playing untouched,
    // and the crossfade begins the moment the new buffer is ready.
    // Each layer has its own generation counter, so starting the second
    // preset does not cancel a load of the first that is still in flight.
    layer = juce::jlimit (0, 1, layer);
    clearFinishedSleepTimer();
    auto& genCounter = (layer == 0) ? padLoadGen : blendLoadGen;
    const int gen = genCounter.fetch_add (1) + 1;
    const PresetSource source = src;
    if (seconds < 0.0f) seconds = fadeSecondsFor ("fade");
    const float rate = 1.0f / (float) juce::jmax (1.0, (double) seconds * deviceSampleRate);

    auto job = [this, source, gen, layer, rate, &genCounter]
    {
        std::unique_ptr<juce::AudioFormatReader> reader (createReaderFor (source));
        if (reader == nullptr)
            return;

        juce::AudioBuffer<float> loaded ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&loaded, 0, (int) reader->lengthInSamples, 0, true, true);

        const juce::SpinLock::ScopedLockType sl (voiceLock);
        if (gen != genCounter.load())   // stopped, or something newer was clicked
            return;

        // Where the drone has got to, taken from whichever voice is currently
        // loudest. Starting the new key from the top of its file instead makes
        // a key change sound like a restart rather than a crossfade — the pad
        // jumps back to its opening swell while the old one is mid-flow.
        double elapsedSeconds = 0.0;
        float loudest = -1.0f;
        for (auto& v : voices)
            if (v.active && v.gain > loudest)
            {
                loudest = v.gain;
                elapsedSeconds = v.sourceSampleRate > 0.0 ? v.position / v.sourceSampleRate : 0.0;
            }

        // Only this layer's voices fade: the other preset keeps playing.
        for (auto& v : voices)
            if (v.layer == layer) { v.targetGain = 0.0f; v.rate = rate; }

        // Take the quieter of the layer's two slots. Round-robin would
        // overwrite whichever came next even if it was still at full level,
        // cutting it dead mid-fade — audible as a jump whenever chords moved
        // faster than the crossfade.
        const int first = layer * 2;
        int slot = first;
        if (voices[first + 1].gain < voices[first].gain)
            slot = first + 1;

        auto& v = voices[slot];
        v.layer = layer;
        v.rate = rate;
        std::swap (v.buffer, loaded);   // the old audio is freed after the lock
        v.sourceSampleRate = reader->sampleRate;

        const int len = v.buffer.getNumSamples();
        double pos = elapsedSeconds * v.sourceSampleRate;
        if (len > 0)
            pos = std::fmod (juce::jmax (0.0, pos), (double) len);
        v.position = (loudest > 0.0f) ? pos : 0.0;

        v.gain = 0.0f;
        v.targetGain = 1.0f;
        v.active = true;
    };

    if (offlineMode.load()) job();      // bounce: decode now, block until ready
    else loadPool.addJob (job);         // live: decode in the background
}

void NebulaTideProcessor::selectPad (int index)
{
    if (index < 0 || index >= presets.size())
        return;
    auto& g = presets.getReference (index);

    int key = currentKey.load();
    if (! g.hasKey (key))
        key = g.firstAvailableKey();
    if (key < 0)
        return;

    pendingRestorePad.store (-1);
    startSource (g.keys[key], 0);
    currentPad.store (index);
    currentKey.store (key);
    lastPad.store (index);

    // The blended second preset follows into the same key, or sits out of
    // any key it does not have.
    const int b = blendPad.load();
    if (b >= 0 && b < presets.size() && b != index && presets.getReference (b).hasKey (key))
        startSource (presets.getReference (b).keys[key], 1);
    else
        fadeOutLayer (1, fadeSecondsFor ("fade"));

    // apply the preset's authored reverb defaults (from Nebula Forge)
    if (g.hasReverbDefaults)
    {
        auto set = [this] (const char* id, float v)
        {
            if (auto* prm = apvts.getParameter (id))
                prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        };
        set ("rmix",  g.rMix);
        set ("rsize", g.rSize);
        set ("rdamp", g.rDamp);
        if (auto* prm = apvts.getParameter ("rtype"))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) g.rType));
    }

    // arm (or hot-swap) the stars to this preset's authored default sounds
    auto applyAuxDefault = [this] (int cat, const juce::String& fileName)
    {
        if (fileName.isEmpty()) return;
        const auto stem = fileName.upToLastOccurrenceOf (".", false, false)
                              .replaceCharacters ("_-", "  ").trim();
        const auto& list = getAuxSounds (cat);
        for (int i = 0; i < list.size(); ++i)
        {
            if (! list.getReference (i).file.getFileName().equalsIgnoreCase (fileName)
                && ! list.getReference (i).name.equalsIgnoreCase (stem))
                continue;
            if (i != getAuxIndex (cat))
            {
                if (isAuxPlaying (cat)) triggerAux (cat, i);   // playing → crossfade to it
                else                    setAuxIndex (cat, i);  // idle → just arm it
            }
            return;
        }
    };
    applyAuxDefault (0, g.defaultFx);
    applyAuxDefault (1, g.defaultTex);
}

void NebulaTideProcessor::selectKey (int keyIndex)
{
    if (keyIndex < 0 || keyIndex >= 12)
        return;

    const int pad = currentPad.load();
    if (pad < 0)                          // nothing playing: just arm the key
    {
        currentKey.store (keyIndex);
        return;
    }

    auto& g = presets.getReference (pad);
    if (! g.hasKey (keyIndex))
        return;                           // this pad has no variant in that key

    startSource (g.keys[keyIndex], 0);
    currentKey.store (keyIndex);

    // The blended second preset moves with it, or sits out of a key it
    // does not have.
    const int b = blendPad.load();
    if (b >= 0 && b < presets.size() && b != pad && presets.getReference (b).hasKey (keyIndex))
        startSource (presets.getReference (b).keys[keyIndex], 1);
    else
        fadeOutLayer (1, fadeSecondsFor ("fade"));
}

void NebulaTideProcessor::setBlendPad (int index)
{
    if (index >= presets.size() || index == currentPad.load())
        index = -1;
    blendPad.store (index);

    const int pad = currentPad.load();
    if (pad < 0) return;                  // nothing playing: it starts with the pad

    const int key = currentKey.load();
    if (index >= 0 && presets.getReference (index).hasKey (key))
        startSource (presets.getReference (index).keys[key], 1);
    else
        fadeOutLayer (1, fadeSecondsFor ("fade"));
}

void NebulaTideProcessor::applySong (const setlist::Song& s, bool play)
{
    auto indexOf = [this] (const juce::String& name)
    {
        for (int i = 0; i < presets.size(); ++i)
            if (presets.getReference (i).name.equalsIgnoreCase (name)) return i;
        return -1;
    };
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };

    set ("blend", s.blend);

    const int a = indexOf (s.presetA);
    const int b = s.presetB.isNotEmpty() ? indexOf (s.presetB) : -1;
    // Order matters: the blend pad is read by selectPad, which starts both.
    blendPad.store (b >= 0 && b != a ? b : -1);
    currentKey.store (juce::jlimit (0, 11, s.key));
    if (a < 0) return;
    if (play)
        selectPad (a);
    else
        lastPad.store (a);   // armed: keyCommand() starts this pad in this key
}

void NebulaTideProcessor::triggerAux (int cat, int index)
{
    const auto& list = getAuxSounds (cat);
    if (cat < 0 || cat > 1 || index < 0 || index >= list.size())
        return;

    clearFinishedSleepTimer();

    // update selection immediately (UI), decode in the background (no freeze)
    auxIndex[cat].store (index);
    const int gen = auxLoadGen[cat].fetch_add (1) + 1;
    const AuxSound sound = list[index];

    auto job = [this, cat, sound, gen]
    {
        std::unique_ptr<juce::AudioFormatReader> reader (createReaderFor (sound));
        if (reader == nullptr)
            return;

        juce::AudioBuffer<float> loaded ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&loaded, 0, (int) reader->lengthInSamples, 0, true, true);

        const juce::SpinLock::ScopedLockType sl (voiceLock);
        if (gen != auxLoadGen[cat].load())   // stopped, or superseded by a newer click
            return;
        auto& v = auxVoices[cat];
        std::swap (v.buffer, loaded);   // the old audio is freed after the lock
        v.sourceSampleRate = reader->sampleRate;
        v.position = 0.0;
        v.gain = 0.0f;
        v.targetGain = 1.0f;
        v.active = true;
    };

    if (offlineMode.load()) job();      // bounce: decode now, block until ready
    else loadPool.addJob (job);         // live: decode in the background
}

void NebulaTideProcessor::stopAux (int cat)
{
    if (cat < 0 || cat > 1) return;
    const juce::SpinLock::ScopedLockType sl (voiceLock);
    auxLoadGen[cat].fetch_add (1);      // and drop one still loading
    auxVoices[cat].targetGain = 0.0f;
}

void NebulaTideProcessor::keyCommand (int pitchClass)
{
    if (pitchClass < 0 || pitchClass > 11 || presets.isEmpty())
        return;

    if (currentPad.load() >= 0)
    {
        selectKey (pitchClass);                    // running → crossfade to the key
    }
    else
    {
        currentKey.store (pitchClass);             // idle → start last pad in that key
        selectPad (juce::jlimit (0, presets.size() - 1, lastPad.load()));
    }
}

void NebulaTideProcessor::toggleAux (int cat)
{
    if (cat < 0 || cat > 1) return;
    if (isAuxPlaying (cat)) stopAux (cat);
    else                    triggerAux (cat, getAuxIndex (cat));
}

void NebulaTideProcessor::stopAll()
{
    const juce::SpinLock::ScopedLockType sl (voiceLock);
    // Anything still loading must not start after the stop.
    cancelLoads();
    const float rate = 1.0f / (float) juce::jmax (1.0, (double) fadeSecondsFor ("fade") * deviceSampleRate);
    for (auto& v : voices)
        { v.targetGain = 0.0f; v.rate = rate; }
    // stopping the drone takes the fx/texture stars down with it
    // (they stay independent across preset/key changes, which never call this)
    for (auto& v : auxVoices)
        v.targetGain = 0.0f;
    currentPad.store (-1);
}

void NebulaTideProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // ── offline rendering (bounce / freeze) ──
    // Live, commands hop to the message thread and audio decodes in the
    // background so nothing glitches. Offline the host races ahead of both, so
    // everything runs synchronously right here instead — blocking is fine when
    // there's no live stream to underrun.
    const bool offline = isNonRealtime();
    offlineMode.store (offline);
    if (offline)
    {
        const int restore = pendingRestorePad.exchange (-1);
        if (restore >= 0 && currentPad.load() < 0 && restore < presets.size())
            selectPad (restore);
    }
    auto dispatch = [this, offline] (std::function<void()> fn)
    {
        if (offline) fn();
        else juce::MessageManager::callAsync ([alive = std::weak_ptr<int> (lifeToken), fn = std::move (fn)]
             { if (! alive.expired()) fn(); });
    };

    // ── MIDI control ──
    // Notes C2+ (36+): pitch class = musical key. Octave 1 = control notes:
    //   24 C1 = FX star toggle · 25 C#1 = texture toggle · 26 D1 = next FX ·
    //   27 D#1 = next texture · 28 E1 = stop everything
    // Program change = preset. CC7 volume · CC10 pan · CC91 reverb mix.
    // Notes on the aux channel drive FX and textures, never the pad, so they
    // must not count toward note gating.
    auto countsAsKey = [this] (const juce::MidiMessage& msg)
    {
        if (ignoreNotes.load()) return false;
        return msg.getChannel() != auxMidiChannel && zoneOf (msg.getNoteNumber()) == 1;
    };

    const bool noNotes = ignoreNotes.load();
    const int  listen  = listenChannel.load();

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();

        // Anything from another keyboard is dropped before it can act, be
        // learned, or gate the pad. Notes in the three zones answer on their
        // zone's own channel when one is set, so a split keyboard can send
        // keys on one channel and FX on another. The aux channel is exempt:
        // that is the private route dragged MIDI clips are written to.
        const int ch = m.getChannel();
        if (ch > 0 && ch != auxMidiChannel)
        {
            int wanted = listen;
            if (m.isNoteOnOrOff())
            {
                const int zone = zoneOf (m.getNoteNumber());
                const int zoneCh = zone == 1 ? keysChannel.load()
                                 : zone == 0 ? fxChannel.load()
                                 : zone == 2 ? texChannel.load() : 0;
                if (zoneCh > 0) wanted = zoneCh;
            }
            if (wanted > 0 && ch != wanted)
                continue;
        }

        const bool isCC = m.isController();
        const bool isNote = m.isNoteOn();

        // Pedals are discarded before anything else can see them. Nebula Tide
        // has no use for sustain — the pad already sustains — and letting it
        // through meant it could be MIDI-learned by accident and, worse, fed
        // the chord follower. Sustain (64), sostenuto (66) and soft (67).
        if (isCC)
        {
            const int cc = m.getControllerNumber();
            if (cc == 64 || cc == 66 || cc == 67)
                continue;
        }

        // note gating (Kontakt-style): release of the last held KEY-zone note fades the pad
        if (m.isNoteOff() || m.isAllNotesOff())
        {
            const int n = m.getNoteNumber();
            if (m.isAllNotesOff())
            {
                // It is a controller, not a note, so it has no key zone to test:
                // what matters is whether a key was being held.
                if (heldNotes.exchange (0) > 0 && noteGate.load())
                    dispatch ([this] { if (heldNotes.load() == 0) stopAll(); });
                for (auto& h : heldKeys) h.store (false);
                continue;
            }
            if (n >= 0 && n < 128)
            {
                heldKeys[n].store (false);
                if (countsAsKey (m) && heldNotes.load() > 0) heldNotes.fetch_sub (1);
            }
            if (noteGate.load() && heldNotes.load() == 0 && countsAsKey (m))
                dispatch ([this] { if (heldNotes.load() == 0) stopAll(); });
            continue;
        }
        if (isNote)
        {
            const int n = m.getNoteNumber();
            if (n >= 0 && n < 128) heldKeys[n].store (true);
            lastNote.store (n);
            if (countsAsKey (m)) heldNotes.fetch_add (1);
        }

        if (! isCC && ! isNote && ! m.isProgramChange())
            continue;

        // MIDI learn: the next CC or note lands on the armed action
        const int target = learnTarget.load();
        if (target >= 0 && (isCC || isNote))
        {
            const int num = isCC ? m.getControllerNumber() : m.getNoteNumber();
            const int learned = 0x200 | (isCC ? 0x100 : 0) | num;

            // One controller, one job. Learning a fader that already drove
            // something else used to leave both bound, so the texture level
            // and the master volume moved together and looked like a bug.
            for (int a = 0; a < numMidiActions; ++a)
                if (a != target && binding[a].load() == learned)
                    binding[a].store (0);

            binding[target].store (learned);
            learnTarget.store (-1);
            continue;               // consumed by learn
        }

        if (m.isProgramChange())
        {
            const int prog = m.getProgramChangeNumber();
            dispatch ([this, prog] { selectPad (prog); });
            continue;
        }

        // dispatch against the binding table
        const int num = isCC ? m.getControllerNumber() : m.getNoteNumber();
        const int match = 0x200 | (isCC ? 0x100 : 0) | num;
        bool consumed = false;

        for (int a = 0; a < numMidiActions; ++a)
        {
            if (binding[a].load() != match) continue;
            consumed = true;

            if (const char* pid = paramIdForAction (a))   // continuous parameter
            {
                const float v = isCC ? (float) m.getControllerValue() / 127.0f
                                     : m.getFloatVelocity();
                if (auto* prm = apvts.getParameter (pid))
                    prm->setValueNotifyingHost (v);
            }
            // FX and texture level ride a fader like the pad does. They are not
            // plugin parameters - they belong to the two aux voices - so they
            // are set straight rather than through the parameter tree.
            else if (a == 36 || a == 37)
            {
                const float v = isCC ? (float) m.getControllerValue() / 127.0f
                                     : m.getFloatVelocity();
                setAuxVolume (a - 36, v);
            }
            else                    // command: notes fire directly; CCs on rising edge
            {
                const int v = isCC ? m.getControllerValue() : 127;
                const int prev = lastCmdVal[a].exchange (v);
                if (! isCC || (v >= 64 && prev < 64))
                    dispatch ([this, a] { runMidiCommand (a); });
            }
        }

        // ── the aux channel always wins, in either mode ──
        // FX and textures answer on their own MIDI channel, where nothing a
        // player does can reach them. Note-on starts the sound outright rather
        // than toggling, so a clip dropped on a timeline plays the same way
        // every time instead of depending on what was already running.
        if (! consumed && isNote && m.getChannel() == auxMidiChannel)
        {
            const int n = m.getNoteNumber();
            const int cat = (n >= texZoneLo) ? 1 : 0;
            const int idx = n - (cat == 1 ? texZoneLo : fxZoneLo);
            dispatch ([this, cat, idx]
            {
                if (idx >= 0 && idx < getAuxSounds (cat).size())
                    triggerAux (cat, idx);
            });
            continue;
        }

        // Unbound notes route by key zone - unless the player has said their
        // keyboard is for playing, not for driving this.
        if (! consumed && isNote && ! noNotes)
        {
            const int n = m.getNoteNumber();

            switch (zoneOf (n))
            {
                case 1:     // KEYS C3..B4 → musical key by pitch class
                {
                    const int pc = n % 12;
                    dispatch ([this, pc] { keyCommand (pc); });
                    break;
                }
                case 0:     // FX C2..B2 → one note per FX sound (C2 = first)
                {
                    const int idx = n - fxZoneLo;
                    dispatch ([this, idx]
                    {
                        if (idx < getAuxSounds (0).size())
                        {
                            if (isAuxPlaying (0) && getAuxIndex (0) == idx) stopAux (0);
                            else triggerAux (0, idx);
                        }
                    });
                    break;
                }
                case 2:     // TEXTURES C5..B5 → one note per texture (C5 = first)
                {
                    const int idx = n - texZoneLo;
                    dispatch ([this, idx]
                    {
                        if (idx < getAuxSounds (1).size())
                        {
                            if (isAuxPlaying (1) && getAuxIndex (1) == idx) stopAux (1);
                            else triggerAux (1, idx);
                        }
                    });
                    break;
                }
                default: break;
            }
        }
    }
    midi.clear();

    // Host tempo, so a dragged MIDI clip lands at the project's tempo.
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            if (const auto bpm = pos->getBpm())
                hostBpm.store (*bpm);

    buffer.clear();

    const float fadeSeconds = apvts.getRawParameterValue ("fade")->load();
    const float fadePerSample = 1.0f / (float) juce::jmax (1.0, fadeSeconds * deviceSampleRate);

    // Equal-power mix of the two presets. With no second preset the main one
    // plays at full level whatever the blend knob says.
    const float blend = blendPad.load() >= 0 ? apvts.getRawParameterValue ("blend")->load() : 0.0f;
    const float gainA = std::cos (blend * juce::MathConstants<float>::halfPi);
    const float gainB = std::sin (blend * juce::MathConstants<float>::halfPi);

    {
        const juce::SpinLock::ScopedTryLockType sl (voiceLock);
        if (sl.isLocked())
            for (auto& v : voices)
                v.render (buffer, buffer.getNumSamples(), deviceSampleRate, fadePerSample,
                          v.layer == 0 ? gainA : gainB);
    }

    // ── reverb: category shapes the space, size/damp fine-tune it ──
    const float mix  = apvts.getRawParameterValue ("rmix")->load();
    const float size = apvts.getRawParameterValue ("rsize")->load();
    const float damp = apvts.getRawParameterValue ("rdamp")->load();
    const int   type = (int) apvts.getRawParameterValue ("rtype")->load();

    juce::Reverb::Parameters rp;
    switch ((ReverbType) type)
    {
        case ReverbType::room:                      // tight, natural, mid-dark
            rp.roomSize = 0.15f + size * 0.45f;
            rp.damping  = 0.35f + damp * 0.55f;
            rp.width    = 0.72f;
            break;
        case ReverbType::plate:                     // dense, bright, ultra-wide
            rp.roomSize = 0.35f + size * 0.45f;
            rp.damping  = damp * 0.40f;
            rp.width    = 1.0f;
            break;
        case ReverbType::hall: default:             // vast, slow, smooth
            rp.roomSize = 0.55f + size * 0.45f;
            rp.damping  = 0.20f + damp * 0.55f;
            rp.width    = 1.0f;
            break;
    }
    // The reverb runs fully wet into a scratch buffer and the dry/wet balance is
    // applied afterwards. Mathematically identical to letting juce::Reverb mix
    // it (both gains are linear), but it hands us the bare tail — which is what
    // the shimmer has to feed on.
    // juce::Reverb scales dryLevel by 2 and wetLevel by 3 internally, and ramps
    // both over 10 ms. Reproducing the factors AND the ramp keeps v1's balance
    // exactly and stops the Mix knob zippering now that we mix by hand.
    dryGainSm.setTargetValue (2.0f * (1.0f - mix * 0.4f));
    wetGainSm.setTargetValue (mix * 0.7f);
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    reverb.setParameters (rp);

    const int numSamples = buffer.getNumSamples();
    const int numCh = juce::jmin (2, buffer.getNumChannels());

    // One knob drives the whole effect through the macro curve, unless the
    // player has taken the destinations over by hand (MANUAL in Settings).
    const float shimKnob = apvts.getRawParameterValue ("shim")->load();
    const bool  manual   = apvts.getRawParameterValue ("shimmanual")->load() > 0.5f;
    const auto  mac      = shimmer::macroAt (shimKnob);

    shimmerFx.setParams (manual ? shimKnob : mac.amount,
                         manual ? apvts.getRawParameterValue ("shimbloom")->load() : mac.bloom,
                         manual ? apvts.getRawParameterValue ("shimtone")->load()  : mac.tone,
                         (int) apvts.getRawParameterValue ("shimpitch")->load(),
                         manual ? apvts.getRawParameterValue ("shimsize")->load()  : mac.stack,
                         manual ? apvts.getRawParameterValue ("shimdensity")->load() : mac.density);

    dryBuf.setSize (numCh, numSamples, false, false, true);
    wetBuf.setSize (2, numSamples, false, false, true);
    for (int ch = 0; ch < numCh; ++ch)
        dryBuf.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    // The shimmer's return joins the pad at the reverb's input, so the shifted
    // tail is reverberated by the same space and rises again on the next pass.
    // That shared loop is the whole effect; a separate reverb sounds bolted on.
    // ── shimmer as an insert ──────────────────────────────────────────
    // The pad goes INTO the shifter, not past it. Feeding the shifter from the
    // reverb's wet tail instead made this a send: the pad's own sound never
    // entered the effect, so the octave and the pad never fused and it read as
    // two things playing in parallel.
    //
    // Scratch buffers are only ever read after being written, and are cleared
    // on any resize - adding an unwritten one into the reverb input is what
    // turned the shimmer into static.
    if (shimReturn.getNumChannels() != 2 || shimReturn.getNumSamples() != numSamples)
    {
        shimReturn.setSize (2, numSamples, false, false, true);
        shimReturn.clear();
    }
    if (shimSource.getNumChannels() != 2 || shimSource.getNumSamples() != numSamples)
    {
        shimSource.setSize (2, numSamples, false, false, true);
        shimSource.clear();
    }
    if (prevTail.getNumChannels() != 2 || prevTail.getNumSamples() != numSamples)
    {
        prevTail.setSize (2, numSamples, false, false, true);
        prevTail.clear();
    }

    if (shimmerFx.isActive())
    {
        // shifter input = the pad itself, plus last block's tail for the climb
        const float fb = shimmerFx.getFeedback();
        for (int ch = 0; ch < 2; ++ch)
        {
            const int src = juce::jmin (ch, numCh - 1);
            shimSource.copyFrom (ch, 0, buffer, src, 0, numSamples);
            shimSource.addFrom  (ch, 0, prevTail, ch, 0, numSamples, fb);
        }

        shimmerFx.shift (shimSource, shimReturn);

        // the shifted signal joins the pad on its way into the reverb
        for (int ch = 0; ch < numCh; ++ch)
            buffer.addFrom (ch, 0, shimReturn, ch, 0, numSamples);
    }
    else
    {
        shimReturn.clear();
        prevTail.clear();
    }

    for (int ch = 0; ch < numCh; ++ch)
        wetBuf.copyFrom (ch, 0, buffer, ch, 0, numSamples);
    if (numCh == 1)
        wetBuf.copyFrom (1, 0, buffer, 0, 0, numSamples);

    reverb.processStereo (wetBuf.getWritePointer (0), wetBuf.getWritePointer (1), numSamples);

    if (shimmerFx.isActive())
        for (int ch = 0; ch < 2; ++ch)
            prevTail.copyFrom (ch, 0, wetBuf, ch, 0, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const float dg = dryGainSm.getNextValue();
        const float wg = wetGainSm.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
            buffer.setSample (ch, i, dryBuf.getSample (ch, i) * dg
                                   + wetBuf.getSample (ch, i) * wg);
    }

    // ── FX / texture stars: post-reverb, so they ride the volume/pan knobs ──
    {
        const juce::SpinLock::ScopedTryLockType sl (voiceLock);
        if (sl.isLocked())
            for (auto& v : auxVoices)
                v.render (buffer, buffer.getNumSamples(), deviceSampleRate, fadePerSample);
    }

    // ── pan + volume (constant-power pan) ──
    const float vol = apvts.getRawParameterValue ("volume")->load();
    const float pan = apvts.getRawParameterValue ("pan")->load();
    const float panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
    const float panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);

    if (buffer.getNumChannels() >= 2)
    {
        buffer.applyGain (0, 0, buffer.getNumSamples(), vol * panL * juce::MathConstants<float>::sqrt2);
        buffer.applyGain (1, 0, buffer.getNumSamples(), vol * panR * juce::MathConstants<float>::sqrt2);
    }
    else
    {
        buffer.applyGain (vol);
    }

    // ── sleep timer ──
    {
        float target = 1.0f;
        const double end = sleepEndMs.load();
        if (end > 0.0)
        {
            // Wall clock, not sample count: a call or a headphone pull pauses
            // the audio, and the timer must not pause with it.
            const double rem = end - (double) juce::Time::currentTimeMillis();
            if (rem <= 0.0)
            {
                target = 0.0f;
                if (! sleepFired)
                {
                    sleepFired = true;
                    // Stop the voices right here, so it happens even when no
                    // editor is open to do it. A try-lock: the block is silent
                    // already, so missing a turn costs nothing.
                    const juce::SpinLock::ScopedTryLockType sl (voiceLock);
                    if (sl.isLocked())
                    {
                        for (auto& v : voices)    v.targetGain = 0.0f;
                        for (auto& v : auxVoices) v.targetGain = 0.0f;
                    }
                    cancelLoads();
                    currentPad.store (-1);
                    sleepFinished.store (true);
                }
            }
            else
            {
                sleepFired = false;
                if (rem < 120000.0)   // the last two minutes: most of the drop near the end
                    target = (float) std::pow (rem / 120000.0, 1.6);
            }
        }
        else
        {
            sleepFired = false;
        }

        if (target != sleepGain)
        {
            // Slewed and ramped across the block, so there is never a step.
            const float slew = juce::jmin (1.0f, (float) buffer.getNumSamples() / (0.05f * (float) juce::jmax (1.0, deviceSampleRate)));
            const float next = sleepGain + (target - sleepGain) * slew;
            buffer.applyGainRamp (0, buffer.getNumSamples(), sleepGain, next);
            sleepGain = std::abs (next - target) < 1.0e-4f ? target : next;
        }
        else if (sleepGain < 1.0f)
        {
            buffer.applyGain (sleepGain);
        }
    }

    // ── fade-in (night start) ──
    {
        if (const int req = fadeInRequest.exchange (0); req > 0)
            fadeInTotal = fadeInLeft = req;
        if (fadeInLeft > 0 && fadeInTotal > 0)
        {
            auto curve = [this] (int left) { const float t = 1.0f - (float) juce::jmax (0, left) / (float) fadeInTotal; return t * t; };
            const float g0 = curve (fadeInLeft);
            fadeInLeft -= buffer.getNumSamples();
            buffer.applyGainRamp (0, buffer.getNumSamples(), g0, curve (fadeInLeft));
        }
    }

    outputLevel.store (buffer.getMagnitude (0, buffer.getNumSamples()));
}

void NebulaTideProcessor::setSleepTimer (int minutes)
{
    sleepMinutes.store (juce::jmax (0, minutes));
    sleepEndMs.store (minutes > 0 ? (double) juce::Time::currentTimeMillis() + minutes * 60000.0 : 0.0);
    sleepFinished.store (false);
}

// The end of the timer holds the output at silence. Playing something is the
// person saying the night is over, so the finished timer lets go.
void NebulaTideProcessor::clearFinishedSleepTimer()
{
    if (sleepEndMs.load() > 0.0 && sleepRemainingMs() <= 0.0)
        setSleepTimer (0);
}

double NebulaTideProcessor::sleepRemainingMs() const
{
    const double end = sleepEndMs.load();
    return end > 0.0 ? juce::jmax (0.0, end - (double) juce::Time::currentTimeMillis()) : 0.0;
}

void NebulaTideProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("currentPad", currentPad.load(), nullptr);
    state.setProperty ("currentKey", currentKey.load(), nullptr);

    juce::StringArray binds;
    for (int i = 0; i < numMidiActions; ++i)
        binds.add (juce::String (binding[i].load()));
    state.setProperty ("midimap", binds.joinIntoString (","), nullptr);
    state.setProperty ("noteGate", noteGate.load(), nullptr);
    state.setProperty ("ignoreNotes", ignoreNotes.load(), nullptr);
    state.setProperty ("listenChannel", listenChannel.load(), nullptr);
    state.setProperty ("keysChannel", keysChannel.load(), nullptr);
    state.setProperty ("fxChannel", fxChannel.load(), nullptr);
    state.setProperty ("texChannel", texChannel.load(), nullptr);
    {
        const int b = blendPad.load();
        state.setProperty ("blendPreset", b >= 0 && b < presets.size() ? presets.getReference (b).name : juce::String(), nullptr);
    }
    state.setProperty ("showKeyboard", showKeyboard.load(), nullptr);
    state.setProperty ("loopBlend", (double) gLoopBlendSeconds.load(), nullptr);
    for (int c = 0; c < 2; ++c)
    {
        state.setProperty ("auxVol" + juce::String (c), auxVoices[c].volume.load(), nullptr);
        state.setProperty ("auxLoop" + juce::String (c), auxVoices[c].looping.load(), nullptr);
    }
    juce::MemoryOutputStream mos (dest, false);
    state.writeToStream (mos);
}

void NebulaTideProcessor::setStateInformation (const void* data, int size)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) size);
    if (! state.isValid()) return;
    apvts.replaceState (state);

    const juce::String map = state.getProperty ("midimap", "").toString();
    if (map.isNotEmpty())
    {
        juce::StringArray binds = juce::StringArray::fromTokens (map, ",", "");
        for (int i = 0; i < juce::jmin ((int) numMidiActions, binds.size()); ++i)
            binding[i].store (binds[i].getIntValue());
    }

    if (state.hasProperty ("noteGate"))
        noteGate.store ((bool) state.getProperty ("noteGate"));
    if (state.hasProperty ("ignoreNotes"))
        ignoreNotes.store ((bool) state.getProperty ("ignoreNotes"));
    if (state.hasProperty ("listenChannel"))
        listenChannel.store (juce::jlimit (0, 16, (int) state.getProperty ("listenChannel")));
    keysChannel.store (juce::jlimit (0, 16, (int) state.getProperty ("keysChannel", 0)));
    fxChannel.store   (juce::jlimit (0, 16, (int) state.getProperty ("fxChannel", 0)));
    texChannel.store  (juce::jlimit (0, 16, (int) state.getProperty ("texChannel", 0)));
    {
        const auto bname = state.getProperty ("blendPreset", "").toString();
        int b = -1;
        if (bname.isNotEmpty())
            for (int i = 0; i < presets.size(); ++i)
                if (presets.getReference (i).name.equalsIgnoreCase (bname)) { b = i; break; }
        blendPad.store (b);
    }
    if (state.hasProperty ("showKeyboard"))
        showKeyboard.store ((bool) state.getProperty ("showKeyboard"));
    if (state.hasProperty ("loopBlend"))
        gLoopBlendSeconds.store (juce::jlimit (0.1f, 6.0f, (float) (double) state.getProperty ("loopBlend")));

    const int pad = state.getProperty ("currentPad", -1);
    const int key = state.getProperty ("currentKey", 0);
    currentKey.store (juce::jlimit (0, 11, key));
    for (int c = 0; c < 2; ++c)
    {
        auxVoices[c].volume.store (juce::jlimit (0.0f, 1.0f,
            (float) (double) state.getProperty ("auxVol" + juce::String (c), 0.5)));
        auxVoices[c].looping.store ((bool) state.getProperty ("auxLoop" + juce::String (c), true));
    }
    if (pad >= 0)
    {
        // offline render instances never pump the message queue — processBlock
        // picks this up and restores synchronously on the first block
        pendingRestorePad.store (pad);
        // Hosts often delete an instance before the queue runs.
        juce::MessageManager::callAsync ([this, pad, alive = std::weak_ptr<int> (lifeToken)]
        {
            if (! alive.expired()) selectPad (pad);
        });
    }
}

juce::AudioProcessorEditor* NebulaTideProcessor::createEditor()
{
    return new NebulaTideEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NebulaTideProcessor();
}

//==============================================================================
// â”€â”€ User content â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// Everything a person builds themselves lives here, as plain audio in a folder
// they own. Deliberately separate from userLibraryDir(), which is where the
// Android build unpacks the SHIPPED library â€” mixing the two would put their
// pads and ours in the same place and make "delete my preset" dangerous.
//
//   <user data>/Nebula Tide/User/
//       My_Pad_C.wav, My_Pad_D.wav, ...      pads, one file per key
//       fx/           textures/               their own one-shots
//       user-presets.json                     names, colours, reverb defaults
//==============================================================================
// ── Where this product keeps its data ────────────────────────────────────
// Documents/Amanorsac Studio/<Product>/ is the company convention (Folder
// Structure Standard). One helper, so the presets, the library pointer and
// anything added later cannot drift apart from each other or from the standard.
//
// Licence files are the deliberate exception and stay in LOCALAPPDATA: they are
// DPAPI-encrypted and bound to one machine, and Documents is commonly synced to
// OneDrive, which would carry a device-bound proof to a machine it was never
// issued for.
//
// Android is the other exception. There, Documents is the phone's shared
// storage, which the app is not allowed to write to, so the first-launch copy
// of the sound library failed and every install showed "could not be
// installed". The app's own private storage is the right home on a phone.
static juce::File productDataDir()
{
   #if JUCE_ANDROID
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #else
    const auto base = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
   #endif
    return base.getChildFile ("Amanorsac Studio")
               .getChildFile ("Nebula Tide");
}

// Anything the previous layout wrote is moved across once, quietly, so an
// upgrade does not look like every user preset was deleted.
static void migrateLegacyDataOnce()
{
    static bool done = false;
    if (done) return;
    done = true;

    const auto legacy = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("Nebula Tide");
    if (! legacy.isDirectory()) return;

    const auto dest = productDataDir();
    dest.createDirectory();

    for (auto& item : legacy.findChildFiles (juce::File::findFilesAndDirectories, false))
    {
        const auto target = dest.getChildFile (item.getFileName());
        if (target.exists()) continue;              // never overwrite newer data
        if (item.isDirectory()) item.copyDirectoryTo (target);
        else                    item.copyFileTo (target);
    }
}

juce::File NebulaTideProcessor::userContentDir()
{
    migrateLegacyDataOnce();
    return productDataDir().getChildFile ("User");
}

bool NebulaTideProcessor::isUserAux (const AuxSound& s)
{
    return s.file.existsAsFile() && s.file.isAChildOf (userContentDir());
}

static juce::String sanitiseName (const juce::String& raw)
{
    // Names become file names, so anything a filesystem would refuse goes.
    auto n = raw.trim().retainCharacters (
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ()&-");
    return n.substring (0, 48).trim();
}

juce::String NebulaTideProcessor::cleanPresetName (const juce::String& raw) { return sanitiseName (raw); }

void NebulaTideProcessor::scanUserContent()
{
    const auto dir = userContentDir();
    if (! dir.isDirectory())
        return;

    const char* audio = "*.wav;*.mp3;*.ogg;*.flac;*.aiff";

    juce::Array<PresetGroup> mine;
    for (const auto& s : usercontent::scanFolder (dir))
    {
        PresetGroup g;
        g.name = s.name;
        g.isUser = true;
        for (int k = 0; k < 12; ++k)
            if (s.keys[k].existsAsFile())
                g.keys[k].file = s.keys[k];
        mine.add (g);
    }

    // colours and reverb defaults the person set in the Studio dashboard
    const auto manifest = dir.getChildFile ("user-presets.json");
    if (manifest.existsAsFile())
    {
        const auto parsed = juce::JSON::parse (manifest.loadFileAsString());
        if (const auto* arr = parsed.getProperty ("presets", {}).getArray())
            for (const auto& entry : *arr)
            {
                const juce::String name = entry.getProperty ("name", "").toString();
                for (auto& g : mine)
                {
                    if (! g.name.equalsIgnoreCase (name)) continue;
                    const juce::String hex = entry.getProperty ("colour", "").toString();
                    if (hex.startsWithChar ('#') && hex.length() == 7)
                        g.colour = juce::Colour::fromString ("ff" + hex.substring (1));
                    const auto rv = entry.getProperty ("reverb", {});
                    if (rv.isObject())
                    {
                        g.hasReverbDefaults = true;
                        const juce::String t = rv.getProperty ("type", "hall").toString();
                        g.rType = t == "room" ? 0 : (t == "plate" ? 1 : 2);
                        g.rMix  = (float) (double) rv.getProperty ("mix",  0.4);
                        g.rSize = (float) (double) rv.getProperty ("size", 0.85);
                        g.rDamp = (float) (double) rv.getProperty ("damp", 0.45);
                    }
                    g.defaultFx  = entry.getProperty ("fx", "").toString();
                    g.defaultTex = entry.getProperty ("texture", "").toString();
                    break;
                }
            }
    }

    for (auto& g : mine)
        presets.add (g);

    auto scanCat = [audio] (const juce::File& sub, juce::Array<AuxSound>& into)
    {
        if (! sub.isDirectory()) return;
        for (auto& f : sub.findChildFiles (juce::File::findFiles, false, audio))
            into.add ({ f.getFileNameWithoutExtension().replaceCharacters ("_-", "  "), f, {} });
    };
    scanCat (dir.getChildFile ("fx"), fxSounds);
    scanCat (dir.getChildFile ("textures"), texSounds);
}

// Rewrites user-presets.json from whatever user groups are currently loaded.
void NebulaTideProcessor::writeUserManifest()
{
    juce::Array<juce::var> arr;
    // Only presets that still have audio. Entries for presets whose files are
    // gone are dead weight, and a stale one reappearing in the list after a
    // delete is exactly the bug this file is meant not to have.
    const auto onDisk = usercontent::scanFolder (userContentDir());
    auto stillThere = [&onDisk] (const juce::String& n)
    {
        for (const auto& s : onDisk)
            if (s.name.equalsIgnoreCase (n) && s.numKeys() > 0) return true;
        return false;
    };

    for (const auto& g : presets)
    {
        if (! g.isUser || ! stillThere (g.name)) continue;
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", g.name);
        o->setProperty ("colour", "#" + g.colour.toDisplayString (false).toLowerCase());
        auto* rv = new juce::DynamicObject();
        rv->setProperty ("type", g.rType == 0 ? "room" : (g.rType == 1 ? "plate" : "hall"));
        rv->setProperty ("mix", g.rMix);
        rv->setProperty ("size", g.rSize);
        rv->setProperty ("damp", g.rDamp);
        o->setProperty ("reverb", juce::var (rv));
        if (g.defaultFx.isNotEmpty())  o->setProperty ("fx", g.defaultFx);
        if (g.defaultTex.isNotEmpty()) o->setProperty ("texture", g.defaultTex);
        arr.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("presets", arr);

    const auto dir = userContentDir();
    dir.createDirectory();
    dir.getChildFile ("user-presets.json").replaceWithText (juce::JSON::toString (juce::var (root)));
}

juce::Result NebulaTideProcessor::saveUserPreset (const juce::String& rawName, juce::Colour colour,
                                                  const juce::Array<UserSlot>& slots,
                                                  int reverbType, float rMix, float rSize, float rDamp,
                                                  const juce::String& defaultFx,
                                                  const juce::String& defaultTex)
{
    const auto name = sanitiseName (rawName);
    if (name.isEmpty())
        return juce::Result::fail (rawName.trim().isEmpty()
                                     ? "Enter a preset name."
                                     : "The name must contain a letter or number.");

    // A user preset must not shadow one of ours: same name, two entries, and
    // no way to tell which is which in the list.
    for (const auto& g : presets)
        if (! g.isUser && g.name.equalsIgnoreCase (name))
            return juce::Result::fail ("\"" + name + "\" is a built-in preset name.");

    bool any = false;
    for (const auto& s : slots)
        if (s.file.existsAsFile()) { any = true; break; }
    if (! any)
        return juce::Result::fail ("Add at least one key.");

    const auto dir = userContentDir();
    if (! dir.createDirectory())
        return juce::Result::fail ("Could not create " + dir.getFullPathName());

    const auto fileStem = name.replaceCharacter (' ', '_');

    // Copy first, prune after. Once a preset has been saved, Studio points its
    // slots at the copies in this folder, and the old order - wipe the
    // preset's files, then copy - deleted the very files it was about to copy
    // from. Saving a preset a second time failed every time with "Could not
    // copy", which is what "I can't save my own presets" turned out to be.
    juce::Array<juce::File> keep;
    for (const auto& s : slots)
    {
        if (! s.file.existsAsFile() || s.key < 0 || s.key > 11) continue;
        const auto ext = s.file.getFileExtension().trimCharactersAtStart (".");
        const auto dest = dir.getChildFile (fileStem + "_" + keynames::display[s.key] + "." + ext);
        keep.add (dest);
        if (s.file == dest)
            continue;                       // already in place from an earlier save
        if (! s.file.copyFileTo (dest))
            return juce::Result::fail ("Could not copy " + s.file.getFileName()
                                       + " into " + dir.getFullPathName());
    }

    // Now anything of this preset's that was not just written is stale - a
    // key the person removed, or an old format of the same key - and goes.
    for (auto& old : dir.findChildFiles (juce::File::findFiles, false, fileStem + "_*"))
        if (! keep.contains (old))
            old.deleteFile();

    // Update (or add) the group in memory so the manifest write sees it.
    bool found = false;
    for (auto& g : presets)
        if (g.isUser && g.name.equalsIgnoreCase (name))
        {
            g.colour = colour; g.hasReverbDefaults = true;
            g.rType = reverbType; g.rMix = rMix; g.rSize = rSize; g.rDamp = rDamp;
            g.defaultFx = defaultFx; g.defaultTex = defaultTex;
            found = true;
            break;
        }
    if (! found)
    {
        PresetGroup g;
        g.name = name; g.isUser = true; g.colour = colour;
        g.hasReverbDefaults = true;
        g.rType = reverbType; g.rMix = rMix; g.rSize = rSize; g.rDamp = rDamp;
        g.defaultFx = defaultFx; g.defaultTex = defaultTex;
        presets.add (g);
    }
    writeUserManifest();
    return juce::Result::ok();
}

juce::Result NebulaTideProcessor::deleteUserPreset (const juce::String& name)
{
    for (const auto& g : presets)
        if (g.name.equalsIgnoreCase (name) && ! g.isUser)
            return juce::Result::fail ("Built-in presets cannot be deleted.");

    const auto dir = userContentDir();

    // Ask the scanner which files belong to this preset, rather than guessing
    // a filename from the name. Two reasons. It is the same code that decides
    // what appears in the list, so the two can never disagree about which
    // files are which preset. And a wildcard on the stem was wrong anyway:
    // deleting "Aurora" with "Aurora_*" also swallowed "Aurora 2", because
    // that preset's files are named "Aurora_2_<key>".
    juce::Array<juce::File> doomed;
    for (const auto& g : usercontent::scanFolder (dir))
    {
        if (! g.name.equalsIgnoreCase (name)) continue;
        for (const auto& k : g.keys)
            if (k.existsAsFile()) doomed.add (k);
        break;
    }

    if (doomed.isEmpty())
    {
        // Nothing on disk. The entry is a leftover in the manifest, so drop it
        // from there and report success: the person asked for it to be gone
        // and it is gone.
        bool removedGhost = false;
        for (int i = presets.size(); --i >= 0;)
            if (presets.getReference (i).isUser && presets.getReference (i).name.equalsIgnoreCase (name))
            {
                presets.remove (i);
                removedGhost = true;
            }
        writeUserManifest();
        return removedGhost ? juce::Result::ok()
                            : juce::Result::fail ("Preset \"" + name + "\" not found.");
    }

    // Failures were ignored here, which is what made a delete look like it had
    // worked while the preset came straight back on the next rescan.
    juce::StringArray stubborn;
    for (const auto& f : doomed)
        if (! f.deleteFile())
            stubborn.add (f.getFileName());

    if (! stubborn.isEmpty())
        return juce::Result::fail ("Could not delete " + stubborn.joinIntoString (", ")
                                     + ". Something else may have the file open.");

    for (int i = presets.size(); --i >= 0;)
        if (presets.getReference (i).isUser && presets.getReference (i).name.equalsIgnoreCase (name))
            presets.remove (i);

    writeUserManifest();
    return juce::Result::ok();
}

juce::Result NebulaTideProcessor::importAuxSound (int cat, const juce::File& source)
{
    if (! source.existsAsFile())
        return juce::Result::fail ("File not found.");

    const auto sub = userContentDir().getChildFile (cat == 0 ? "fx" : "textures");
    if (! sub.createDirectory())
        return juce::Result::fail ("Could not create " + sub.getFullPathName());

    const auto dest = sub.getChildFile (source.getFileName());
    if (dest.existsAsFile())
        return juce::Result::fail (source.getFileName() + " is already in your library.");
    if (! source.copyFileTo (dest))
        return juce::Result::fail ("Could not copy " + source.getFileName());
    return juce::Result::ok();
}

juce::Result NebulaTideProcessor::deleteAuxSound (int cat, const juce::String& name)
{
    for (const auto& s : getAuxSounds (cat))
        if (s.name.equalsIgnoreCase (name))
        {
            if (! isUserAux (s))
                return juce::Result::fail ("Built-in sounds cannot be deleted.");
            return s.file.deleteFile() ? juce::Result::ok()
                                       : juce::Result::fail ("Could not delete " + s.file.getFileName());
        }
    return juce::Result::fail ("Unknown sound.");
}

