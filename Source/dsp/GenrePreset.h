#pragma once
#include "Language.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace kmf
{
// Limits of the automatic alerts per genre. Starting points: tune them by ear.
struct GenrePreset
{
    const char* sk; const char* en;
    double psrMasterDb, psrPremasterDb;   // PSR below this = "too compressed"
    double bassCorrMin;                   // bass below 120 Hz less correlated than this = "not mono"
    double bandDeltaDb;                   // band off the reference by this much
    bool   widthContrast;                 // warn about a mono drop after a wide breakdown
    const char* name() const noexcept { return pick (sk, en); }
};

inline constexpr GenrePreset genrePresets[] {
    { "všeobecné",             "general",              6.0,  8.0, 0.7, 3.0, true  },
    { "DnB / bass",            "DnB / bass",           6.0,  8.0, 0.7, 3.0, true  },
    { "minimal / deep DnB",    "minimal / deep DnB",   7.0,  9.0, 0.7, 3.0, false },
    { "techno / house",        "techno / house",       7.0,  9.0, 0.7, 3.0, true  },
    { "hip-hop / lo-fi",       "hip-hop / lo-fi",      6.0,  8.0, 0.6, 4.0, false },
    { "pop / rock",            "pop / rock",           7.0,  9.0, 0.6, 3.0, true  },
    { "ambient / akustika",    "ambient / acoustic",   9.0, 12.0, 0.3, 4.0, false },
};
inline constexpr int numGenrePresets = (int) (sizeof (genrePresets) / sizeof (genrePresets[0]));

// Free text ("minimal deep DnB", "lo-fi beats") -> index of the closest preset, 0 = general.
inline int genrePresetFor (std::string text)
{
    std::transform (text.begin(), text.end(), text.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    auto has = [&text] (std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (text.find (w) != std::string::npos) return true;
        return false;
    };
    const bool dnb = has ({ "dnb", "d&b", "d'n'b", "drum and bass", "drum & bass", "drum n bass", "drum'n'bass", "drumandbass",
                            "jungle", "neuro", "liquid", "halftime" });
    if (dnb)                                                                    return has ({ "minimal", "deep" }) ? 2 : 1;
    if (has ({ "ambient", "akust", "acoust", "jazz", "classic", "klasick", "klasik", "folk" })) return 6;
    if (has ({ "techno", "house", "trance", "electro", "edm", "minimal" }))      return 3;
    if (has ({ "dubstep", "bass", "breaks", "garage" }))                         return 1;
    if (has ({ "hip-hop", "hip hop", "hiphop", "lo-fi", "lofi", "lo fi", "trap", "rap", "drill" })) return 4;
    if (has ({ "pop", "rock", "metal", "punk", "indie", "funk", "soul", "r&b", "rnb" })) return 5;
    return 0;
}
} // namespace kmf
