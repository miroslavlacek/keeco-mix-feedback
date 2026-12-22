#include "ReferenceImporter.h"
#include "Lang.h"
#include "dsp/SpectrumAnalyzer.h"

using mixsight::tr;

static juce::AudioFormatManager& formats()
{
    static juce::AudioFormatManager m;
    if (m.getNumKnownFormats() == 0) m.registerBasicFormats();
    return m;
}

juce::String ReferenceImporter::wildcard() { return formats().getWildcardForAllFormats(); }

bool ReferenceImporter::canOpen (const juce::String& path)
{
    const auto ext = path.fromLastOccurrenceOf (".", true, false);
    return ext.isNotEmpty() && formats().findFormatForFileExtension (ext) != nullptr;
}

bool ReferenceImporter::start (const juce::File& file)
{
    if (isThreadRunning() || state.load() != State::idle) return false;
    formats();                                               // register on the message thread
    source = file; progress = 0.0f; state = State::running;
    startThread();
    return true;
}

StoredReference ReferenceImporter::takeResult() { stopThread (8000); state = State::idle; return std::move (result); }
juce::String ReferenceImporter::takeError()     { stopThread (8000); state = State::idle; return error; }

void ReferenceImporter::run()
{
    StoredReference r; juce::String e;
    const bool ok = analyse (source, r, e, [this] (float p) { progress = p; return ! threadShouldExit(); });
    result = std::move (r); error = e;
    state = ok ? State::done : State::failed;
}

bool ReferenceImporter::analyse (const juce::File& file, StoredReference& out, juce::String& error,
                                 const std::function<bool (float)>& onProgress)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats().createReaderFor (file));
    if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate < 22050.0)
    {
        error = tr ("Súbor sa nedá prečítať: ", "The file cannot be read: ") + file.getFileName();
        return false;
    }
    const double fs = reader->sampleRate;
    const int sec = (int) fs;
    const int seconds = (int) juce::jmin ((juce::int64) 20 * 60, reader->lengthInSamples / sec);
    if (seconds < 12)
    {
        error = tr ("Referencia musí mať aspoň 12 sekúnd.", "The reference has to be at least 12 seconds long.");
        return false;
    }

    juce::AudioBuffer<float> buf (2, sec);
    auto readSecond = [&] (int i)
    {
        buf.clear();
        reader->read (&buf, 0, sec, (juce::int64) i * sec, true, true);
        if (reader->numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, sec);
    };

    // 1st pass: level of every second. Drops decide the character of a track, so quiet parts are left out.
    std::vector<double> level ((size_t) seconds);
    for (int i = 0; i < seconds; ++i)
    {
        readSecond (i);
        const double l = buf.getRMSLevel (0, 0, sec), r = buf.getRMSLevel (1, 0, sec);
        level[(size_t) i] = juce::Decibels::gainToDecibels (std::sqrt ((l * l + r * r) * 0.5), -120.0);
        if (onProgress && ! onProgress (0.3f * (float) (i + 1) / (float) seconds)) return false;
    }
    auto sorted = level;
    std::sort (sorted.begin(), sorted.end(), std::greater<double>());
    const double loud = sorted[(size_t) (seconds / 10)];                        // 90th percentile
    const double gate = std::min (loud - 4.0, sorted[(size_t) juce::jmin (seconds - 1, 20)]);   // at least ~20 s
    if (loud < -60.0) { error = tr ("V súbore nie je počuť hudbu.", "There is no audible music in the file."); return false; }

    // 2nd pass: the loud seconds through the same measurement as live audio.
    auto analyzer = std::make_unique<kmf::MixAnalyzer>();
    analyzer->prepare (fs);
    analyzer->startLearning();
    kmf::SpectrumAnalyzer spectrum;
    spectrum.setSampleRate (fs);
    kmf::Transport t; t.isPlaying = true;
    for (int i = 0; i < seconds; ++i)
    {
        if (level[(size_t) i] >= gate)
        {
            readSecond (i);
            const auto* l = buf.getReadPointer (0); const auto* r = buf.getReadPointer (1);
            analyzer->process (l, r, sec, t);
            for (int p = 0; p < sec; p += kmf::SpectrumAnalyzer::fftSize)
            {
                const int n = juce::jmin (kmf::SpectrumAnalyzer::fftSize, sec - p);
                spectrum.push (l + p, r + p, n);
                spectrum.update (n / fs, true);
            }
            kmf::Alert a; while (analyzer->popAlert (a)) {}
            kmf::SectionSummary s; while (analyzer->popSummary (s)) {}
        }
        if (onProgress && ! onProgress (0.3f + 0.7f * (float) (i + 1) / (float) seconds)) return false;
    }

    out.profile = analyzer->stopLearning (file.getFileNameWithoutExtension().toStdString());
    out.spectrumCurve = spectrum.getAverage();
    if (! out.profile.valid)
        error = tr ("V súbore je menej ako 10 sekúnd hlasnej hudby.", "The file has less than 10 seconds of loud music.");
    return out.profile.valid;
}
