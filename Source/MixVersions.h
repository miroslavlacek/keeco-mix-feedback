#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "dsp/MixAnalyzer.h"

// A saved state of the mix ("Mix 1"): its 8-bar sections. Kept in the DAW project with the plugin
// state, so a later playback can be compared with it bar by bar.
struct MixVersion
{
    juce::String name;
    std::vector<kmf::SectionSummary> sections;

    juce::var toVar() const
    {
        auto round = [] (double v, double f) { return std::round (v * f) / f; };
        juce::Array<juce::var> rows;
        for (const auto& s : sections)
        {
            juce::Array<juce::var> r { s.fromBar, s.toBar, round (s.fromSec, 10), round (s.toSec, 10), round (s.shortTermLufs, 100),
                                       round (s.psrDb, 100), round (s.maxTruePeakDb, 100), round (s.correlation, 1000),
                                       round (s.bassCorrelation, 1000), round (s.width, 1000) };
            for (double b : s.balanceDb) r.add (round (b, 100));
            rows.add (juce::var (r));
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", name); o->setProperty ("sections", rows);
        return juce::var (o);
    }

    static bool fromVar (const juce::var& v, MixVersion& out)
    {
        out = {};
        out.name = v.getProperty ("name", {}).toString();
        const auto* rows = v.getProperty ("sections", {}).getArray();
        if (rows == nullptr) return false;
        for (const auto& row : *rows)
        {
            const auto* r = row.getArray();
            if (r == nullptr || r->size() != 10 + kmf::BandMeter::numBands) return false;
            kmf::SectionSummary s;
            auto d = [r] (int i) { return (double) (*r)[i]; };
            s.fromBar = (int) (*r)[0]; s.toBar = (int) (*r)[1]; s.fromSec = d (2); s.toSec = d (3);
            s.shortTermLufs = d (4); s.psrDb = d (5); s.maxTruePeakDb = d (6); s.correlation = d (7);
            s.bassCorrelation = d (8); s.width = d (9);
            for (int i = 0; i < kmf::BandMeter::numBands; ++i) s.balanceDb[(size_t) i] = d (10 + i);
            out.sections.push_back (s);
        }
        return out.name.isNotEmpty() && ! out.sections.empty();
    }
};

namespace mixversions
{
// Values of the old mix over the bars (or seconds, without bars) of one current section.
// False when the old playback did not cover at least half of it.
inline bool overlap (const kmf::SectionSummary& now, const std::vector<kmf::SectionSummary>& old, kmf::SectionSummary& out)
{
    out = {};
    out.width = out.correlation = out.bassCorrelation = 0.0; out.maxTruePeakDb = -200.0;
    double energy = 0.0, weight = 0.0;
    const bool bars = now.toBar > 0;
    const double a = bars ? now.fromBar : now.fromSec, b = bars ? now.toBar + 1 : now.toSec;
    for (const auto& o : old)
    {
        if ((o.toBar > 0) != bars) continue;
        const double oa = bars ? o.fromBar : o.fromSec, ob = bars ? o.toBar + 1 : o.toSec;
        const double w = std::min (b, ob) - std::max (a, oa);
        if (w <= 0.0) continue;
        weight += w; energy += w * std::pow (10.0, o.shortTermLufs / 10.0);
        out.psrDb += w * o.psrDb; out.width += w * o.width;
        out.correlation += w * o.correlation; out.bassCorrelation += w * o.bassCorrelation;
        out.maxTruePeakDb = std::max (out.maxTruePeakDb, o.maxTruePeakDb);
        for (size_t i = 0; i < out.balanceDb.size(); ++i) out.balanceDb[i] += w * o.balanceDb[i];
    }
    if (b <= a || weight < 0.5 * (b - a)) return false;
    out.shortTermLufs = 10.0 * std::log10 (energy / weight);
    out.psrDb /= weight; out.width /= weight; out.correlation /= weight; out.bassCorrelation /= weight;
    for (auto& v : out.balanceDb) v /= weight;
    return true;
}

// Average of several sections (loudness as energy, peak as maximum).
inline kmf::SectionSummary average (const std::vector<kmf::SectionSummary>& v)
{
    kmf::SectionSummary out;
    if (v.empty()) return out;
    out.width = out.correlation = out.bassCorrelation = 0.0;
    double energy = 0.0; const double n = (double) v.size();
    for (const auto& s : v)
    {
        energy += std::pow (10.0, s.shortTermLufs / 10.0) / n; out.psrDb += s.psrDb / n; out.width += s.width / n;
        out.correlation += s.correlation / n; out.bassCorrelation += s.bassCorrelation / n;
        out.maxTruePeakDb = std::max (out.maxTruePeakDb, s.maxTruePeakDb);
        for (size_t i = 0; i < out.balanceDb.size(); ++i) out.balanceDb[i] += s.balanceDb[i] / n;
    }
    out.shortTermLufs = 10.0 * std::log10 (energy);
    return out;
}

// Both mixes averaged over the bars they have in common. Returns the number of common sections.
inline int common (const std::vector<kmf::SectionSummary>& now, const std::vector<kmf::SectionSummary>& old,
                   kmf::SectionSummary& nowAvg, kmf::SectionSummary& oldAvg)
{
    std::vector<kmf::SectionSummary> n, o;
    for (const auto& s : now) { kmf::SectionSummary m; if (overlap (s, old, m)) { n.push_back (s); o.push_back (m); } }
    nowAvg = average (n); oldAvg = average (o);
    return (int) n.size();
}
} // namespace mixversions
