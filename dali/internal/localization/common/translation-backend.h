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

#pragma once

// EXTERNAL INCLUDES
#include <dali/public-api/common/dali-namespace.h>
#include <cstdint>
#include <string>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
/**
 * Platform lookups return the final display string, including any fallback.
 * The domain and singular ID are non-null C strings. An empty domain uses
 * the default domain. A null plural ID requests a singular lookup.
 */
namespace Translation
{
inline std::string GetUntranslatedText(const char* resourceId, const char* pluralResourceId, uint32_t quantity)
{
  return (pluralResourceId && quantity != 1u) ? pluralResourceId : resourceId;
}

/**
 * @brief Translates using the default language selected by gettext (LC_MESSAGES and LANGUAGE).
 * Returns the source text on platforms without gettext.
 */
std::string TranslateInDefaultLanguage(const char* domain, const char* resourceId, const char* pluralResourceId, uint32_t quantity);

/**
 * @brief Translates using a normalized, nonempty locale name.
 */
std::string TranslateInLanguage(const char* domain, const char* resourceId, const char* pluralResourceId, uint32_t quantity, const std::string& language);

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
