#pragma once
#include <juce_core/juce_core.h>
#include "AppPaths.h"
#include "dsp/Language.h"

// Language choice of the user: %APPDATA%\MixSight\language.txt ("sk" / "en").
// Written by the installer and by the SK/EN button; without it the Windows language decides.
namespace mixsight
{
inline juce::String tr (const char* sk, const char* en) { return juce::String::fromUTF8 (kmf::pick (sk, en)); }

inline juce::File languageFile() { return appData().getChildFile ("language.txt"); }

inline bool parseLanguage (const juce::String& code, kmf::Language& out)
{
    const auto c = code.trim().toLowerCase();
    if (c == "sk") { out = kmf::Language::sk; return true; }
    if (c == "en") { out = kmf::Language::en; return true; }
    return false;
}

inline void loadLanguage()
{
    kmf::Language l;
    if (! parseLanguage (juce::SystemStats::getEnvironmentVariable ("MIXSIGHT_LANG", {}), l)
        && ! parseLanguage (languageFile().loadFileAsString(), l))
    {
        const auto sys = juce::SystemStats::getUserLanguage().toLowerCase();
        l = sys.startsWith ("sk") || sys.startsWith ("cs") ? kmf::Language::sk : kmf::Language::en;
    }
    kmf::setLanguage (l);
}

inline bool saveLanguage (kmf::Language l)
{
    kmf::setLanguage (l);
    return languageFile().replaceWithText (l == kmf::Language::en ? "en" : "sk");
}
} // namespace mixsight
