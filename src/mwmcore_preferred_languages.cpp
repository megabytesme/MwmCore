#include "platform/preferred_languages.hpp"

#include <algorithm>

namespace languages
{
namespace
{
buffer_vector<std::string, 4> const & DefaultLanguages()
{
  static buffer_vector<std::string, 4> const languages = [] {
    buffer_vector<std::string, 4> result;
    result.push_back("en");
    return result;
  }();
  return languages;
}
}  // namespace

std::string GetPreferred()
{
  return "en";
}

std::string GetCurrentOrig()
{
  return "en";
}

std::string Normalize(std::string_view lang)
{
  return std::string{lang.substr(0, lang.find_first_of("-_ "))};
}

std::string GetCurrentNorm()
{
  return "en";
}

std::vector<std::string> GetSystemPreferredLanguageCodes()
{
  return {"en"};
}

std::string GetTwine(std::string const & lang)
{
  auto const normalized = Normalize(lang);
  if (normalized == "zh")
    return lang.find("Hant") != std::string::npos ? "zh-Hant" : "zh-Hans";
  return normalized;
}

std::string GetCurrentTwine()
{
  return "en";
}

buffer_vector<std::string, 4> const & GetSystemPreferred()
{
  return DefaultLanguages();
}
}  // namespace languages
