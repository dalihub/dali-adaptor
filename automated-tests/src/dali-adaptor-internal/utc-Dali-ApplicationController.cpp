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
#include <dali/devel-api/adaptor-framework/application-devel.h>
#include <dali/devel-api/adaptor-framework/async-task-manager.h>
#include <dali/devel-api/adaptor-framework/lifecycle-controller.h>
#include <dali/devel-api/common/singleton-service.h>
#include <dali/integration-api/adaptor-framework/application-controller.h>
#include <dali/public-api/object/base-object.h>

#include <atomic>
#include <chrono>
#include <future>
#include <thread>

// INTERNAL INCLUDES
#include <dali/internal/adaptor/common/application-controller-impl.h>

using namespace Dali;

void utc_dali_application_controller_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_application_controller_cleanup(void)
{
  test_return_value = TET_PASS;
}

namespace
{
using ControllerImpl = Internal::Adaptor::ApplicationController;

class SentinelSingleton : public BaseObject
{
public:
  explicit SentinelSingleton(std::atomic<bool>& destroyedFlag)
  : mDestroyedFlag(destroyedFlag)
  {
  }

  ~SentinelSingleton() override
  {
    mDestroyedFlag.store(true);
  }

private:
  std::atomic<bool>& mDestroyedFlag;
};

class SentinelHandle : public BaseHandle
{
public:
  explicit SentinelHandle(SentinelSingleton* impl)
  : BaseHandle(impl)
  {
  }
};

void OnTaskCompleted(AsyncTaskPtr task)
{
}

class SlowTask : public AsyncTask
{
public:
  SlowTask(std::promise<void>& started, std::atomic<bool>& finishedFlag)
  : AsyncTask(MakeCallback(OnTaskCompleted)),
    mStarted(started),
    mFinishedFlag(finishedFlag)
  {
  }

  void Process() override
  {
    mStarted.set_value();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    mFinishedFlag.store(true);
  }

  StringView GetTaskName() const override
  {
    return StringView("SlowTask");
  }

private:
  std::promise<void>& mStarted;
  std::atomic<bool>&  mFinishedFlag;
};
} // anonymous namespace

int UtcDaliApplicationControllerPostTerminateReleasesLaunchpadReferenceP(void)
{
  std::atomic<bool> sentinelDestroyed{false};
  bool              terminateSignalFired = false;

  ApplicationPreInitialize(nullptr, nullptr);

  {
    // The application shares the controller with the Launchpad reference.
    ApplicationController controller = ApplicationController::New(PositionSize(0, 0, 100, 100));
    DALI_TEST_CHECK(controller);
    DALI_TEST_CHECK(ControllerImpl::GetLaunchpadApplicationController());
    DALI_TEST_CHECK(ControllerImpl::GetLaunchpadApplicationController().Get() == &GetImplementation(controller));

    {
      SentinelHandle sentinel(new SentinelSingleton(sentinelDestroyed));
      SingletonService::Get().Register(DALI_TYPE_ID(SentinelSingleton), sentinel);
    }

    ConnectionTracker tracker;
    LifecycleController::Get().TerminateSignal().Connect(&tracker, [&]()
    {
      terminateSignalFired = true;
    });

    controller.PreTerminate();
    DALI_TEST_CHECK(ControllerImpl::GetLaunchpadApplicationController());

    controller.PostTerminate();
    DALI_TEST_CHECK(terminateSignalFired);
    DALI_TEST_CHECK(!ControllerImpl::GetLaunchpadApplicationController());

    // The application still holds the controller, so the singletons are alive.
    DALI_TEST_CHECK(!sentinelDestroyed.load());
  }

  // Releasing the last reference destroys the controller and the singletons.
  DALI_TEST_CHECK(sentinelDestroyed.load());

  END_TEST;
}

int UtcDaliApplicationControllerDestroyJoinsAsyncTaskThreadP(void)
{
  std::promise<void> taskStarted;
  std::atomic<bool>  taskFinished{false};

  ApplicationPreInitialize(nullptr, nullptr);

  {
    ApplicationController controller = ApplicationController::New(PositionSize(0, 0, 100, 100));
    DALI_TEST_CHECK(controller);

    AsyncTaskManager::Get().AddTask(new SlowTask(taskStarted, taskFinished));

    // The task must be running when the controller is destroyed.
    taskStarted.get_future().wait();

    controller.PreTerminate();
    controller.PostTerminate();
  }

  // The worker thread is joined with the controller, so the running task must have finished.
  DALI_TEST_CHECK(taskFinished.load());

  END_TEST;
}
