/*
  ==============================================================================
    Nebula Tide X - out of the window and onto a DAW's timeline.

    Anything can leave as a MIDI clip, which plays this plug-in, or as audio,
    which needs nothing. A clip uses the notes in XNotes.h. Audio of a loop or a
    transition is the sound itself; pads, textures and whole performances are
    rendered by a second copy of the engine that takes the very path a DAW's
    own bounce does, so the two cannot differ.

    MIDI files are temporary: a DAW reads them as they land. Audio files are
    kept, in Documents, because many DAWs go on using the file where it is.
  ==============================================================================
*/
#pragma once

#include "XProcessor.h"

namespace xline
{
struct Note { int note = 60; double at = 0.0, length = 1.0; };       // in beats
struct Clip
{
    juce::String name;
    std::vector<Note> notes;
    double beats = 16.0, bpm = 120.0;
    int num = 4, den = 4;
};

// One sound, held for the chosen number of bars, or for as long as it lasts.
Clip clipOf (NebulaTideXProcessor&, xnotes::Kind, int index, juce::String* lost = nullptr);
// What can be heard at this moment: the pad in its key, the loop, the texture.
Clip clipOfNow (NebulaTideXProcessor&);
// What was played. kinds: one bit for each xnotes::Kind.
constexpr int everything = 0xff;
constexpr int just (xnotes::Kind k) { return 1 << (int) k; }
Clip clipOfPlayed (NebulaTideXProcessor&, int kinds = everything);

juce::File writeMidi (const Clip&, const juce::File& folder);

juce::File audioFolder();                                            // Documents/Amanorsac Studio/Nebula Tide/X Audio
extern juce::File audioFolderForTests;

// Each of these makes one or more files. It runs on a thread of its own.
using Job = std::function<juce::StringArray()>;
Job audioOf (NebulaTideXProcessor&, xnotes::Kind, int index);         // call on the message thread, run anywhere
Job audioOfClip (NebulaTideXProcessor&, Clip, bool eachPart);
bool render (NebulaTideXProcessor& copy, const Clip&, double rate, juce::AudioBuffer<float>& mix, juce::AudioBuffer<float>* parts);
bool writeWav (const juce::AudioBuffer<float>&, double rate, const juce::File&, const juce::StringPairArray& about);

// Holds on to the mouse until the file is there, then hands it to the DAW.
class DragOut : private juce::Timer
{
public:
    ~DragOut() override;
    // key: audio let go of before it was ready is not made twice when the same is dragged again.
    void begin (juce::Component& from, const juce::String& key, Job, bool quick);
    void save (const juce::String& key, Job);                         // the way round a DAW that takes no drops: shows the file in its folder
    bool isBusy() const { return busy || isDragging(); }
    bool isDragging() const { return dragging->load(); }
    std::function<void (const juce::String&, bool bad)> say;
    std::function<void (juce::StringArray)> drop;                     // instead of a real drag, for tests

private:
    void timerCallback() override;
    void start (const juce::String& key, Job);
    void go();
    struct Result { std::atomic<bool> done { false }; juce::StringArray files; };
    std::shared_ptr<Result> result;
    struct Made { juce::StringArray files; juce::uint32 at = 0; };
    std::map<juce::String, Made> made;
    std::shared_ptr<std::atomic<bool>> dragging = std::make_shared<std::atomic<bool>> (false);
    juce::Component::SafePointer<juce::Component> source;
    juce::String key;
    bool busy = false, show = false;
    int waited = 0;
    juce::ThreadPool pool { 1 };
};
} // namespace xline
