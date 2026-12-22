#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Lang.h"

MixSightProcessor::MixSightProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    static std::atomic<bool> languageLoaded { false };
    if (! languageLoaded.exchange (true)) mixsight::loadLanguage();

    link = std::make_unique<McpLinkServer> ([this] (const juce::String& req) { return handleLinkRequest (req); });
    aiChat = std::make_unique<AiChat>();
    genre = mixsight::appData().getChildFile ("genre.txt").loadFileAsString().trim();   // last used genre
    analyzer.setGenrePreset (kmf::genrePresetFor (genre.toStdString()));

    static std::atomic<bool> cleaned { false };      // leftovers of the previous update (*.old-N), once per process
    if (! cleaned.exchange (true))
        juce::Thread::launch ([] { Updater::cleanupOldFiles (mixsight::installDir()); });
    startTimerHz (10);
}

MixSightProcessor::~MixSightProcessor()
{
    alive->store (false);
    stopTimer();
    aiChat.reset();                 // stops a running agy before the link goes away
    link.reset();
}

bool MixSightProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void MixSightProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate.store (sampleRate);
    const auto mode = analyzer.getMode();
    analyzer.prepare (sampleRate);
    analyzer.setMode (mode);
    capture.prepare (sampleRate);
    captureWasPlaying = false;
    if (reference.profile.valid)
        analyzer.setReference (reference.profile);
    spectrumFifo.reset();
}

void MixSightProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;

    kmf::Transport t;
    if (auto* host = getPlayHead())
    {
        if (const auto pos = host->getPosition())
        {
            t.isPlaying = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition())   { t.ppqPosition = *ppq; t.hasMusicalPosition = true; }
            if (const auto bpm = pos->getBpm())           t.bpm = *bpm;
            if (const auto sig = pos->getTimeSignature()) { t.timeSigNum = sig->numerator; t.timeSigDen = sig->denominator; }
        }
    }
    else
    {
        t.isPlaying = true;   // standalone app: always measuring
    }
    hostBpm.store (t.bpm); hostSigNum.store (t.timeSigNum); hostSigDen.store (t.timeSigDen);
    hostHasPosition.store (t.hasMusicalPosition);

    const float* left  = buffer.getReadPointer (0);
    const float* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : left;
    analyzer.process (left, right, n, t);

    // Recording for capture_audio: restarts with every playback.
    if (t.isPlaying && ! captureWasPlaying) capture.reset();
    captureWasPlaying = t.isPlaying;
    if (t.isPlaying)
    {
        const double qnPerBar = 4.0 * t.timeSigNum / juce::jmax (1, t.timeSigDen);
        const int bar = t.hasMusicalPosition ? (int) std::floor (t.ppqPosition / qnPerBar) + 1 : 0;
        capture.push (left, right, n, bar);
    }

    if (t.isPlaying)
    {
        int s1, n1, s2, n2;
        spectrumFifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) { spectrumBuffer.copyFrom (0, s1, left, n1);      spectrumBuffer.copyFrom (1, s1, right, n1); }
        if (n2 > 0) { spectrumBuffer.copyFrom (0, s2, left + n1, n2); spectrumBuffer.copyFrom (1, s2, right + n1, n2); }
        spectrumFifo.finishedWrite (n1 + n2);
    }
    // Audio passes through untouched: this plugin only listens.
}

int MixSightProcessor::readSpectrumAudio (float* left, float* right, int maxSamples)
{
    int s1, n1, s2, n2;
    spectrumFifo.prepareToRead (juce::jmin (maxSamples, spectrumFifo.getNumReady()), s1, n1, s2, n2);
    if (n1 > 0) { juce::FloatVectorOperations::copy (left, spectrumBuffer.getReadPointer (0, s1), n1);
                  juce::FloatVectorOperations::copy (right, spectrumBuffer.getReadPointer (1, s1), n1); }
    if (n2 > 0) { juce::FloatVectorOperations::copy (left + n1, spectrumBuffer.getReadPointer (0, s2), n2);
                  juce::FloatVectorOperations::copy (right + n1, spectrumBuffer.getReadPointer (1, s2), n2); }
    spectrumFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

// ------------------------------------------------------------------ log & sections

void MixSightProcessor::timerCallback()
{
    const bool playing = analyzer.getMeters().playing;
    if (playing && ! wasPlaying)
    {
        const juce::ScopedLock sl (logLock);   // new playback = new session
        log.clear();
        sections.clear();
    }
    wasPlaying = playing;

    kmf::Alert a;
    while (analyzer.popAlert (a))
    {
        const auto text = juce::String::fromUTF8 (a.text);
        bool merged = false;
        if (a.key != 0)                          // the same band problem in the next section: extend the note
        {
            const juce::ScopedLock sl (logLock);
            for (auto it = log.rbegin(); it != log.rend() && ! merged; ++it)
                if (it->key == a.key)
                {
                    const bool follows = a.bar > 0 ? it->toBar + 1 == a.bar : a.seconds - it->seconds < 17.0;
                    if (! follows) break;
                    it->toBar = a.toBar; it->seconds = a.seconds;
                    if (std::abs (a.value) > std::abs (it->value)) { it->value = a.value; it->text = text; }
                    merged = true;
                }
        }
        if (! merged)
            addLog ({ a.severity, a.bar, a.seconds, text, Source::rules, a.toBar, a.key, a.value });
    }

    switch (importer.getState())
    {
        case ReferenceImporter::State::done:
        {
            const auto r = importer.takeResult();
            ReferenceStore::save (r);
            applyReference (r);
            ++referenceListVersion;
            addNote (mixsight::tr ("Referencia „", "Reference “") + juce::String::fromUTF8 (r.profile.name.c_str())
                     + mixsight::tr ("“ uložená a zapnutá (z najhlasnejších častí súboru).", "” saved and switched on (from the loudest parts of the file)."));
            break;
        }
        case ReferenceImporter::State::failed: addNote (importer.takeError(), kmf::Severity::warning); break;
        default: break;
    }

    kmf::SectionSummary s;
    while (analyzer.popSummary (s))
    {
        const juce::ScopedLock sl (logLock);
        sections.push_back ({ s.fromBar, s.toBar, juce::String::fromUTF8 (s.toJson().c_str()), s });
        if (sections.size() > 400) sections.erase (sections.begin());
    }
}

void MixSightProcessor::addLog (LogItem item)
{
    const juce::ScopedLock sl (logLock);
    log.push_back (std::move (item));
    if (log.size() > 300) log.erase (log.begin());
}

void MixSightProcessor::addNote (const juce::String& text, kmf::Severity s)
{
    const auto m = analyzer.getMeters();
    addLog ({ s, 0, m.playing ? m.seconds : 0.0, text, Source::plugin });
}

void MixSightProcessor::importReference (const juce::File& file)
{
    if (importer.start (file))
        addNote (mixsight::tr ("Analyzujem referenciu zo súboru: ", "Analysing the reference file: ") + file.getFileName());
}

std::vector<kmf::SectionSummary> MixSightProcessor::getSections() const
{
    const juce::ScopedLock sl (logLock);
    std::vector<kmf::SectionSummary> v;
    for (const auto& s : sections) v.push_back (s.data);
    return v;
}

juce::String MixSightProcessor::saveVersion()
{
    MixVersion v;
    v.sections = getSections();
    if (v.sections.empty()) return {};
    const juce::ScopedLock sl (logLock);
    int n = 1;
    for (const auto& x : versions) n = juce::jmax (n, x.name.fromFirstOccurrenceOf ("Mix ", false, false).getIntValue() + 1);
    v.name = "Mix " + juce::String (n) + "  (" + juce::Time::getCurrentTime().formatted ("%d.%m. %H:%M") + ")";
    versions.push_back (v);
    if (versions.size() > 12)                    // keep the project file small
    {
        versions.erase (versions.begin());
        if (compareIndex >= 0) --compareIndex;
    }
    return v.name;
}

void MixSightProcessor::deleteVersion (int index)
{
    const juce::ScopedLock sl (logLock);
    if (! juce::isPositiveAndBelow (index, (int) versions.size())) return;
    versions.erase (versions.begin() + index);
    compareIndex = -1;
}

std::vector<MixVersion> MixSightProcessor::getVersions() const { const juce::ScopedLock sl (logLock); return versions; }
int MixSightProcessor::getCompareIndex() const                 { const juce::ScopedLock sl (logLock); return compareIndex; }

void MixSightProcessor::setCompareIndex (int index)
{
    const juce::ScopedLock sl (logLock);
    compareIndex = juce::isPositiveAndBelow (index, (int) versions.size()) ? index : -1;
}

void MixSightProcessor::clearLog()
{
    const juce::ScopedLock sl (logLock);
    log.clear();
}

std::vector<MixSightProcessor::LogItem> MixSightProcessor::getLogNewestFirst (size_t maxItems) const
{
    const juce::ScopedLock sl (logLock);
    std::vector<LogItem> out;
    for (auto it = log.rbegin(); it != log.rend() && out.size() < maxItems; ++it) out.push_back (*it);
    return out;
}

int MixSightProcessor::getSectionCount() const
{
    const juce::ScopedLock sl (logLock);
    return (int) sections.size();
}

juce::String MixSightProcessor::getSectionsJson (int fromBar, int toBar) const
{
    const juce::ScopedLock sl (logLock);
    juce::StringArray parts;
    for (const auto& s : sections)
        if (s.toBar == 0 || (s.toBar >= fromBar && s.fromBar <= toBar))
            parts.add (s.json);
    return "[" + parts.joinIntoString (",") + "]";
}

// ------------------------------------------------------------------ reference & state

void MixSightProcessor::applyReference (const StoredReference& r)
{
    reference = r;
    analyzer.setReference (r.profile);
    const juce::ScopedLock sl (refLock);
    referenceName = juce::String::fromUTF8 (r.profile.name.c_str());
}

void MixSightProcessor::clearReference()
{
    reference = {};
    analyzer.setReference ({});
    const juce::ScopedLock sl (refLock);
    referenceName.clear();
}

void MixSightProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("MixSight");
    if (reference.profile.valid)
        state.setProperty ("reference", ReferenceStore::toJson (reference), nullptr);
    state.setProperty ("mode", analyzer.getMode() == kmf::MasterMode::master ? "master" : "premaster", nullptr);
    state.setProperty ("genre", getGenre(), nullptr);
    {
        juce::Array<juce::var> v;
        for (const auto& x : getVersions()) v.add (x.toVar());
        if (! v.isEmpty()) state.setProperty ("versions", juce::JSON::toString (juce::var (v), true), nullptr);
    }
    juce::MemoryOutputStream out (destData, false);
    state.writeToStream (out);
}

void MixSightProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! state.isValid()) return;
    StoredReference r;
    if (ReferenceStore::fromJson (state.getProperty ("reference").toString(), r))
        applyReference (r);
    analyzer.setMode (state.getProperty ("mode").toString() == "master" ? kmf::MasterMode::master : kmf::MasterMode::premaster);
    if (state.hasProperty ("genre")) { const juce::ScopedLock sl (refLock); genre = state.getProperty ("genre").toString(); }
    analyzer.setGenrePreset (kmf::genrePresetFor (getGenre().toStdString()));

    std::vector<MixVersion> loaded;
    const auto stored = juce::JSON::parse (state.getProperty ("versions").toString());
    if (const auto* a = stored.getArray())
        for (const auto& x : *a) { MixVersion v; if (MixVersion::fromVar (x, v)) loaded.push_back (std::move (v)); }
    const juce::ScopedLock sl (logLock);
    versions = std::move (loaded);
    compareIndex = -1;
}

// ------------------------------------------------------------------ MCP bridge requests

namespace
{
juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> props)
{
    auto* o = new juce::DynamicObject();
    for (const auto& p : props) o->setProperty (p.first, p.second);
    return juce::var (o);
}

juce::var num (double v, int decimals = 1)
{
    if (v <= -150.0) return juce::var();          // silence / not measured -> null
    const double f = std::pow (10.0, decimals);
    return std::round (v * f) / f;
}

juce::String reply (const juce::var& v)    { return juce::JSON::toString (obj ({ { "ok", true }, { "result", v } }), true); }
juce::String failure (const juce::String& m) { return juce::JSON::toString (obj ({ { "ok", false }, { "error", m } }), true); }

const char* severityName (kmf::Severity s) { return s == kmf::Severity::problem ? "problem" : s == kmf::Severity::warning ? "warning" : "info"; }
}

juce::String MixSightProcessor::statusJson() const
{
    const auto m = analyzer.getMeters();
    juce::Array<juce::var> bands;
    for (int i = 0; i < kmf::BandMeter::numBands; ++i)
    {
        auto b = obj ({ { "band", juce::String::fromUTF8 (kmf::BandMeter::bandName (i)) },
                        { "balanceDb", num (m.balanceDb[(size_t) i]) } });
        if (m.hasReference) b.getDynamicObject()->setProperty ("deltaToReferenceDb", num (m.deltaDb[(size_t) i]));
        bands.add (b);
    }
    juce::String refName;
    { const juce::ScopedLock sl (refLock); refName = referenceName; }

    return reply (obj ({
        { "playing", m.playing },
        { "bar", hostHasPosition.load() ? juce::var (m.bar) : juce::var() },
        { "secondsSincePlay", num (m.seconds) },
        { "bpm", num (hostBpm.load(), 2) },
        { "timeSignature", juce::String (hostSigNum.load()) + "/" + juce::String (hostSigDen.load()) },
        { "mode", analyzer.getMode() == kmf::MasterMode::master ? "master" : "premaster" },
        { "reference", m.hasReference ? juce::var (refName) : juce::var() },
        { "loudness", obj ({ { "momentaryLufs", num (m.momentary) }, { "shortTermLufs", num (m.shortTerm) },
                             { "integratedLufs", num (m.integrated) }, { "lraLu", num (m.lra) } }) },
        { "peaks", obj ({ { "truePeakLast3sDbtp", num (m.truePeakDb) }, { "truePeakMaxDbtp", num (m.truePeakMaxDb) } }) },
        { "dynamics", obj ({ { "plrDb", num (m.plrDb) }, { "psrDb", num (m.psrDb) } }) },
        { "stereo", obj ({ { "correlation", num (m.correlation, 2) }, { "bassCorrelationBelow120Hz", num (m.bassCorrelation, 2) },
                           { "widthSideShare", num (m.width, 2) } }) },
        { "bands", bands },
        { "sectionsCollected", getSectionCount() },
        { "note", "balanceDb = band level relative to momentary K-weighted loudness (loudness-matched). "
                  "Sub reads high by nature because K-weighting ignores it; judge bands against a reference." } }));
}

void MixSightProcessor::setGenre (const juce::String& g)
{
    { const juce::ScopedLock sl (refLock); genre = g.trim(); }
    analyzer.setGenrePreset (kmf::genrePresetFor (g.toStdString()));
    mixsight::appData().getChildFile ("genre.txt").replaceWithText (g.trim());
}

juce::String MixSightProcessor::buildAiContext() const
{
    auto status = juce::JSON::parse (statusJson())["result"];
    if (auto* o = status.getDynamicObject()) o->removeProperty ("note");

    juce::StringArray alerts;
    for (const auto& l : getLogNewestFirst (20))
        alerts.add ((l.bar > 0 ? "bar " + juce::String (l.bar) + (l.toBar > l.bar ? "-" + juce::String (l.toBar) : juce::String()) : juce::String ("-")) + " [" + severityName (l.severity)
                    + (l.source == Source::ai ? ", AI" : "") + "] " + l.text);

    // Saved mix version the user compares with.
    juce::String compare;
    const auto vs = getVersions(); const int ci = getCompareIndex();
    if (juce::isPositiveAndBelow (ci, (int) vs.size()))
    {
        kmf::SectionSummary now, old;
        const int n = mixversions::common (getSections(), vs[(size_t) ci].sections, now, old);
        if (n > 0)
            compare = "COMPARED WITH SAVED VERSION \"" + vs[(size_t) ci].name + "\" (same bars, " + juce::String (n) + " sections)\n"
                      "now " + juce::String::fromUTF8 (now.toJson().c_str()) + "\nold " + juce::String::fromUTF8 (old.toJson().c_str()) + "\n";
    }

    return "STATUS " + juce::JSON::toString (status, true) + "\n"
         + "SECTIONS (8 bars) " + getSectionsJson() + "\n" + compare
         + "ALERTS (newest first)\n" + (alerts.isEmpty() ? juce::String ("(none)") : alerts.joinIntoString ("\n"));
}

juce::String MixSightProcessor::handleLinkRequest (const juce::String& json)
{
    const auto req = juce::JSON::parse (json);
    const auto cmd = req["cmd"].toString();
    const auto args = req["args"];

    if (cmd == "status")
        return statusJson();

    if (cmd == "sections")
    {
        const int from = args.hasProperty ("from_bar") ? (int) args["from_bar"] : 0;
        const int to   = args.hasProperty ("to_bar")   ? (int) args["to_bar"]   : (1 << 30);
        return reply (juce::JSON::parse (getSectionsJson (from, to)));
    }

    if (cmd == "alerts")
    {
        const int limit = juce::jlimit (1, 200, args.hasProperty ("limit") ? (int) args["limit"] : 30);
        juce::Array<juce::var> items;
        for (const auto& l : getLogNewestFirst ((size_t) limit))
            items.add (obj ({ { "severity", severityName (l.severity) }, { "bar", l.bar > 0 ? juce::var (l.bar) : juce::var() },
                              { "toBar", l.toBar > 0 ? juce::var (l.toBar) : juce::var() },
                              { "secondsSincePlay", num (l.seconds) }, { "text", l.text },
                              { "source", l.source == Source::ai ? "ai" : l.source == Source::rules ? "rules" : "plugin" } }));
        return reply (items);
    }

    if (cmd == "post_insight")
    {
        const auto text = args["text"].toString().trim().substring (0, 600);
        if (text.isEmpty()) return failure ("text is empty");
        const auto m = analyzer.getMeters();
        const int bar = args.hasProperty ("bar") ? (int) args["bar"] : (m.playing ? m.bar : 0);
        const auto sev = args["severity"].toString() == "warning" ? kmf::Severity::warning
                       : args["severity"].toString() == "problem" ? kmf::Severity::problem : kmf::Severity::info;
        addLog ({ sev, bar, m.playing ? m.seconds : 0.0, text, Source::ai });
        return reply ("posted");
    }

    if (cmd == "set_mode")
    {
        const auto mode = args["mode"].toString();
        if (mode != "premaster" && mode != "master") return failure ("mode must be premaster or master");
        analyzer.setMode (mode == "master" ? kmf::MasterMode::master : kmf::MasterMode::premaster);
        return reply ("mode set to " + mode);
    }

    if (cmd == "list_references")
    {
        juce::Array<juce::var> names;
        for (const auto& n : ReferenceStore::listNames()) names.add (n);
        juce::String current;
        { const juce::ScopedLock sl (refLock); current = referenceName; }
        return reply (obj ({ { "available", names }, { "active", current.isEmpty() ? juce::var() : juce::var (current) } }));
    }

    if (cmd == "set_reference")
    {
        const auto name = args["name"].toString();
        if (name.isEmpty() || name == "none")
        {
            juce::MessageManager::callAsync ([this, a = alive] { if (a->load()) clearReference(); });
            return reply ("reference cleared");
        }
        StoredReference r;
        if (! ReferenceStore::load (name, r)) return failure ("no reference named \"" + name + "\"");
        juce::MessageManager::callAsync ([this, r, a = alive] { if (a->load()) applyReference (r); });
        return reply ("reference set to " + name);
    }

    if (cmd == "capture_audio")
    {
        const juce::File dir (args["dir"].toString());
        if (! juce::File::isAbsolutePath (args["dir"].toString()) || ! dir.createDirectory())
            return failure ("capture folder is not usable: " + args["dir"].toString());
        const int from = args.hasProperty ("from_bar") ? (int) args["from_bar"] : 0;
        const int to   = args.hasProperty ("to_bar")   ? (int) args["to_bar"]   : 0;
        int first = 0, last = 0; capture.barSpan (first, last);
        int start = 0, end = 0;
        if (capture.samplesWritten() == 0)
            return failure ("nothing recorded yet - start playback in the DAW first");
        if (! capture.rangeForBars (from, to, start, end))
            return failure ("bars " + juce::String (from) + "-" + juce::String (to) + " were not played in this playback; heard bars "
                            + juce::String (first) + "-" + juce::String (last));
        const bool sides = args["part"].toString() == "sides";
        const auto name = juce::String (sides ? "mixsight_sides_bars_" : "mixsight_bars_") + juce::String (from > 0 ? from : first) + "-" + juce::String (to > 0 ? to : last)
                        + "_" + juce::Time::getCurrentTime().formatted ("%H%M%S") + ".wav";
        const auto file = dir.getChildFile (name);
        double gainDb = 0.0;
        if (! capture.writeWav (file.getFullPathName().toStdString(), start, end,
                                sides ? kmf::AudioCapture::Part::sides : kmf::AudioCapture::Part::mix, &gainDb))
            return failure ("could not write " + file.getFullPathName());
        return reply (obj ({ { "file", file.getFullPathName() }, { "fileName", name },
                             { "fromBar", from > 0 ? from : first }, { "toBar", to > 0 ? to : last },
                             { "seconds", num ((end - start) / (double) kmf::AudioCapture::outRate) },
                             { "part", sides ? "sides" : "mix" }, { "gainAddedDb", num (gainDb) },
                             { "format", sides ? "WAV, 16 kHz, mono, 16-bit: only the stereo sides (L-R), raised in level by gainAddedDb"
                                               : "WAV, 16 kHz, mono, 16-bit (what the plugin heard on the master)" } }));
    }

    return failure ("unknown command: " + cmd);
}

juce::AudioProcessorEditor* MixSightProcessor::createEditor()
{
    return new MixSightEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MixSightProcessor();
}
