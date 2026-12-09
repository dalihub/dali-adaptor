#ifndef DALI_INTEGRATION_LOCALE_CONTEXT_H
#define DALI_INTEGRATION_LOCALE_CONTEXT_H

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
#include <dali/public-api/actors/actor-enumerations.h>
#include <dali/public-api/common/dali-namespace.h>
#include <string>

// INTERNAL INCLUDES
#include <dali/public-api/dali-adaptor-common.h>

namespace DALI_NAMESPACE
{
namespace Integration
{
/**
 * @brief Queries DALi's stored locale and the direction of locale strings.
 *
 * GetLocaleName() and GetLanguageCode() read stored values without initializing
 * them. Access these getters on the event thread, or serialize access before
 * startup. The returned references reflect later locale updates; copy their
 * values under the same access conditions before retaining them across updates
 * or passing them to worker threads.
 * GetDirection() is an independent query and may be called from any thread.
 */
namespace LocaleContext
{
/**
 * @brief Returns the stored locale name without its encoding suffix.
 *
 * Returns the original locale string up to the first '.'.
 * For example, "en_US.UTF8" becomes "en_US".
 *
 * @return The stored locale name, or an empty string before initialization
 */
DALI_ADAPTOR_API const std::string& GetLocaleName();

/**
 * @brief Returns the stored language component of the locale.
 *
 * Returns the original locale string up to the first '_', or the whole string
 * if no '_' is present. For example, "en_US.UTF-8" becomes "en", while "en-US"
 * and "en.UTF8" remain unchanged.
 *
 * @return The stored language component, or an empty string before initialization
 */
DALI_ADAPTOR_API const std::string& GetLanguageCode();

/**
 * @brief Returns the layout direction of a locale or language tag.
 *
 * Accepts case-insensitive Tizen locale names and BCP 47 language/script
 * prefixes with '-' or '_' separators. An explicit script before a region,
 * variant or extension takes precedence over the language's default direction.
 * Encoding suffixes and POSIX modifiers do not affect the direction.
 * For example, "en_US.UTF8" and "ar-Latn" return LEFT_TO_RIGHT;
 * "az-Arab" returns RIGHT_TO_LEFT.
 *
 * Uses the same direction policy as RootLayer and platform input method
 * contexts. Does not read the stored locale or require an Adaptor instance.
 * Script support depends on the linked HarfBuzz version. This query does not
 * validate complete tags or infer likely scripts.
 *
 * @param[in] locale Locale name or language tag
 * @return LEFT_TO_RIGHT or RIGHT_TO_LEFT; an empty or invalid primary language,
 * an unsupported language without an explicit script, or an unsupported
 * explicit script defaults to LEFT_TO_RIGHT
 */
DALI_ADAPTOR_API LayoutDirection::Type GetDirection(const std::string& locale);

} // namespace LocaleContext
} // namespace Integration
} // namespace DALI_NAMESPACE

#endif // DALI_INTEGRATION_LOCALE_CONTEXT_H
