/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

// CLASS HEADER
#include <dali/internal/localization/common/translation-impl.h>

// EXTERNAL INCLUDES
#include <algorithm>
#include <string_view>

// INTERNAL INCLUDES
#include <dali/internal/localization/common/translation-backend.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Translation
{
namespace
{
char ToAsciiLower(char character)
{
  return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
}

bool IsAsciiLetter(char character)
{
  const char lower = ToAsciiLower(character);
  return lower >= 'a' && lower <= 'z';
}

bool IsUtf8Codeset(std::string_view codeset)
{
  const std::string_view utf8 = codeset.size() == 4u ? "utf8" : "utf-8";
  return std::equal(codeset.begin(), codeset.end(), utf8.begin(), utf8.end(), [](char actual, char expected)
  {
    return ToAsciiLower(actual) == expected;
  });
}

std::string NormalizeLanguage(std::string_view language)
{
  const auto  modifier = language.find('@');
  const auto  locale   = language.substr(0u, modifier);
  const auto  dot      = locale.find('.');
  const auto  name     = locale.substr(0u, dot);
  std::string normalized(language);

  // Convert simple language-region tags. Scripts and other subtags have no direct POSIX spelling.
  const auto dash = name.find('-');
  if((dash == 2u || dash == 3u) && name.size() == dash + 3u &&
     std::all_of(name.begin(), name.begin() + dash, IsAsciiLetter) &&
     std::all_of(name.begin() + dash + 1u, name.end(), IsAsciiLetter))
  {
    std::transform(name.begin(), name.begin() + dash, normalized.begin(), ToAsciiLower);
    normalized[dash] = '_';
    for(auto index = dash + 1u; index < name.size(); ++index)
    {
      normalized[index] = static_cast<char>(ToAsciiLower(name[index]) - 'a' + 'A');
    }
  }

  // App-core and the .mo lookup already try UTF-8 first when the codeset is omitted.
  if(dot != std::string_view::npos && !name.empty() && IsUtf8Codeset(locale.substr(dot + 1u)))
  {
    normalized.erase(dot, locale.size() - dot);
  }
  return normalized;
}

std::string Translate(const char* resourceId, const char* pluralResourceId, uint32_t quantity, const char* domain, const char* language)
{
  // Both gettext and app-core interpret these strings up to the first NUL.
  if(resourceId[0] == '\0' || (pluralResourceId && pluralResourceId[0] == '\0'))
  {
    return {};
  }
  if(language[0] == '\0')
  {
    return TranslateInDefaultLanguage(domain, resourceId, pluralResourceId, quantity);
  }
  return TranslateInLanguage(domain, resourceId, pluralResourceId, quantity, NormalizeLanguage(language));
}
} // unnamed namespace

std::string GetText(const std::string& resourceId, const std::string& domain, const std::string& language)
{
  return Translate(resourceId.c_str(), nullptr, 0u, domain.c_str(), language.c_str());
}

std::string GetPluralText(const std::string& resourceId, const std::string& pluralResourceId, uint32_t quantity, const std::string& domain, const std::string& language)
{
  return Translate(resourceId.c_str(), pluralResourceId.c_str(), quantity, domain.c_str(), language.c_str());
}

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
