#pragma once
#include <atomic>

// UI language, shared by every MixSight instance in the process. Pure C++ (no JUCE), so the
// analyzer can pick the text of an alert on the audio thread.
namespace kmf
{
enum class Language { sk = 0, en = 1 };

inline std::atomic<int>& languageStore() noexcept { static std::atomic<int> l { (int) Language::sk }; return l; }
inline Language getLanguage() noexcept            { return (Language) languageStore().load (std::memory_order_relaxed); }
inline void setLanguage (Language l) noexcept     { languageStore().store ((int) l, std::memory_order_relaxed); }

// Both texts stand next to each other in the code, so a missing translation does not compile.
inline const char* pick (const char* sk, const char* en) noexcept { return getLanguage() == Language::en ? en : sk; }
} // namespace kmf
