#ifndef APPMODEL_COMPONENT_BASED_H
#define APPMODEL_COMPONENT_BASED_H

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

// INTERNAL INCLUDES
#include <dali/public-api/dali-adaptor-common.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
class AppModelComponentBased
{
public: // Construction & Destruction
        /**
         * Constructor
         */
  AppModelComponentBased();

  /**
   * Destructor
   */
  ~AppModelComponentBased();

public:
  int  AppMain(void* data);
  void AppExit();

private:
  AppModelComponentBased(const AppModelComponentBased&)            = delete; ///< Deleted copy constructor.
  AppModelComponentBased& operator=(const AppModelComponentBased&) = delete; ///< Deleted copy assignment operator.

private: // impl members
  struct Impl;
  Impl* mImpl;
};
} //namespace Adaptor
} //namespace Internal
} //namespace DALI_NAMESPACE

#endif // APPMODEL_COMPONENT_BASED_H
