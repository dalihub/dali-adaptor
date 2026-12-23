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
 * @brief Implementation of Dali::Integration::Translation.
 */
namespace Translation
{
/**
 * @copydoc Dali::Integration::Translation::GetText()
 */
std::string GetText(const std::string& resourceId, const std::string& domain, const std::string& language);

/**
 * @copydoc Dali::Integration::Translation::GetPluralText()
 */
std::string GetPluralText(const std::string& resourceId, const std::string& pluralResourceId, uint32_t quantity, const std::string& domain, const std::string& language);

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
