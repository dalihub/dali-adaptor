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

// FUNCTION HEADER
#include <dali/internal/localization/common/translation-backend.h>

// EXTERNAL INCLUDES
#include <libintl.h> // glibc on Linux, libintl of windows-dependencies on Windows

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Translation
{
std::string TranslateInDefaultLanguage(const char* domain, const char* resourceId, const char* pluralResourceId, uint32_t quantity)
{
  const char* selectedDomain = domain[0] == '\0' ? nullptr : domain;
  const char* translated     = pluralResourceId ? dngettext(selectedDomain, resourceId, pluralResourceId, quantity)
                                                : dgettext(selectedDomain, resourceId);
  return translated ? std::string(translated) : GetUntranslatedText(resourceId, pluralResourceId, quantity);
}

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
