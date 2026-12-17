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

// CLASS HEADER
#include <dali/devel-api/adaptor-framework/event-thread-callback.h>

// INTERNAL INCLUDES
#include <dali/extension-api/adaptor-framework/event-thread-callback.h>

namespace DALI_NAMESPACE
{
struct EventThreadCallback::Impl
{
  explicit Impl(CallbackBase* callback)
  : eventThreadCallback(callback)
  {
  }

  Dali::Extension::EventThreadCallback eventThreadCallback;
};

EventThreadCallback::EventThreadCallback(CallbackBase* callback)
: mImpl(new Impl(callback))
{
}

EventThreadCallback::~EventThreadCallback()
{
  delete mImpl;
}

void EventThreadCallback::Trigger()
{
  mImpl->eventThreadCallback.Trigger();
}

uint32_t EventThreadCallback::GetId() const
{
  return mImpl->eventThreadCallback.GetId();
}

} //namespace DALI_NAMESPACE
