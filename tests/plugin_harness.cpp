// Headless end-to-end check of the real plugin code: fake DAW transport, synthetic DnB-like
// audio, reference learning through the UI button, then a screenshot of the editor.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include "dsp/Language.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct FakeHost : juce::AudioPlayHead
{
    bool playing = false; double ppq = 0.0, bpm = 174.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setIsPlaying (playing); p.setPpqPosition (ppq); p.setBpm (bpm);
        p.setTimeSignature (TimeSignature { 4, 4 }); return p;
    }
};

struct Synth
{
    double fs = 48000, t = 0; unsigned seed = 7; double lpState = 0;
    double noise() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 8388608.0 - 1.0; }
    // mix = 0: balanced "reference"; mix = 1: muddy low-mids, stereo bass, hot limiter
    void render (juce::AudioBuffer<float>& b, int n, int mix)
    {
        const double pi = juce::MathConstants<double>::pi, beat = 60.0 / 174.0;
        for (int i = 0; i < n; ++i, t += 1.0 / fs)
        {
            const double pb = std::fmod (t, beat) / beat, bar = std::fmod (t, beat * 4) / (beat * 4);
            const double kick = (pb < 0.25 ? std::exp (-pb * 18) : 0.0) * std::sin (2 * pi * (48 + 90 * std::exp (-pb * 30)) * t);
            const double snare = (std::fabs (bar - 0.25) < 0.04 || std::fabs (bar - 0.75) < 0.04) ? noise() * 0.5 : 0.0;
            const double hat = (std::fmod (t, beat / 2) < 0.015) ? noise() * 0.15 : 0.0;
            const double sub = 0.35 * std::sin (2 * pi * 46.25 * t);
            lpState += 0.05 * (noise() - lpState);
            const double pad = (mix ? 0.55 : 0.18) * (std::sin (2 * pi * 311 * t) * 0.6 + lpState);
            const double air = 0.04 * noise();
            const double wide = mix ? 0.25 * std::sin (2 * pi * 70 * t) : 0.0;
            const double gain = mix ? 2.2 : 1.0;
            double m = gain * (0.8 * kick + snare + hat + sub + pad + air);
            double l = m + wide, r = m - wide + 0.08 * (mix ? noise() : 0);
            if (! mix) { l = std::tanh (l * 0.9); r = std::tanh (r * 0.9); }
            b.setSample (0, i, (float) l); b.setSample (1, i, (float) r);
        }
    }
};

static juce::TextButton* findButton (juce::Component& root, const juce::String& text)
{
    for (auto* c : root.getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == text) return b;
    return nullptr;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    FakeHost host; proc->setPlayHead (&host);
    proc->setPlayConfigDetails (2, 2, 48000, 512);
    proc->prepareToPlay (48000, 512);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorAndMakeActive());
    ed->setSize (1180, 880);
    juce::MidiBuffer midi; juce::AudioBuffer<float> buf (2, 512); Synth syn;

    auto play = [&] (double seconds, int mix, double startBar)
    {
        host.playing = true; host.ppq = (startBar - 1) * 4.0;
        const int blocksPerTick = 3;                       // ~32 ms of audio per UI tick
        for (int b = 0; b < (int) (seconds * 48000 / 512); ++b)
        {
            syn.render (buf, 512, mix);
            proc->processBlock (buf, midi);
            host.ppq += 512 * host.bpm / 60.0 / 48000.0;
            if (b % blocksPerTick == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (34);
        }
    };
    auto stop = [&] { host.playing = false; proc->processBlock (buf, midi); juce::MessageManager::getInstance()->runDispatchLoopUntil (100); };

    // 1. Learn a reference through the UI.
    auto* learn = findButton (*ed, juce::String::fromUTF8 (kmf::pick ("Naučiť referenciu", "Learn reference")));
    if (learn == nullptr) { std::puts ("learn button not found"); return 1; }
    learn->triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    play (14.0, 0, 1);
    learn->triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    stop();

    // 2. Play the "mix" from bar 65.
    play (argc > 2 ? std::atof (argv[2]) : 24.0, 1, 65);

    // 3. Optionally keep the plugin alive so the MCP bridge can talk to it.
    const double serveSeconds = argc > 3 ? std::atof (argv[3]) : 0.0;
    if (serveSeconds > 0)
    {
        std::printf ("serving for %.0f s\n", serveSeconds); std::fflush (stdout);
        juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) (serveSeconds * 1000));
    }

    // 3b. Overview tab with a saved version (KMF_HARNESS_OVERVIEW=1): play, save, play a changed mix, compare.
    if (juce::SystemStats::getEnvironmentVariable ("KMF_HARNESS_OVERVIEW", {}).isNotEmpty())
    {
        auto click = [&] (const char* sk, const char* en)
        {
            auto* b = findButton (*ed, juce::String::fromUTF8 (kmf::pick (sk, en)));
            if (b == nullptr) { std::printf ("button not found: %s\n", en); return; }
            b->triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        };
        click ("Prehľad", "Overview"); click ("Uložiť verziu", "Save version"); stop();
        if (juce::SystemStats::getEnvironmentVariable ("KMF_HARNESS_OVERVIEW", {}) == "2")
        {
            play (argc > 2 ? std::atof (argv[2]) : 24.0, 0, 65);
            for (auto* c : ed->getChildren())
                if (auto* box = dynamic_cast<juce::ComboBox*> (c); box != nullptr && box->getItemText (1).startsWith ("Mix 1"))
                    box->setSelectedId (2, juce::sendNotificationSync);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    }
    if (const auto size = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("KMF_HARNESS_SIZE", {}), ",", {}); size.size() == 2)
    {
        ed->setSize (size[0].getIntValue(), size[1].getIntValue());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }

    // 4. Optionally ask the AI chat (KMF_HARNESS_CHAT="question"; agy from KMF_AGY_PATH).
    const auto question = juce::SystemStats::getEnvironmentVariable ("KMF_HARNESS_CHAT", {});
    if (question.isNotEmpty())
    {
        stop();
        auto* tab = findButton (*ed, "AI chat");
        if (tab == nullptr) { std::puts ("chat tab not found"); return 1; }
        tab->triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        juce::TextEditor* input = nullptr;
        for (auto* c : ed->getChildren())
            if (auto* te = dynamic_cast<juce::TextEditor*> (c); te != nullptr && te->getTextToShowWhenEmpty().contains ("Enter"))
                input = te;
        if (input == nullptr) { std::puts ("chat input not found"); return 1; }
        input->setText (question);
        input->onReturnKey();
        std::printf ("input after send: [%s]\n", input->getText().toRawUTF8());
        for (int i = 0; i < 200; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }

    // 5. Optionally hover a point (KMF_HARNESS_HOVER="x,y") to show the help panel.
    const auto hover = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("KMF_HARNESS_HOVER", {}), ",", {});
    if (hover.size() == 2)
    {
        const juce::Point<float> pt (hover[0].getFloatValue(), hover[1].getFloatValue());
        auto* target = ed->getComponentAt (pt.toInt());
        if (target == nullptr) target = ed.get();
        const juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(), ed->getLocalPoint (nullptr, ed->localPointToGlobal (pt)),
                                   {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed.get(), ed.get(), juce::Time::getCurrentTime(),
                                   pt, juce::Time::getCurrentTime(), 0, false);
        ed->createComponentSnapshot (ed->getLocalBounds());          // paint once so the help zones exist
        ed->mouseMove (ev);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }

    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (argc > 1 ? argv[1] : "/tmp/kmf_ui.png");
    out.deleteFile();
    juce::FileOutputStream fos (out);
    juce::PNGImageFormat().writeImageToStream (img, fos);
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
    ed.reset();
    return 0;
}
