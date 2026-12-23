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
#include <dali/integration-api/adaptor-framework/localization/translation.h>

// INTERNAL INCLUDES
#include <dali/internal/localization/common/translation-impl.h>

namespace DALI_NAMESPACE
{
namespace Integration
{
namespace Translation
{
std::string GetText(const std::string& resourceId, const std::string& domain, const std::string& language)
{
  return Internal::Adaptor::Translation::GetText(resourceId, domain, language);
}

std::string GetPluralText(const std::string& resourceId, const std::string& pluralResourceId, uint32_t quantity, const std::string& domain, const std::string& language)
{
  return Internal::Adaptor::Translation::GetPluralText(resourceId, pluralResourceId, quantity, domain, language);
}

} // namespace Translation
} // namespace Integration
} // namespace DALI_NAMESPACE
