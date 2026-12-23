#ifndef DALI_ADAPTOR_LOCALE_UTILS_H
#define DALI_ADAPTOR_LOCALE_UTILS_H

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
 */

// EXTERNAL INCLUDES
#include <dali/public-api/actors/actor-enumerations.h>
#include <dali/public-api/common/dali-string-view.h>

// INTERNAL INCLUDES
#include <dali/public-api/dali-adaptor-common.h>

namespace DALI_NAMESPACE
{
/**
 * @brief Provides locale-related utility functions.
 * @ingroup dali_adaptor_framework
 * @SINCE_3_0.6
 */
namespace LocaleUtils
{
/**
 * @brief Returns the layout direction for the specified language.
 *
 * The language can be specified as a POSIX-style locale name (e.g., "en_US.UTF-8")
 * or a language tag (e.g., "az-Arab").
 * An explicitly specified script takes precedence over the language's default
 * layout direction. Encoding suffixes and POSIX locale modifiers are ignored.
 *
 * @SINCE_3_0.6
 * @param[in] language The language to query
 * @return LayoutDirection::LEFT_TO_RIGHT or LayoutDirection::RIGHT_TO_LEFT.
 *         Defaults to LayoutDirection::LEFT_TO_RIGHT if the input is empty
 *         or its direction cannot be determined.
 */
DALI_ADAPTOR_API LayoutDirection::Type GetLayoutDirection(StringView language);

} // namespace LocaleUtils
} // namespace DALI_NAMESPACE

#endif // DALI_ADAPTOR_LOCALE_UTILS_H
