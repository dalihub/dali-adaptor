#pragma once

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

#include <dali/public-api/object/any.h>
#include <dali/public-api/dali-adaptor-common.h>

namespace Dali
{
namespace Integration
{
/**
 * @brief Optional access to a backend's borrowed native web view or context.
 *
 * Implement this interface alongside WebEnginePlugin or WebEngineContext.
 * Existing web engine interfaces do not require this capability.
 */
class DALI_ADAPTOR_API WebEngineNativeHandleProvider
{
public:
  virtual ~WebEngineNativeHandleProvider() = default;

  /**
   * @brief Returns the native pointer in its original backend type.
   * @return A borrowed pointer, or an empty Any if unavailable.
   * @note Call on the adaptor event thread. This does not retain the native object.
   */
  virtual Dali::Any GetNativeHandle() const = 0;
};
} // namespace Integration
} // namespace Dali
