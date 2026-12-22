#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include "ReferenceStore.h"

// Learns a reference from an audio file in the background: finds the loudest parts (the drops),
// runs them through the same analyzer as live audio and returns the finished profile.
class ReferenceImporter : private juce::Thread
{
public:
    enum class State { idle, running, done, failed };

    ReferenceImporter() : juce::Thread ("MixSight reference import") {}
    ~ReferenceImporter() override { stopThread (8000); }

    static bool canOpen (const juce::String& path);          // by file extension
    static juce::String wildcard();                          // "*.wav;*.mp3;…"

    bool start (const juce::File& file);                     // false while another import is running
    State getState() const noexcept { return state.load(); }
    float getProgress() const noexcept { return progress.load(); }
    StoredReference takeResult();                            // after done; back to idle
    juce::String takeError();                                // after failed; back to idle

    // The work itself (synchronous, also used by the tests).
    static bool analyse (const juce::File& file, StoredReference& out, juce::String& error,
                         const std::function<bool (float)>& onProgress = {});   // return false to stop

private:
    void run() override;
    juce::File source;
    StoredReference result;
    juce::String error;
    std::atomic<State> state { State::idle };
    std::atomic<float> progress { 0.0f };
};
