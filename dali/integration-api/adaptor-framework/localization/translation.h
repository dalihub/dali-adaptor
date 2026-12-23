#ifndef DALI_INTEGRATION_TRANSLATION_H
#define DALI_INTEGRATION_TRANSLATION_H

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

// EXTERNAL INCLUDES
#include <dali/public-api/common/dali-namespace.h>
#include <cstdint>
#include <string>

// INTERNAL INCLUDES
#include <dali/public-api/dali-adaptor-common.h>

namespace DALI_NAMESPACE
{
namespace Integration
{
/**
 * @brief Translates gettext messages in the requested language.
 *
 * @code
 * Requested language
 * ├── System language (empty) → gettext
 * └── Explicit language       → normalize locale
 *     ├── Tizen
 *     │   ├── Locale APIs available   → Tizen locale APIs
 *     │   └── Locale APIs unavailable → gettext
 *     ├── Ubuntu ──┐
 *     └── Windows ─┴─→ shared .mo catalog reader
 * @endcode
 *
 * Other Linux X11 profiles use the same backend as Ubuntu.
 * Android and macOS return untranslated messages.
 *
 * Use a POSIX locale name or a simple language-region tag. For example,
 * "ko-KR", "ko_KR.utf8", and "ko_KR.UTF-8" are normalized to "ko_KR".
 * String arguments are read up to the first null character (`\0`).
 *
 * Call on the event thread.
 *
 * Explicit lookups through the Tizen locale APIs may empty `LANGUAGE`
 * for the process. Subsequent gettext lookups then follow `LC_MESSAGES`.
 */
namespace Translation
{
/**
 * @brief Translates a message.
 *
 * @param[in] resourceId The message ID (gettext msgid)
 * @param[in] domain The text domain, or empty for the default domain
 * @param[in] language The locale name, or empty to use gettext settings
 * @return The translation, or @a resourceId when no translation is available
 */
DALI_ADAPTOR_API std::string GetText(const std::string& resourceId, const std::string& domain, const std::string& language);

/**
 * @brief Translates a message using the catalog's plural rule.
 *
 * @param[in] resourceId The singular message ID (gettext msgid)
 * @param[in] pluralResourceId The plural message ID (gettext msgid_plural)
 * @param[in] quantity The quantity that selects the form
 * @param[in] domain The text domain, or empty for the default domain
 * @param[in] language The locale name, or empty to use gettext settings
 * @return The selected form. If untranslated, returns the singular ID for a quantity of 1
 * and the plural ID otherwise. Returns an empty string if either ID is empty.
 */
DALI_ADAPTOR_API std::string GetPluralText(const std::string& resourceId, const std::string& pluralResourceId, uint32_t quantity, const std::string& domain, const std::string& language);

} // namespace Translation
} // namespace Integration
} // namespace DALI_NAMESPACE

#endif // DALI_INTEGRATION_TRANSLATION_H
