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
#include <dali/integration-api/adaptor-framework/locale-context.h>

// INTERNAL INCLUDES
#include <dali/internal/system/common/locale-context.h>
#include <dali/internal/system/common/locale-utils.h>

namespace DALI_NAMESPACE
{
namespace Integration
{
namespace LocaleContext
{
const std::string& GetLocaleName()
{
  return Internal::Adaptor::Locale::GetLocaleName();
}

const std::string& GetLanguageCode()
{
  return Internal::Adaptor::Locale::GetLanguageCode();
}

LayoutDirection::Type GetDirection(const std::string& locale)
{
  return Internal::Adaptor::Locale::GetDirection(locale) == Internal::Adaptor::Locale::RIGHT_TO_LEFT
           ? LayoutDirection::RIGHT_TO_LEFT : LayoutDirection::LEFT_TO_RIGHT;
}

} // namespace LocaleContext
} // namespace Integration
} // namespace DALI_NAMESPACE
