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
#include <dali-test-suite-utils.h>
#include <dali/dali.h>
#include <dali/devel-api/adaptor-framework/event-thread-callback.h>
#include <dali/extension-api/adaptor-framework/event-thread-callback.h>

using namespace Dali;

void utc_dali_event_thread_callback_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_event_thread_callback_cleanup(void)
{
  test_return_value = TET_PASS;
}

namespace
{
void DummyCallback()
{
}
} // namespace

int UtcDaliEventThreadCallbackTypedCallbackP(void)
{
  Extension::EventThreadCallback eventThreadCallback(Callback<void()>::New(&DummyCallback));

  DALI_TEST_CHECK(eventThreadCallback.GetId() != 0u);

  // The trigger must never block; it only wakes up the event thread.
  eventThreadCallback.Trigger();

  END_TEST;
}

int UtcDaliEventThreadCallbackEmptyCallbackP(void)
{
  Extension::EventThreadCallback eventThreadCallback(Callback<void()>{});

  DALI_TEST_EQUALS(eventThreadCallback.GetId(), 0u, TEST_LOCATION);

  // Nothing to call, so triggering is a no-op.
  eventThreadCallback.Trigger();

  END_TEST;
}

int UtcDaliEventThreadCallbackRawCallbackP(void)
{
  Extension::EventThreadCallback eventThreadCallback(MakeCallback(&DummyCallback));

  DALI_TEST_CHECK(eventThreadCallback.GetId() != 0u);

  eventThreadCallback.Trigger();

  END_TEST;
}

int UtcDaliEventThreadCallbackDevelP(void)
{
  // The devel-api class is kept for binary compatibility and forwards to the extension-api one.
  Dali::EventThreadCallback eventThreadCallback(MakeCallback(&DummyCallback));

  DALI_TEST_CHECK(eventThreadCallback.GetId() != 0u);

  eventThreadCallback.Trigger();

  END_TEST;
}
