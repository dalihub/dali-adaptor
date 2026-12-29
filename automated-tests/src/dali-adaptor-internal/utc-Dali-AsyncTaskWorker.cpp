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
#include <dali-test-suite-utils.h>

// INTERNAL INCLUDES
#include <dali/internal/system/common/async-task-manager-impl.h>

int UtcDaliAsyncTaskWorkerRequestBeforeWait(void)
{
  Dali::Internal::Adaptor::AsyncTaskThreadState worker;
  DALI_TEST_CHECK(worker.Request());

  // A producer queues work after the empty pop but before the worker takes the wait lock.
  DALI_TEST_CHECK(!worker.Request());
  DALI_TEST_CHECK(!worker.PrepareToWait());

  // Once the retry finds an empty queue, the next request must wake the idle worker.
  DALI_TEST_CHECK(worker.PrepareToWait());
  DALI_TEST_CHECK(worker.Request());
  DALI_TEST_CHECK(worker.PrepareToWait());
  END_TEST;
}

int UtcDaliAsyncTaskWorkerCoalescesBusyRequests(void)
{
  Dali::Internal::Adaptor::AsyncTaskThreadState busyWorker;
  Dali::Internal::Adaptor::AsyncTaskThreadState idleWorker;
  DALI_TEST_CHECK(busyWorker.Request());

  // A busy worker must let the manager keep looking for an idle worker.
  DALI_TEST_CHECK(!busyWorker.Request());
  DALI_TEST_CHECK(idleWorker.Request());
  DALI_TEST_CHECK(!busyWorker.Request());
  DALI_TEST_CHECK(!busyWorker.PrepareToWait());
  DALI_TEST_CHECK(busyWorker.PrepareToWait());
  DALI_TEST_CHECK(idleWorker.PrepareToWait());
  END_TEST;
}
