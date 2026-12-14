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
#include <dali/internal/system/common/thread-controller.h>

// INTERNAL INCLUDES
#include <dali/internal/adaptor/common/combined-update-render-controller.h>
#include <dali/internal/adaptor/common/thread-controller-interface.h>
#include <dali/internal/system/common/environment-options.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
ThreadController::ThreadController(AdaptorInternalServices& adaptorInterfaces, const EnvironmentOptions& environmentOptions, ThreadMode threadMode)
: mThreadControllerInterface(NULL)
{
  switch(environmentOptions.GetThreadingMode())
  {
    case ThreadingMode::COMBINED_UPDATE_RENDER:
    {
      mThreadControllerInterface = new CombinedUpdateRenderController(adaptorInterfaces, environmentOptions, threadMode);
      break;
    }
  }
}

ThreadController::~ThreadController()
{
  delete mThreadControllerInterface;
}

void ThreadController::Initialize()
{
  mThreadControllerInterface->Initialize();
}

void ThreadController::Start()
{
  mThreadControllerInterface->Start();
}

void ThreadController::Pause()
{
  mThreadControllerInterface->Pause();
}

void ThreadController::Resume()
{
  mThreadControllerInterface->Resume();
}

void ThreadController::Stop()
{
  mThreadControllerInterface->Stop();
}

void ThreadController::StopRendering()
{
  mThreadControllerInterface->StopRendering();
}

void ThreadController::RequestUpdate()
{
  mThreadControllerInterface->RequestUpdate();
}

void ThreadController::RequestUpdateOnce(UpdateMode updateMode)
{
  mThreadControllerInterface->RequestUpdateOnce(updateMode);
}

void ThreadController::ReplaceSurface(Dali::Integration::RenderSurfaceInterface* newSurface)
{
  mThreadControllerInterface->ReplaceSurface(newSurface);
}

void ThreadController::DeleteSurface(Dali::Integration::RenderSurfaceInterface* surface)
{
  mThreadControllerInterface->DeleteSurface(surface);
}

void ThreadController::ResizeSurface()
{
  mThreadControllerInterface->ResizeSurface();
}

void ThreadController::WaitForGraphicsInitialization()
{
  mThreadControllerInterface->WaitForGraphicsInitialization();
}

void ThreadController::SetRenderRefreshRate(unsigned int numberOfVSyncsPerRender)
{
  mThreadControllerInterface->SetRenderRefreshRate(numberOfVSyncsPerRender);
}

void ThreadController::SetMaximumRenderFrameRate(float maximumRenderFrameRate)
{
  mThreadControllerInterface->SetMaximumRenderFrameRate(maximumRenderFrameRate);
}

void ThreadController::SetPreRenderCallback(CallbackBase* callback)
{
  mThreadControllerInterface->SetPreRenderCallback(callback);
}

void ThreadController::AddSurface(Dali::Integration::RenderSurfaceInterface* newSurface)
{
  mThreadControllerInterface->AddSurface(newSurface);
}

void ThreadController::UpdateEnvironmentOptions()
{
  mThreadControllerInterface->UpdateEnvironmentOptions();
}

int32_t ThreadController::GetThreadId() const
{
  return mThreadControllerInterface->GetThreadId();
}

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE
