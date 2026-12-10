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

// App-core is assumed to have the lookup in a given language from Tizen 10.1.
#ifdef OVER_TIZEN_VERSION_10_1
// EXTERNAL INCLUDES
#include <app_core_base.h>
#include <dali/integration-api/debug.h>
#include <mutex>
#endif

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Translation
{
#ifdef OVER_TIZEN_VERSION_10_1
namespace
{
/**
 * Logs a failed lookup when (language, error) differs from the last pair logged,
 * so that a subtree in such a language does not log once per text.
 * May be called on any thread.
 */
void LogFailure(const std::string& language, int error)
{
  static std::mutex  mutex;
  static std::string lastLanguage;
  static int         lastError = APP_CORE_BASE_ERROR_NONE;

  std::lock_guard<std::mutex> lock(mutex);
  if(language != lastLanguage || error != lastError)
  {
    lastLanguage = language;
    lastError    = error;
    DALI_LOG_ERROR("Translation in \"%s\" failed (error %d); the message is not translated\n", language.c_str(), error);
  }
}
} // unnamed namespace

std::string TranslateInLanguage(const char* domain, const char* resourceId, const char* pluralResourceId, uint32_t quantity, const std::string& language)
{
  // App-core owns the returned text.
  const char* translated = nullptr;
  const int   result     = pluralResourceId ? app_core_locale_manager_get_plural_text(domain, resourceId, pluralResourceId, quantity, language.c_str(), &translated)
                                            : app_core_locale_manager_get_text(domain, resourceId, language.c_str(), &translated);
  if(result != APP_CORE_BASE_ERROR_NONE || translated == nullptr)
  {
    LogFailure(language, result);
    return GetUntranslatedText(resourceId, pluralResourceId, quantity);
  }

  return translated;
}
#else
std::string TranslateInLanguage(const char* domain, const char* resourceId, const char* pluralResourceId, uint32_t quantity, const std::string& /* language */)
{
  return TranslateInDefaultLanguage(domain, resourceId, pluralResourceId, quantity);
}
#endif

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
