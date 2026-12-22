// Reference import from a file and comparison of saved mix versions.
//   kmf_feature_tests [test.mp3]
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include "MixVersions.h"
#include "ReferenceImporter.h"
#include "dsp/SpectrumAnalyzer.h"

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static void fill (juce::AudioBuffer<float>& b, double fs, double quietSeconds)
{
    juce::Random rnd (5);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / fs;
        const bool quiet = t < quietSeconds;                          // intro: only hiss, drop: bass + noise
        const float n = rnd.nextFloat() * 2.0f - 1.0f;
        const float v = quiet ? 0.01f * n : (float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * 100.0 * t)) + 0.1f * n;
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
}

static bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double fs)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    auto writer = juce::WavAudioFormat().createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

int main (int argc, char** argv)
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory);

    // ---- import: a quiet intro must not change the result
    {
        const double fs = 44100;
        juce::AudioBuffer<float> withIntro (2, (int) fs * 60), dropOnly (2, (int) fs * 30);
        fill (withIntro, fs, 30.0); fill (dropOnly, fs, 0.0);
        const auto a = dir.getChildFile (juce::String::fromUTF8 ("mixsight ťažký drop.wav")), b = dir.getChildFile ("mixsight_drop.wav");
        CHECK (writeWav (a, withIntro, fs)); CHECK (writeWav (b, dropOnly, fs));
        StoredReference ra, rb; juce::String err; float last = 0;
        CHECK (ReferenceImporter::analyse (a, ra, err, [&last] (float p) { CHECK (p >= last); last = p; return true; }));
        CHECK (std::abs (last - 1.0f) < 0.001f);
        CHECK (ReferenceImporter::analyse (b, rb, err));
        CHECK (juce::String::fromUTF8 (ra.profile.name.c_str()) == a.getFileNameWithoutExtension());
        CHECK (ra.spectrumCurve.size() == (size_t) kmf::SpectrumAnalyzer::numPoints);
        for (size_t i = 0; i < ra.profile.balanceDb.size(); ++i)
        {
            std::cout << "band " << i << ": " << ra.profile.balanceDb[i] << " / " << rb.profile.balanceDb[i] << "\n";
            CHECK (std::abs (ra.profile.balanceDb[i] - rb.profile.balanceDb[i]) < 0.7);
        }
        CHECK (ra.profile.balanceDb[1] > ra.profile.balanceDb[2] + 10.0);          // 100 Hz tone is in the bass band

        juce::AudioBuffer<float> tooShort (2, (int) fs * 5); fill (tooShort, fs, 0.0);
        CHECK (writeWav (b, tooShort, fs)); CHECK (! ReferenceImporter::analyse (b, rb, err)); CHECK (err.isNotEmpty());
        juce::AudioBuffer<float> silent (2, (int) fs * 20); silent.clear();
        CHECK (writeWav (b, silent, fs)); CHECK (! ReferenceImporter::analyse (b, rb, err));
        b.replaceWithText ("not audio"); CHECK (! ReferenceImporter::analyse (b, rb, err));
        CHECK (ReferenceImporter::canOpen ("C:\\x\\Track.MP3")); CHECK (ReferenceImporter::canOpen ("a.wav")); CHECK (! ReferenceImporter::canOpen ("a.txt"));
        a.deleteFile(); b.deleteFile();
    }
    if (argc > 1)
    {
        StoredReference r; juce::String err;
        CHECK (ReferenceImporter::analyse (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1])), r, err));
        std::cout << "mp3: " << err << " bass " << r.profile.balanceDb[1] << "\n";
        CHECK (r.profile.balanceDb[1] > r.profile.balanceDb[2] + 10.0);
    }

    // ---- versions
    {
        auto section = [] (int from, double lufs, double bass)
        {
            kmf::SectionSummary s; s.fromBar = from; s.toBar = from + 7; s.fromSec = from; s.toSec = from + 8;
            s.shortTermLufs = lufs; s.psrDb = 9; s.maxTruePeakDb = -2; s.width = 0.2; s.balanceDb[1] = bass; return s;
        };
        MixVersion v; v.name = "Mix 1";
        for (int i = 0; i < 4; ++i) v.sections.push_back (section (1 + 8 * i, -10.0, 2.0));
        MixVersion back;
        CHECK (MixVersion::fromVar (juce::JSON::parse (juce::JSON::toString (v.toVar(), true)), back));
        CHECK (back.name == "Mix 1" && back.sections.size() == 4 && back.sections[3].fromBar == 25 && back.sections[0].balanceDb[1] == 2.0);
        CHECK (! MixVersion::fromVar (juce::JSON::parse ("{\"name\":\"x\",\"sections\":[[1,2]]}"), back));

        kmf::SectionSummary o;
        CHECK (mixversions::overlap (section (13, 0, 0), v.sections, o) && std::abs (o.shortTermLufs + 10.0) < 1e-6);   // shifted grid
        CHECK (! mixversions::overlap (section (33, 0, 0), v.sections, o));                                             // not played then
        CHECK (! mixversions::overlap (section (30, 0, 0), v.sections, o));                                             // 3 of 8 bars only

        std::vector<kmf::SectionSummary> now { section (17, -8.0, 3.5), section (25, -8.0, 3.5), section (33, -3.0, 9.0) };
        kmf::SectionSummary a, b;
        CHECK (mixversions::common (now, v.sections, a, b) == 2);
        CHECK (std::abs (a.shortTermLufs - b.shortTermLufs - 2.0) < 1e-6);
        CHECK (std::abs (a.balanceDb[1] - b.balanceDb[1] - 1.5) < 1e-6);
    }
    std::cout << (failures == 0 ? "feature tests: all passed\n" : "feature tests: FAILED\n");
    return failures == 0 ? 0 : 1;
}
