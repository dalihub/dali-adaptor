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
#include <dali/extension-api/adaptor-framework/event-thread-callback.h>

// INTERNAL INCLUDES
#include <dali/integration-api/adaptor-framework/trigger-event-factory.h>

namespace DALI_NAMESPACE
{
namespace Extension
{
struct EventThreadCallback::Impl
{
  Dali::TriggerEventFactory::TriggerEventPtr eventTrigger;
  uint32_t                                   id{0u};
};

EventThreadCallback::EventThreadCallback(Callback<void()> callback)
: mImpl(new Impl())
{
  if(callback)
  {
    mImpl->eventTrigger = TriggerEventFactory::CreateTriggerEvent(callback.Release());
    mImpl->id           = mImpl->eventTrigger->GetId();
  }
}

EventThreadCallback::EventThreadCallback(CallbackBase* callback)
: mImpl(new Impl())
{
  mImpl->eventTrigger = TriggerEventFactory::CreateTriggerEvent(callback);
  mImpl->id           = mImpl->eventTrigger->GetId();
}

EventThreadCallback::~EventThreadCallback()
{
  delete mImpl;
}

void EventThreadCallback::Trigger()
{
  if(mImpl->eventTrigger)
  {
    mImpl->eventTrigger->Trigger();
  }
}

uint32_t EventThreadCallback::GetId() const
{
  return mImpl->id;
}

} // namespace Extension
} //namespace DALI_NAMESPACE
