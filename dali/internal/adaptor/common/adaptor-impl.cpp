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
#include <dali/internal/adaptor/common/adaptor-builder-impl.h>
#include <dali/internal/adaptor/common/adaptor-impl.h>

// EXTERNAL INCLUDES
#include <dali/devel-api/actors/actor-devel.h>
#include <dali/devel-api/object/object-registry.h>
#include <dali/integration-api/addon-manager.h>
#include <dali/integration-api/core.h>
#include <dali/integration-api/debug.h>
#include <dali/integration-api/events/key-event-integ.h>
#include <dali/integration-api/events/touch-event-integ.h>
#include <dali/integration-api/events/wheel-event-integ.h>
#include <dali/integration-api/input-options.h>
#include <dali/integration-api/processor-interface.h>
#include <dali/integration-api/profiling.h>
#include <dali/integration-api/queue/queue-benchmark-instrumentation.h>
#include <dali/integration-api/string-utils.h>
#include <dali/integration-api/trace.h>
#include <dali/public-api/actors/layer.h>
#include <dali/public-api/events/wheel-event.h>
#include <dali/public-api/math/math-utils.h>
#include <dali/public-api/object/any.h>

#if defined(_WIN32)
#include <filesystem>
#else
#include <sys/stat.h>
#endif
#include <cerrno>

// INTERNAL INCLUDES
#include <dali/public-api/dali-adaptor-common.h>

#include <dali/devel-api/adaptor-framework/environment-variable.h>
#include <dali/devel-api/text-abstraction/font-client.h>
#include <dali/integration-api/adaptor-framework/accessibility/accessibility-bridge.h>
#include <dali/integration-api/adaptor-framework/file-download/file-download-plugin-proxy.h> ///< For FileDownloadPluginProxy::Shutdown

#include <dali/internal/accessibility/common/tts-player-impl.h>
#include <dali/internal/adaptor/common/lifecycle-observer.h>
#include <dali/internal/adaptor/common/thread-controller-interface.h>
#include <dali/internal/addons/common/addon-manager-factory.h>
#include <dali/internal/addons/common/addon-manager-impl.h>
#include <dali/internal/app-entity/common/entity-data-host.h>
#include <dali/internal/graphics/common/graphics-backend-impl.h> ///< For Dali::Graphics::Internal::IsGraphicsBackendSet and etc
#include <dali/internal/graphics/common/graphics-factory.h>      ///< For Dali::Internal::Adaptor::ResetGraphicsLibrary and GetGraphicsLibraryHandle
#include <dali/internal/imaging/common/image-loader-plugin-proxy.h>
#include <dali/internal/imaging/common/image-loader.h>
#include <dali/internal/system/common/callback-manager.h>
#include <dali/internal/system/common/configuration-manager.h>
#include <dali/internal/system/common/environment-variables.h>
#include <dali/internal/system/common/locale-context.h>
#include <dali/internal/system/common/locale-utils.h>
#include <dali/internal/system/common/logging.h>
#include <dali/internal/system/common/object-profiler.h>
#include <dali/internal/system/common/performance-interface-factory.h>
#include <dali/internal/system/common/system-error-print.h>
#include <dali/internal/system/common/system-factory.h>
#include <dali/internal/system/common/system-settings-impl.h>
#include <dali/internal/system/common/thread-controller.h>
#include <dali/internal/text/text-abstraction/shaping-impl.h>
#include <dali/internal/thread/common/thread-settings-impl.h>
#include <dali/internal/window-system/common/display-connection.h>
#include <dali/internal/window-system/common/display-utils.h> // For Utils::MakeUnique
#include <dali/internal/window-system/common/event-handler.h>
#include <dali/internal/window-system/common/window-impl.h>
#include <dali/internal/window-system/common/window-render-surface.h>
#include <dali/internal/window-system/common/window-system-impl.h>

using Dali::Integration::ToDaliString;
using Dali::TextAbstraction::FontClient;

extern std::string GetSystemCachePath();
extern std::string GetProgramBinaryPath();
extern std::string GetInternalProgramBinaryCachePath();
extern std::string GetCustomProgramBinaryCachePath();

namespace DALI_NAMESPACE::Internal::Adaptor
{
namespace
{
thread_local Adaptor* gThreadLocalAdaptor = nullptr; // raw thread specific pointer to allow Adaptor::Get
thread_local bool     gIsEventThread      = false;   // set once on the event thread, never cleared

const std::string& GetQueueBenchmarkDumpFile()
{
  static const std::string path = GetSystemCachePath() + "/dali_queue_benchmark.csv";
  return path;
}

DALI_INIT_TRACE_FILTER(gTraceFilter, DALI_TRACE_PERFORMANCE_MARKER, false);

bool EnsureDirectoryExists(const std::string& path)
{
#if defined(_WIN32)
  std::error_code error;
  std::filesystem::create_directories(std::filesystem::u8path(path), error);
  if(error)
  {
    DALI_LOG_ERROR("Error creating directory %s: %s\n", path.c_str(), error.message().c_str());
    return false;
  }
  return true;
#else
  const int result = mkdir(path.c_str(), S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
  if(result != 0 && errno != EEXIST)
  {
    DALI_LOG_ERROR("Error creating directory: %s!\n", path.c_str());
    DALI_PRINT_SYSTEM_ERROR_LOG();
    return false;
  }
  return true;
#endif
}
} // unnamed namespace

Dali::Adaptor* Adaptor::New(Dali::Integration::SceneHolder window, Dali::Integration::RenderSurfaceInterface* surface, EnvironmentOptions* environmentOptions, ThreadMode threadMode)
{
  Dali::Adaptor* adaptor = new Dali::Adaptor;
  Adaptor*       impl    = new Adaptor(window, *adaptor, surface, environmentOptions, threadMode);
  adaptor->mImpl         = impl;

  AdaptorBuilder& adaptorBuilder  = AdaptorBuilder::Get(*(impl->mEnvironmentOptions));
  auto&           graphicsFactory = adaptorBuilder.GetGraphicsFactory();
  impl->Initialize(graphicsFactory);

  AdaptorBuilder::Finalize();

  return adaptor;
}

Dali::Adaptor* Adaptor::New(Dali::Integration::SceneHolder window, EnvironmentOptions* environmentOptions)
{
  Internal::Adaptor::SceneHolder& windowImpl = Dali::GetImplementation(window);
  Dali::Adaptor*                  adaptor    = New(window, windowImpl.GetSurface(), environmentOptions, ThreadMode::NORMAL);
  windowImpl.SetAdaptor(*adaptor);
  return adaptor;
}

Dali::Adaptor* Adaptor::New(GraphicsFactoryInterface& graphicsFactory, Dali::Integration::SceneHolder window, Dali::Integration::RenderSurfaceInterface* surface, EnvironmentOptions* environmentOptions, ThreadMode threadMode)
{
  Dali::Adaptor* adaptor = new Dali::Adaptor;                                                      // Public adaptor
  Adaptor*       impl    = new Adaptor(window, *adaptor, surface, environmentOptions, threadMode); // Impl adaptor
  adaptor->mImpl         = impl;

  impl->Initialize(graphicsFactory);

  return adaptor;
} // Called second

Dali::Adaptor* Adaptor::New(GraphicsFactoryInterface& graphicsFactory, Dali::Integration::SceneHolder window, EnvironmentOptions* environmentOptions)
{
  Internal::Adaptor::SceneHolder& windowImpl = Dali::GetImplementation(window);
  Dali::Adaptor*                  adaptor    = New(graphicsFactory, window, windowImpl.GetSurface(), environmentOptions, ThreadMode::NORMAL);
  windowImpl.SetAdaptor(*adaptor);
  return adaptor;
} // Called first

void Adaptor::Initialize(GraphicsFactoryInterface& graphicsFactory)
{
  // all threads here (event, update, and render) will send their logs to TIZEN Platform's LogMessage handler.
  Dali::Integration::Log::LogFunction logFunction(Dali::TizenPlatform::LogMessage);
  mEnvironmentOptions->SetLogFunction(logFunction);
  mEnvironmentOptions->InstallLogFunction(); // install logging for main thread

  DALI_LOG_RELEASE_INFO("Adaptor::Initialize\n");

  Dali::Internal::Adaptor::ThreadSettings::SetCurrentThreadAsUiThread();

  mPlatformAbstraction = new TizenPlatform::TizenPlatformAbstraction;

  if(mEnvironmentOptions->PerformanceServerRequired())
  {
    mPerformanceInterface = PerformanceInterfaceFactory::CreateInterface(*this, *mEnvironmentOptions);
  }

  mEnvironmentOptions->CreateTraceManager(mPerformanceInterface);
  mEnvironmentOptions->InstallTraceFunction(); // install tracing for main thread

  mCallbackManager = Dali::Internal::Adaptor::GetSystemFactory()->CreateCallbackManager();

  Dali::Internal::Adaptor::SceneHolder* defaultWindow = mWindows.front();

  DALI_ASSERT_DEBUG(defaultWindow->GetSurface() && "Surface not initialized");

  // Keep reference of graphics library handle. (Note that we must hold the reference out of graphics library cpp files)
  mGraphicsLibraryHandle = Dali::Internal::Adaptor::GetGraphicsLibraryHandle();
  DALI_ASSERT_ALWAYS(mGraphicsLibraryHandle && "Graphics library not initialized yet!\n");
  mGraphicsLibraryHandle->SetGraphicsInterface(std::unique_ptr<Graphics::GraphicsInterface>(&graphicsFactory.Create()));

  // Create the AddOnManager
  mAddOnManager.reset(Dali::Internal::AddOnManagerFactory::CreateAddOnManager());

  //@todo Need to pass this thru to core still...

  Integration::CorePolicyFlags corePolicyFlags = Integration::CorePolicyFlags::DEFAULT;
  if(0u != mEnvironmentOptions->GetRenderToFboInterval())
  {
    corePolicyFlags |= Integration::CorePolicyFlags::RENDER_TO_FRAME_BUFFER;
  }

  mCore = Integration::Core::New(*this,
                                 *mPlatformAbstraction,
                                 mGraphicsLibraryHandle->GetGraphicsInterface().GetController(),
                                 corePolicyFlags);

  // Create TextureUploadManager after mCore created
  mTextureUploadManager = Dali::Devel::TextureUploadManager::Get();

  defaultWindow->SetAdaptor(Get());

  Dali::Integration::SceneHolder defaultSceneHolder(defaultWindow);

  mWindowCreatedSignal.Emit(defaultSceneHolder);

  const unsigned int timeInterval = mEnvironmentOptions->GetObjectProfilerInterval();
  if(0u < timeInterval)
  {
    mObjectProfiler = new ObjectProfiler(mCore->GetObjectRegistry(), timeInterval);
  }

  const uint32_t poolTimeInterval = mEnvironmentOptions->GetMemoryPoolInterval();
  if(0u < poolTimeInterval)
  {
    mMemoryPoolTimer = Dali::Timer::New(poolTimeInterval * 1000);
    mMemoryPoolTimer.TickSignal().Connect(mMemoryPoolTimerSlotDelegate, &Adaptor::MemoryPoolTimeout);
    mMemoryPoolTimer.Start();
  }

  mNotificationTrigger = TriggerEventFactory::CreateTriggerEvent(MakeCallback(this, &Adaptor::ProcessCoreEvents));
  DALI_LOG_DEBUG_INFO("mNotificationTrigger Trigger Id(%u)\n", mNotificationTrigger->GetId());

  GenerateDisplayConnector(defaultWindow->GetSurface()->GetSurfaceType());

  mThreadController = new ThreadController(*this, *mEnvironmentOptions, mThreadMode);

  // Should be called after Core creation
  ApplyEventEnvironmentVariables();

  std::string systemCachePath = GetSystemCachePath();
  if(!systemCachePath.empty())
  {
    DALI_LOG_RELEASE_INFO("Check and create dali system cache directory: %s\n", systemCachePath.c_str());
    EnsureDirectoryExists(systemCachePath);

    std::string shaderCachePath = GetProgramBinaryPath();
    EnsureDirectoryExists(shaderCachePath);

    if(!shaderCachePath.empty())
    {
      std::string internalShaderCachePath = GetInternalProgramBinaryCachePath();
      DALI_LOG_RELEASE_INFO("Check and create dali internal shader cache directory: %s\n", internalShaderCachePath.c_str());
      EnsureDirectoryExists(internalShaderCachePath);

      std::string customShaderCachePath = GetCustomProgramBinaryCachePath();
      DALI_LOG_RELEASE_INFO("Check and create dali custom shader cache directory: %s\n", customShaderCachePath.c_str());
      EnsureDirectoryExists(customShaderCachePath);
    }
  }

  mConfigurationManager = Utils::MakeUnique<ConfigurationManager>(systemCachePath, &(mGraphicsLibraryHandle->GetGraphicsInterface()), mThreadController);

  // Initialize Core. Now we can create camera, rendertask, etc, and build scene tree.
  DALI_LOG_RELEASE_INFO("Core::Initialize\n");
  mCore->Initialize();

  DALI_LOG_RELEASE_INFO("Adaptor::Initialize: Initialized\n");
}

Adaptor::~Adaptor()
{
  DALI_LOG_RELEASE_INFO("Adaptor::~Adaptor()\n");

  // Only dump benchmark results if DALI_QUEUE_BENCHMARK environment variable is set
  if(Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_QUEUE_BENCHMARK))
  {
    DALI_QB_DUMP(GetQueueBenchmarkDumpFile());
  }

  // Ensure stop status
  Stop();

  // Handles READY / PAUSED_WHILE_INITIALIZING / partial-start paths.
  RemoveSystemInformation();

  // set to NULL first as we do not want any access to Adaptor as it is being destroyed.
  gThreadLocalAdaptor = NULL;

  for(ObserverContainer::iterator iter = mObservers.begin(), endIter = mObservers.end(); iter != endIter; ++iter)
  {
    (*iter)->OnDestroy();
  }

  // Clear out all the handles to Windows
  mWindows.clear();

  delete mThreadController; // this will shutdown render thread
  delete mObjectProfiler;

  delete mCore;

  delete mDisplayConnection;
  delete mPlatformAbstraction;

  mCallbackManager.reset();

  delete mPerformanceInterface;

  mGraphicsLibraryHandle.reset();

  // dlclose for previous library.
  Dali::Internal::Adaptor::ResetGraphicsLibrary(false);

  // uninstall it on this thread (main actor thread)
  Dali::Integration::Log::UninstallLogFunction();

  // Delete environment options if we own it
  if(mEnvironmentOptionsOwned)
  {
    delete mEnvironmentOptions;
  }
}

void Adaptor::Start()
{
  // It doesn't support restart after stop at this moment to support restarting, need more testing
  if(READY != mState)
  {
    return;
  }

  SetupSystemInformation();
  Locale::EnsureLocale();

  // Set the first application language as the default language of Core; it is stored without notifying actors.
  mCore->SetDefaultLanguage(Dali::Integration::ToDaliStringView(Locale::GetLocale()));

  TextAbstraction::Internal::UpdateShapingLanguage();

  // Start the callback manager
  mCallbackManager->Start();

  // Initialize accessibility bridge after callback manager is started to use Idler callback
  auto appName = GetApplicationPackageName();
  if(auto bridge = Integration::Accessibility::Bridge::GetCurrentBridge())
  {
    bridge->SetApplicationName(appName);
    bridge->Initialize();
  }

  // Creates the platform entity-data backend when the platform supports it.
  // The focus provider is resolved lazily from its process-wide registry.
  mEntityDataHost = CreateEntityDataHost();

  Dali::Internal::Adaptor::SceneHolder* defaultWindow = mWindows.front();

  unsigned int dpiHor, dpiVer;
  dpiHor = dpiVer = 0;

  defaultWindow->GetSurface()->GetDpi(dpiHor, dpiVer);
  Dali::Internal::Adaptor::WindowSystem::SetDpi(dpiHor, dpiVer);

  // Initialize the thread controller
  mThreadController->Initialize();

  // Set max texture size
  if(mEnvironmentOptions->GetMaxTextureSize() > 0)
  {
    Dali::TizenPlatform::ImageLoader::SetMaxTextureSize(mEnvironmentOptions->GetMaxTextureSize());
  }
  else
  {
    unsigned int maxTextureSize = mConfigurationManager->GetMaxTextureSize();
    Dali::TizenPlatform::ImageLoader::SetMaxTextureSize(maxTextureSize);
  }

  // cache advanced blending and shader language version
  mGraphicsLibraryHandle->GetGraphicsInterface().CacheConfigurations(*mConfigurationManager);

  ProcessCoreEvents(); // Ensure any startup messages are processed.

  // Initialize the image loader plugin
  auto enablePluginString = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_ENABLE_IMAGE_LOADER_PLUGIN);
  bool enablePlugin       = enablePluginString ? std::atoi(enablePluginString) : false;
  if(enablePlugin)
  {
    Internal::Adaptor::ImageLoaderPluginProxy::Initialize();
  }

  for(ObserverContainer::iterator iter = mObservers.begin(), endIter = mObservers.end(); iter != endIter; ++iter)
  {
    (*iter)->OnStart();
  }

  if(mAddOnManager)
  {
    mAddOnManager->Start();
  }

  DALI_LOG_RELEASE_INFO("Adaptor::Start: Started\n");
}

void Adaptor::SetupSystemInformation()
{
  auto systemSettings = Dali::Internal::Adaptor::SystemSettings::Get();
  if(!systemSettings)
  {
    DALI_LOG_ERROR("SystemSettings is not available.\n");
    return;
  }

  auto& systemSettingsImpl = Dali::Internal::Adaptor::GetImplementation(systemSettings);

  systemSettingsImpl.Initialize();

  const std::string locale = systemSettingsImpl.GetLocaleLanguage();
  if(!locale.empty())
  {
    SetRootLayoutDirection(locale);
  }
}

void Adaptor::RemoveSystemInformation()
{
  if(!Dali::Internal::Adaptor::SystemSettings::IsAvailable())
  {
    return;
  }

  auto systemSettings = Dali::Internal::Adaptor::SystemSettings::Get();
  if(systemSettings)
  {
    Dali::Internal::Adaptor::GetImplementation(systemSettings).Shutdown();
  }
}

// Dali::Internal::Adaptor::Adaptor::Pause
void Adaptor::Pause()
{
  // Only pause the adaptor if we're actually running.
  if(RUNNING == mState)
  {
    // Inform observers that we are about to be paused.
    for(ObserverContainer::iterator iter = mObservers.begin(), endIter = mObservers.end(); iter != endIter; ++iter)
    {
      (*iter)->OnPause();
    }

    // Extensions
    if(mAddOnManager)
    {
      mAddOnManager->Pause();
    }

    // Pause all windows event handlers when adaptor paused
    for(auto window : mWindows)
    {
      window->Pause();
    }

    mThreadController->Pause();
    mState = PAUSED;

    // Ensure any messages queued during pause callbacks are processed by doing another update.
    RequestUpdateOnce();

    DALI_LOG_RELEASE_INFO("Adaptor::Pause: Paused\n");
  }
  else
  {
    DALI_LOG_RELEASE_INFO("Adaptor::Pause: Not paused [%d]\n", mState);
  }
}

// Dali::Internal::Adaptor::Adaptor::Resume
void Adaptor::Resume()
{
  if(mRenderingStopped)
  {
    DALI_LOG_RELEASE_INFO("Adaptor::Resume: Not resumed. Rendering is stopped [%d]\n", mState);
    return;
  }

  // Only resume the adaptor if we are in the suspended state.
  if(PAUSED == mState)
  {
    mState = RUNNING;

    // Reset the event handlers when adaptor resumed
    for(auto window : mWindows)
    {
      window->Resume();
    }

    // Resume AddOnManager
    if(mAddOnManager)
    {
      mAddOnManager->Resume();
    }

    // Inform observers that we have resumed.
    for(ObserverContainer::iterator iter = mObservers.begin(), endIter = mObservers.end(); iter != endIter; ++iter)
    {
      (*iter)->OnResume();
    }

    // Trigger processing of events queued up while paused
    mCore->ProcessEvents();

    // Do at end to ensure our first update/render after resumption includes the processed messages as well
    mThreadController->Resume();

    DALI_LOG_RELEASE_INFO("Adaptor::Resume: Resumed\n");
  }
  else
  {
    DALI_LOG_RELEASE_INFO("Adaptor::Resume: Not resumed [%d]\n", mState);
  }
}

void Adaptor::Stop()
{
  if(RUNNING == mState ||
     PAUSED == mState ||
     PAUSED_WHILE_HIDDEN == mState)
  {
    // Stop accepting entity-data requests before application and Core teardown.
    mEntityDataHost.reset();

    for(ObserverContainer::iterator iter = mObservers.begin(), endIter = mObservers.end(); iter != endIter; ++iter)
    {
      (*iter)->OnStop();
    }

    if(mAddOnManager)
    {
      mAddOnManager->Stop();
    }

    RemoveSystemInformation();

    mThreadController->Stop();

    // Delete the TTS player
    for(int i = 0; i < Dali::TtsPlayer::MODE_NUM; i++)
    {
      if(mTtsPlayers[i])
      {
        mTtsPlayers[i].Reset();
      }
    }

    // Cancel in-flight remote downloads and wait for the worker threads to leave the download
    // plugin, so that nothing is inside it once process teardown starts releasing the libraries it
    // depends on. Done before the worker threads are joined.
    if(!Dali::FileDownloadPluginProxy::Shutdown())
    {
      DALI_LOG_RELEASE_INFO("File download plugin was not drained. Downloads may still be in flight.\n");
    }

    // Destroy the image loader plugin
    auto enablePluginString = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_ENABLE_IMAGE_LOADER_PLUGIN);
    bool enablePlugin       = enablePluginString ? std::atoi(enablePluginString) : false;
    if(enablePlugin)
    {
      Internal::Adaptor::ImageLoaderPluginProxy::Destroy();
    }

    mNotificationTrigger.reset();

    mCallbackManager->Stop();

    GetCore().SceneDestroyed();

    // Note: Must change the state at end of function.
    mState = STOPPED;

    DALI_LOG_RELEASE_INFO("Adaptor::Stop\n");
  }
}

void Adaptor::FeedTouchPoint(TouchPoint& point, int timeStamp)
{
  Integration::Point convertedPoint(point);
  mWindows.front()->FeedTouchPoint(convertedPoint, timeStamp);
}

void Adaptor::FeedWheelEvent(Dali::WheelEvent& wheelEvent)
{
  Integration::WheelEvent event(wheelEvent);
  mWindows.front()->FeedWheelEvent(event);
}

void Adaptor::FeedKeyEvent(Dali::KeyEvent& keyEvent)
{
  Integration::KeyEvent convertedEvent(keyEvent);
  mWindows.front()->FeedKeyEvent(convertedEvent);
}

void Adaptor::ReplaceSurface(Dali::Integration::SceneHolder window, Dali::Integration::RenderSurfaceInterface& newSurface)
{
  Internal::Adaptor::SceneHolder* windowImpl = &Dali::GetImplementation(window);
  for(auto windowPtr : mWindows)
  {
    if(windowPtr == windowImpl) // the window is not deleted
    {
      mResizedSignal.Emit(mAdaptor);

      windowImpl->SetSurface(&newSurface);

      // Flush the event queue to give the update-render thread chance
      // to start processing messages for new camera setup etc as soon as possible
      ProcessCoreEvents();

      // This method blocks until the render thread has completed the replace.
      mThreadController->ReplaceSurface(&newSurface);
      break;
    }
  }
}

void Adaptor::DeleteSurface(Dali::Integration::RenderSurfaceInterface& surface)
{
  // Flush the event queue to give the update-render thread chance
  // to start processing messages for new camera setup etc as soon as possible
  ProcessCoreEvents();

  // This method blocks until the render thread has finished rendering the current surface.
  mThreadController->DeleteSurface(&surface);
}

Dali::Integration::RenderSurfaceInterface& Adaptor::GetSurface() const
{
  return *mWindows.front()->GetSurface();
}

void Adaptor::ReleaseSurfaceLock()
{
  mWindows.front()->GetSurface()->ReleaseLock();
}

Dali::TtsPlayer Adaptor::GetTtsPlayer(Dali::TtsPlayer::Mode mode)
{
  if(!mTtsPlayers[mode])
  {
    // Create the TTS player when it needed, because it can reduce launching time.
    mTtsPlayers[mode] = TtsPlayer::New(mode);
  }

  return mTtsPlayers[mode];
}

bool Adaptor::AddIdle(CallbackBase* callback, bool hasReturnValue)
{
  bool idleAdded(false);

  // We want to run the processes even when paused
  if(STOPPED != mState)
  {
    idleAdded = mCallbackManager->AddIdleCallback(callback, hasReturnValue);
  }

  if(!idleAdded)
  {
    // Delete callback
    delete callback;
  }

  return idleAdded;
}

void Adaptor::RemoveIdle(CallbackBase* callback)
{
  mCallbackManager->RemoveIdleCallback(callback);
}

void Adaptor::ProcessIdle()
{
  bool idleProcessed           = mCallbackManager->ProcessIdle();
  mNotificationOnIdleInstalled = mNotificationOnIdleInstalled && !idleProcessed;
}

void Adaptor::SetPreRenderCallback(CallbackBase* callback)
{
  mThreadController->SetPreRenderCallback(callback);
}

bool Adaptor::AddWindow(Dali::Integration::SceneHolder childWindow)
{
  Internal::Adaptor::SceneHolder& windowImpl = Dali::GetImplementation(childWindow);

  // The window may show itself while the adaptor is being set. OnWindowShown() needs to know that
  // such a window is shown on creation.
  mAddingWindow = true;
  windowImpl.SetAdaptor(Get());
  mAddingWindow = false;

  // ChildWindow is set to the layout direction of the default window.
  windowImpl.GetRootLayer().SetProperty(Dali::Actor::Property::LAYOUT_DIRECTION, mRootLayoutDirection);

  // Add the new Window to the container - the order is not important
  {
    Dali::Mutex::ScopedLock lock(mMutex);
    mWindows.push_back(&windowImpl);
  }

  Dali::Integration::RenderSurfaceInterface* surface = windowImpl.GetSurface();

  mThreadController->AddSurface(surface);

  mWindowCreatedSignal.Emit(childWindow);

  return true;
}

bool Adaptor::IsDefaultWindow(const Dali::Internal::Adaptor::SceneHolder& sceneHolder) const
{
  return !mWindows.empty() && mWindows.front() == &sceneHolder;
}

bool Adaptor::RemoveWindow(Dali::Integration::SceneHolder* childWindow)
{
  Internal::Adaptor::SceneHolder& windowImpl = Dali::GetImplementation(*childWindow);
  for(WindowContainer::iterator iter = mWindows.begin(); iter != mWindows.end(); ++iter)
  {
    if(*iter == &windowImpl)
    {
      Dali::Mutex::ScopedLock lock(mMutex);
      mWindows.erase(iter);
      return true;
    }
  }

  return false;
}

bool Adaptor::RemoveWindow(std::string childWindowName)
{
  for(WindowContainer::iterator iter = mWindows.begin(); iter != mWindows.end(); ++iter)
  {
    if((*iter)->GetName() == childWindowName)
    {
      Dali::Mutex::ScopedLock lock(mMutex);
      mWindows.erase(iter);
      return true;
    }
  }

  return false;
}

bool Adaptor::RemoveWindow(Internal::Adaptor::SceneHolder* childWindow)
{
  for(WindowContainer::iterator iter = mWindows.begin(); iter != mWindows.end(); ++iter)
  {
    if((*iter)->GetId() == childWindow->GetId())
    {
      Dali::Mutex::ScopedLock lock(mMutex);
      mWindows.erase(iter);
      return true;
    }
  }

  return false;
}

Dali::Adaptor& Adaptor::Get()
{
  DALI_ASSERT_ALWAYS((gThreadLocalAdaptor != NULL) && "Adaptor not instantiated");
  return gThreadLocalAdaptor->mAdaptor;
}

bool Adaptor::IsAvailable()
{
  return gThreadLocalAdaptor != NULL && (gThreadLocalAdaptor->mState != Adaptor::State::STOPPED);
}

bool Adaptor::IsEventThread()
{
  return gIsEventThread;
}

void Adaptor::SceneCreated()
{
  mCore->SceneCreated();
}

Dali::Integration::Core& Adaptor::GetCore()
{
  return *mCore;
}

void Adaptor::SetRenderRefreshRate(unsigned int numberOfVSyncsPerRender)
{
  mThreadController->SetRenderRefreshRate(numberOfVSyncsPerRender);
}

void Adaptor::SetMaximumRenderFrameRate(float maximumRenderFrameRate)
{
  mThreadController->SetMaximumRenderFrameRate(maximumRenderFrameRate);
}

Dali::DisplayConnection& Adaptor::GetDisplayConnectionInterface()
{
  DALI_ASSERT_DEBUG(mDisplayConnection && "Display connection not created");
  return *mDisplayConnection;
}

Dali::Graphics::GraphicsInterface& Adaptor::GetGraphicsInterface()
{
  DALI_ASSERT_DEBUG(mGraphicsLibraryHandle && "Graphics interface not created");
  return mGraphicsLibraryHandle->GetGraphicsInterface();
}

bool Adaptor::IsResourceContextSupported()
{
  if(mState == STOPPED || !mThreadController)
  {
    return false;
  }
  // Initialize() starts the render thread before the application's InitSignal.
  // This existing wait returns immediately when no render thread was started.
  mThreadController->WaitForGraphicsInitialization();
  auto& graphics = GetGraphicsInterface();
  return graphics.IsInitialized() && graphics.IsResourceContextSupported();
}

Dali::Integration::PlatformAbstraction& Adaptor::GetPlatformAbstractionInterface()
{
  return *mPlatformAbstraction;
}

TriggerEventInterface& Adaptor::GetProcessCoreEventsTrigger()
{
  return *mNotificationTrigger;
}

SocketFactoryInterface& Adaptor::GetSocketFactoryInterface()
{
  return mSocketFactory;
}

Dali::Integration::RenderSurfaceInterface* Adaptor::GetRenderSurfaceInterface()
{
  if(!mWindows.empty())
  {
    return mWindows.front()->GetSurface();
  }

  return nullptr;
}

TraceInterface& Adaptor::GetKernelTraceInterface()
{
  return mKernelTracer;
}

TraceInterface& Adaptor::GetSystemTraceInterface()
{
  return mSystemTracer;
}

PerformanceInterface* Adaptor::GetPerformanceInterface()
{
  return mPerformanceInterface;
}

Integration::PlatformAbstraction& Adaptor::GetPlatformAbstraction() const
{
  DALI_ASSERT_DEBUG(mPlatformAbstraction && "PlatformAbstraction not created");
  return *mPlatformAbstraction;
}

void Adaptor::GetWindowContainerInterface(WindowContainer& windows)
{
  Dali::Mutex::ScopedLock lock(mMutex);
  windows = mWindows;
}

Devel::TextureUploadManager& Adaptor::GetTextureUploadManager()
{
  return mTextureUploadManager;
}

void Adaptor::DestroyTtsPlayer(Dali::TtsPlayer::Mode mode)
{
  if(mTtsPlayers[mode])
  {
    mTtsPlayers[mode].Reset();
  }
}

Any Adaptor::GetNativeWindowHandle()
{
  return mWindows.front()->GetNativeHandle();
}

Any Adaptor::GetNativeWindowHandle(Dali::Actor actor)
{
  Any nativeWindowHandle;

  Dali::Integration::Scene scene = Dali::Integration::Scene::Get(actor);

  for(auto sceneHolder : mWindows)
  {
    if(scene == sceneHolder->GetScene())
    {
      nativeWindowHandle = sceneHolder->GetNativeHandle();
      break;
    }
  }

  return nativeWindowHandle;
}

Any Adaptor::GetGraphicsDisplay()
{
  Any display;

  if(mGraphicsLibraryHandle)
  {
    display = mGraphicsLibraryHandle->GetGraphicsInterface().GetDisplay();
  }
  return display;
}

void Adaptor::GenerateDisplayConnector(Dali::Integration::RenderSurfaceInterface::Type type)
{
  if(DALI_UNLIKELY(mDisplayConnection))
  {
    delete mDisplayConnection;
  }
  mDisplayConnection = Dali::DisplayConnection::New(type);
}

void Adaptor::UpdateEnvironmentOptions(const EnvironmentOptions& newEnvironmentOptions)
{
  switch(mState)
  {
    case READY:
    case PAUSED_WHILE_INITIALIZING:
    {
      DALI_ASSERT_ALWAYS(mEnvironmentOptions->GetThreadingMode() == newEnvironmentOptions.GetThreadingMode() && "ThreadingMode changeness not supported now!");

      // Try to set by environment variables first.
      if(!Graphics::Internal::IsGraphicsBackendSet())
      {
        Graphics::SetGraphicsBackend(newEnvironmentOptions.GetGraphicsBackend());
      }

      // Forcibly recreate graphics if preferenced backend not matched as final backend.
      const bool recreateGraphicsRequired = Graphics::Internal::IsGraphicsResetRequired();

      const bool updateCoreRequired = (recreateGraphicsRequired ||
                                       mEnvironmentOptions->GetRenderToFboInterval() != newEnvironmentOptions.GetRenderToFboInterval() ||
                                       mEnvironmentOptions->PartialUpdateRequired() != newEnvironmentOptions.PartialUpdateRequired() ||
                                       mEnvironmentOptions->DepthBufferRequired() != newEnvironmentOptions.DepthBufferRequired() ||
                                       mEnvironmentOptions->StencilBufferRequired() != newEnvironmentOptions.StencilBufferRequired() ||
                                       mEnvironmentOptions->GetMultiSamplingLevel() != newEnvironmentOptions.GetMultiSamplingLevel());

      const bool updateGraphicsRequired = !recreateGraphicsRequired &&
                                          (mEnvironmentOptions->GetGraphicsContextPriority() != newEnvironmentOptions.GetGraphicsContextPriority() ||
                                           updateCoreRequired);

      const bool updateThreadController = (mEnvironmentOptions->GetRenderRefreshRate() != newEnvironmentOptions.GetRenderRefreshRate() ||
                                           !Dali::Equals(mEnvironmentOptions->GetMaximumRenderFrameRate(), newEnvironmentOptions.GetMaximumRenderFrameRate()) ||
                                           mEnvironmentOptions->GetUpdateStatusLoggingFrequency() != newEnvironmentOptions.GetUpdateStatusLoggingFrequency() ||
                                           mEnvironmentOptions->GetFrameRateLoggingFrequency() != newEnvironmentOptions.GetFrameRateLoggingFrequency());

      const bool recreatePerformanceInterface = (mEnvironmentOptions->PerformanceServerRequired() != newEnvironmentOptions.PerformanceServerRequired() ||
                                                 mEnvironmentOptions->GetNetworkControlMode() != newEnvironmentOptions.GetNetworkControlMode() ||
                                                 mEnvironmentOptions->GetPerformanceStatsLoggingOptions() != newEnvironmentOptions.GetPerformanceStatsLoggingOptions() ||
                                                 mEnvironmentOptions->GetPerformanceTimeStampOutput() != newEnvironmentOptions.GetPerformanceTimeStampOutput() ||
                                                 mEnvironmentOptions->GetPerformanceStatsLoggingFrequency() != newEnvironmentOptions.GetPerformanceStatsLoggingFrequency());

      const bool recreateObjectProfiler  = (mEnvironmentOptions->GetObjectProfilerInterval() != newEnvironmentOptions.GetObjectProfilerInterval());
      const bool recreateMemoryPoolTimer = (mEnvironmentOptions->GetMemoryPoolInterval() != newEnvironmentOptions.GetMemoryPoolInterval());

      DALI_LOG_DEBUG_INFO("UpdateEnvironmentOptions during initialize. %d, %d%d, %d, %d%d%d\n", updateCoreRequired, recreateGraphicsRequired, updateGraphicsRequired, updateThreadController, recreatePerformanceInterface, recreateObjectProfiler, recreateMemoryPoolTimer);

      // Note that we should "copy" the value of each environment here.
      mEnvironmentOptions->CopyEnvironmentOptions(newEnvironmentOptions);

      // Should be called after Core creation
      ApplyEventEnvironmentVariables();

      if(DALI_UNLIKELY(recreateGraphicsRequired))
      {
        DALI_LOG_RELEASE_INFO("Re-create Graphics here!\n");

        DALI_ASSERT_ALWAYS(mGraphicsLibraryHandle && (mGraphicsLibraryHandle.use_count() == 2) && "Someone try to hold graphics library! Only static and adaptor could hold this item!");

        mGraphicsLibraryHandle.reset();

        // dlclose for previous library and re-load if dynamic graphics backed case.
        Dali::Internal::Adaptor::ResetGraphicsLibrary(true);

        // Fix the graphics backend as current graphics now.
        Graphics::Internal::GraphicsResetCompleted();

        AdaptorBuilder& adaptorBuilder  = AdaptorBuilder::Get(*mEnvironmentOptions);
        auto&           graphicsFactory = adaptorBuilder.GetGraphicsFactory();

        // Keep reference of graphics library handle. (Note that we must hold the reference out of graphics library cpp files)
        mGraphicsLibraryHandle = Dali::Internal::Adaptor::GetGraphicsLibraryHandle();
        DALI_ASSERT_ALWAYS(mGraphicsLibraryHandle && "Graphics library not initialized yet!\n");
        mGraphicsLibraryHandle->SetGraphicsInterface(std::unique_ptr<Graphics::GraphicsInterface>(&graphicsFactory.Create()));

        AdaptorBuilder::Finalize();

        if(DALI_LIKELY(mConfigurationManager))
        {
          mConfigurationManager->ChangeGraphics(&(mGraphicsLibraryHandle->GetGraphicsInterface()));
        }
      }

      // Update graphics relative variables.
      const bool depthBufferRequired   = mEnvironmentOptions->DepthBufferRequired();
      const bool stencilBufferRequired = mEnvironmentOptions->StencilBufferRequired();
      const bool partialUpdateRequired = mEnvironmentOptions->PartialUpdateRequired();
      const int  multiSamplingLevel    = mEnvironmentOptions->GetMultiSamplingLevel();

      // A single sample is not anti-aliasing, so anything below two counts as off.
      const uint8_t msaaLevel = (multiSamplingLevel > 1 && multiSamplingLevel < 256) ? static_cast<uint8_t>(multiSamplingLevel) : 0u;

      // Update graphics relative variables.
      if(DALI_UNLIKELY(updateGraphicsRequired))
      {
        mGraphicsLibraryHandle->GetGraphicsInterface().UpdateGraphicsRequired(
          depthBufferRequired ? Integration::DepthBufferAvailable::TRUE : Integration::DepthBufferAvailable::FALSE,
          stencilBufferRequired ? Integration::StencilBufferAvailable::TRUE : Integration::StencilBufferAvailable::FALSE,
          partialUpdateRequired ? Integration::PartialUpdateAvailable::TRUE : Integration::PartialUpdateAvailable::FALSE,
          multiSamplingLevel,
          mEnvironmentOptions->GetGraphicsContextPriority());
      }

      if(DALI_UNLIKELY(updateCoreRequired))
      {
        // Update core relative variables. The environment options are the default for every
        // window, so re-apply them to all of them, not just the main one.
        for(auto window : mWindows)
        {
          window->SetDepthBufferEnabled(depthBufferRequired);
          window->SetStencilBufferEnabled(stencilBufferRequired);
          window->SetPartialUpdateEnabled(partialUpdateRequired);
          window->SetMultiSampledAntiAliasingLevel(msaaLevel);
        }
        if(DALI_UNLIKELY(recreateGraphicsRequired))
        {
          mCore->ChangeGraphicsController(mGraphicsLibraryHandle->GetGraphicsInterface().GetController());
        }
      }

      if(DALI_UNLIKELY(updateThreadController))
      {
        mThreadController->UpdateEnvironmentOptions();
      }

      // TODO : Need to consider DALI_ENV_PRINT_LOG_LEVEL changed case. For now, we cannot change it at application side.
      // TODO : Need to consider DALI_ENV_TRACE_ENABLE_PRINT_LOG changed case. For now, we cannot change it at application side.

      if(DALI_UNLIKELY(recreatePerformanceInterface))
      {
        delete mPerformanceInterface;
        mPerformanceInterface = nullptr;
        if(mEnvironmentOptions->PerformanceServerRequired())
        {
          mPerformanceInterface = PerformanceInterfaceFactory::CreateInterface(*this, *mEnvironmentOptions);
        }

        mEnvironmentOptions->CreateTraceManager(mPerformanceInterface);
        mEnvironmentOptions->InstallTraceFunction(); // install tracing for main thread
      }
      if(DALI_UNLIKELY(recreateObjectProfiler))
      {
        delete mObjectProfiler;
        mObjectProfiler                 = nullptr;
        const unsigned int timeInterval = mEnvironmentOptions->GetObjectProfilerInterval();
        if(0u < timeInterval)
        {
          mObjectProfiler = new ObjectProfiler(mCore->GetObjectRegistry(), timeInterval);
        }
      }
      if(DALI_UNLIKELY(recreateMemoryPoolTimer))
      {
        mMemoryPoolTimer.Stop();
        mMemoryPoolTimer.Reset();

        const uint32_t poolTimeInterval = mEnvironmentOptions->GetMemoryPoolInterval();
        if(0u < poolTimeInterval)
        {
          mMemoryPoolTimer = Dali::Timer::New(poolTimeInterval * 1000);
          mMemoryPoolTimer.TickSignal().Connect(mMemoryPoolTimerSlotDelegate, &Adaptor::MemoryPoolTimeout);
          mMemoryPoolTimer.Start();
        }
      }
      break;
    }
    default:
    {
      DALI_LOG_ERROR("Update environment allow only for initialize timing! Ignore UpdateEnvironmentOptions()\n");
      break;
    }
  }
}

void Adaptor::PreInitializeAdaptorCompleted()
{
  DALI_LOG_DEBUG_INFO("PreInitializeAdaptorCompleted\n");
  mCore->PreInitializeCompleted();
}

void Adaptor::AddObserver(LifeCycleObserver& observer)
{
  ObserverContainer::iterator match(find(mObservers.begin(), mObservers.end(), &observer));

  if(match == mObservers.end())
  {
    mObservers.push_back(&observer);
  }
}

void Adaptor::RemoveObserver(LifeCycleObserver& observer)
{
  ObserverContainer::iterator match(find(mObservers.begin(), mObservers.end(), &observer));

  if(match != mObservers.end())
  {
    mObservers.erase(match);
  }
}

void Adaptor::QueueCoreEvent(const Dali::Integration::Event& event)
{
  if(mCore)
  {
    mCore->QueueEvent(event);
  }
}

void Adaptor::FlushUpdateMessages()
{
  if(mCore)
  {
    mCore->ForceRelayout();
  }
}

void Adaptor::SetRenderingBehavior(Integration::RenderingBehavior renderingBehavior)
{
  if(mCore)
  {
    mCore->SetRenderingBehavior(renderingBehavior);
  }
}

Integration::RenderingBehavior Adaptor::GetRenderingBehavior() const
{
  if(mCore)
  {
    return mCore->GetRenderingBehavior();
  }
  return Integration::RenderingBehavior::IF_REQUIRED;
}

void Adaptor::ProcessCoreEvents()
{
  if(mCore)
  {
    DALI_TRACE_SCOPE(gTraceFilter, "DALI_PROCESS_CORE_EVENTS");

    if(mPerformanceInterface)
    {
      mPerformanceInterface->AddMarker(PerformanceInterface::PROCESS_EVENTS_START);
    }

    mCore->ProcessEvents();

    if(mPerformanceInterface)
    {
      mPerformanceInterface->AddMarker(PerformanceInterface::PROCESS_EVENTS_END);
    }
  }
}

void Adaptor::RequestUpdate()
{
  switch(mState)
  {
    case RUNNING:
    {
      mThreadController->RequestUpdate();
      break;
    }
    case PAUSED:
    case PAUSED_WHILE_HIDDEN:
    {
      // Update (and resource upload) without rendering
      mThreadController->RequestUpdateOnce(UpdateMode::SKIP_RENDER);
      break;
    }
    default:
    {
      // Do nothing
      break;
    }
  }
}

void Adaptor::RequestProcessEventsOnIdle()
{
  DALI_ASSERT_ALWAYS(gThreadLocalAdaptor && "RequestProcessEventsOnIdle Must be called at main thread!");

  // We want to run the processes even when paused
  if(STOPPED != mState)
  {
    if(!mNotificationOnIdleInstalled)
    {
      // If we haven't installed the idle notification, install it idle enterer.
      mNotificationOnIdleInstalled = AddIdleEnterer(MakeCallback(this, &Adaptor::ProcessCoreEventsFromIdle));
    }
    else
    {
      // Request comes during ProcessCoreEventsFromIdle running.
      // Mark as we need to call ProcessEvents in next idle events.
      mRequiredIdleRepeat = true;
    }
  }
}

void Adaptor::RequestProcessEventsAndUpdate()
{
  if(mCore)
  {
    // Send a message to the update thread to ensure an update and render cycle occurs.
    mCore->KeepRendering(0.0f);
  }
  RequestProcessEventsOnIdle();
}

void Adaptor::OnWindowShown()
{
  if(mRenderingStopped)
  {
    DALI_LOG_RELEASE_INFO("Adaptor::OnWindowShown: Rendering is stopped [%d]\n", mState);
    return;
  }

  if(PAUSED_WHILE_HIDDEN == mState)
  {
    bool resumeOnIdle = false;

    if(mAddingWindow)
    {
      // The window has shown itself while being created, in the middle of the application callback
      // that creates it. Resuming here would process the events queued so far and render a frame
      // before the rest of that callback is applied, such as the content still being added to the
      // window, or a Hide() that follows. Resume from an idle enterer instead, which runs after the
      // callback has finished.
      if(!mResumeOnIdleInstalled)
      {
        mResumeOnIdleInstalled = AddIdleEnterer(MakeCallback(this, &Adaptor::ResumeOnIdle));

        // If this is called from another idle callback, the main loop has already passed the point
        // where it calls the idle enterers, and would sleep until another event arrives. Trigger an
        // event, so that it comes round again right away and the adaptor is resumed.
        if(mResumeOnIdleInstalled && DALI_LIKELY(mNotificationTrigger))
        {
          mNotificationTrigger->Trigger();
        }
      }

      resumeOnIdle = mResumeOnIdleInstalled;

      if(!resumeOnIdle)
      {
        DALI_LOG_ERROR("Adaptor::OnWindowShown: Failed to add the idle enterer. Resume now.\n");
      }
    }

    if(resumeOnIdle)
    {
      DALI_LOG_RELEASE_INFO("Adaptor::OnWindowShown: Window shown on creation. Resume on idle.\n");
    }
    else
    {
      // Adaptor can now be resumed
      mState = PAUSED;

      Resume();

      // Force a render task
      RequestUpdateOnce();
    }
  }
  else if(RUNNING == mState)
  {
    // Force a render task
    RequestUpdateOnce();

    DALI_LOG_RELEASE_INFO("Adaptor::OnWindowShown: Update requested.\n");
  }
  else if(PAUSED_WHILE_INITIALIZING == mState)
  {
    // Change the state to READY again. It will be changed to RUNNING after the adaptor is started.
    mState = READY;
  }
  else
  {
    DALI_LOG_RELEASE_INFO("Adaptor::OnWindowShown: Adaptor is not paused state.[%d]\n", mState);
  }
}

void Adaptor::OnWindowHidden()
{
  if(RUNNING == mState || READY == mState)
  {
    bool allWindowsHidden = true;

    for(auto window : mWindows)
    {
      if(window->IsVisible())
      {
        allWindowsHidden = false;
        break;
      }
    }

    // Only pause the adaptor when all the windows are hidden
    if(allWindowsHidden)
    {
      if(mState == RUNNING)
      {
        Pause();

        // Adaptor cannot be resumed until any window is shown
        mState = PAUSED_WHILE_HIDDEN;
      }
      else // mState is READY
      {
        // Pause the adaptor after the state gets RUNNING
        mState = PAUSED_WHILE_INITIALIZING;
      }
    }
    else
    {
      DALI_LOG_RELEASE_INFO("Adaptor::OnWindowHidden: Some windows are shown. Don't pause adaptor.\n");
    }
  }
  else
  {
    DALI_LOG_RELEASE_INFO("Adaptor::OnWindowHidden: Adaptor is not running state.[%d]\n", mState);
  }
}

// Dali::Internal::Adaptor::Adaptor::OnDamaged
void Adaptor::OnDamaged(const DamageArea& area)
{
  // This is needed for the case where Dali window is partially obscured
  RequestUpdate();
}

void Adaptor::SurfaceResizePrepare(Dali::Integration::RenderSurfaceInterface* surface, SurfaceSize surfaceSize)
{
  mResizedSignal.Emit(mAdaptor);
  // @todo inform graphics device...
}

void Adaptor::SurfaceResizeComplete(Dali::Integration::RenderSurfaceInterface* surface, SurfaceSize surfaceSize)
{
  // Nofify surface resizing before flushing event queue
  mThreadController->ResizeSurface();

  // Flush the event queue to give the update-render thread chance
  // to start processing messages for new camera setup etc as soon as possible
  ProcessCoreEvents();
}

void Adaptor::IncreaseSurfaceResizeCounter()
{
  // Nofify surface resizing before flushing event queue
  if(mThreadController)
  {
    mThreadController->ResizeSurface();
  }
}

void Adaptor::NotifySceneCreated()
{
  GetCore().SceneCreated();

  // Show the default window now that the scene exists, unless its visibility has already been
  // decided: a window the application hid during OnCreate stays hidden, and a window that was
  // already shown before this point is not shown again. Window::Show() is not idempotent. Every
  // call shows the native window again, which sends the window's policy state to the window
  // manager again and can undo what the window manager applied in the meantime (e.g. the focus
  // skip it sets on a taskbar).
  // The window is not shown either once the rendering is stopped, since nothing is rendered to it.
  if(!mRenderingStopped && !mWindows.empty())
  {
    // mWindows holds scene holders that are not windows, so downcast first.
    auto* defaultWindow = dynamic_cast<Dali::Internal::Adaptor::Window*>(mWindows.front());
    if(defaultWindow)
    {
      const auto visibility = defaultWindow->GetVisibility();
      if(visibility == Dali::Internal::Adaptor::SceneHolder::Visibility::UNDECIDED)
      {
        DALI_LOG_RELEASE_INFO("Adaptor::NotifySceneCreated: Show the default window (%p)\n", defaultWindow);
        defaultWindow->Show();
      }
      else
      {
        DALI_LOG_RELEASE_INFO("Adaptor::NotifySceneCreated: The default window (%p) is already %s\n", defaultWindow, (visibility == Dali::Internal::Adaptor::SceneHolder::Visibility::VISIBLE) ? "shown" : "hidden");
      }
    }
  }

  // Flush the event queue to give the update-render thread chance
  // to start processing messages for new camera setup etc as soon as possible
  ProcessCoreEvents();

  // Start thread controller after the scene has been created
  mThreadController->Start();

  if(mState != PAUSED_WHILE_INITIALIZING)
  {
    mState = RUNNING;

    DALI_LOG_RELEASE_INFO("Adaptor::NotifySceneCreated: Adaptor is running\n");
  }
  else
  {
    mState = RUNNING;

    Pause();

    mState = PAUSED_WHILE_HIDDEN;

    DALI_LOG_RELEASE_INFO("Adaptor::NotifySceneCreated: Adaptor is paused\n");
  }
}

void Adaptor::StopRendering()
{
  if(!mRenderingStopped)
  {
    mRenderingStopped = true;

    mThreadController->StopRendering();

    DALI_LOG_RELEASE_INFO("Adaptor::StopRendering [%d]\n", mState);
  }
}

void Adaptor::NotifyLanguageChanged(const std::string& language)
{
  DALI_LOG_RELEASE_INFO("Adaptor::NotifyLanguageChanged: %s\n", language.c_str());
  UpdateLocale(language);
  mLanguageChangedSignal.Emit(mAdaptor);
}

void Adaptor::RenderOnce()
{
  if(mThreadController)
  {
    UpdateMode updateMode;
    if(mThreadMode == ThreadMode::NORMAL)
    {
      updateMode = UpdateMode::NORMAL;
    }
    else
    {
      updateMode = UpdateMode::FORCE_RENDER;

      ProcessCoreEvents();
    }

    // Force rendering
    for(auto&& iter : mWindows)
    {
      iter->GetSurface()->SetFullSwapNextFrame();
      iter->RequestFullUpdate();
    }

    mThreadController->RequestUpdateOnce(updateMode);
  }
}

const LogFactoryInterface& Adaptor::GetLogFactory()
{
  return *mEnvironmentOptions;
}

const TraceFactoryInterface& Adaptor::GetTraceFactory()
{
  return *mEnvironmentOptions;
}

void Adaptor::RegisterProcessor(Integration::Processor& processor, bool postProcessor)
{
  GetCore().RegisterProcessor(processor, postProcessor);
}

void Adaptor::UnregisterProcessor(Integration::Processor& processor, bool postProcessor)
{
  GetCore().UnregisterProcessor(processor, postProcessor);
}

void Adaptor::RegisterProcessorOnce(Integration::Processor& processor, bool postProcessor)
{
  GetCore().RegisterProcessorOnce(processor, postProcessor);
}

void Adaptor::UnregisterProcessorOnce(Integration::Processor& processor, bool postProcessor)
{
  GetCore().UnregisterProcessorOnce(processor, postProcessor);
}

bool Adaptor::IsMultipleWindowSupported() const
{
  return mConfigurationManager->IsMultipleWindowSupported();
}

int32_t Adaptor::GetRenderThreadId() const
{
  if(mThreadController)
  {
    return mThreadController->GetThreadId();
  }
  return 0;
}

int32_t Adaptor::GetUiThreadId() const
{
  return Dali::Internal::Adaptor::ThreadSettings::GetUiThreadId();
}

int32_t Adaptor::GetMainThreadId() const
{
  return Dali::Internal::Adaptor::ThreadSettings::GetMainThreadId();
}

void Adaptor::RequestUpdateOnce()
{
  if(mThreadController)
  {
    mThreadController->RequestUpdateOnce(UpdateMode::NORMAL);
  }
}

bool Adaptor::ResumeOnIdle()
{
  mResumeOnIdleInstalled = false;

  // The adaptor may have been resumed already, stopped, or told to stop rendering, since the idle
  // enterer was added.
  if(PAUSED_WHILE_HIDDEN != mState || mRenderingStopped)
  {
    DALI_LOG_RELEASE_INFO("Adaptor::ResumeOnIdle: Not resumed [%d, %d]\n", mState, mRenderingStopped);
    return false;
  }

  // The window may have been hidden again in the meantime.
  bool anyWindowVisible = false;

  for(auto window : mWindows)
  {
    if(window->IsVisible())
    {
      anyWindowVisible = true;
      break;
    }
  }

  if(!anyWindowVisible)
  {
    DALI_LOG_RELEASE_INFO("Adaptor::ResumeOnIdle: All windows are hidden. Keep paused.\n");
    return false;
  }

  // Adaptor can now be resumed
  mState = PAUSED;

  Resume();

  // Force a render task
  RequestUpdateOnce();

  return false;
}

bool Adaptor::ProcessCoreEventsFromIdle()
{
  // Reset repeat idler flag.
  mRequiredIdleRepeat = false;
  ProcessCoreEvents();

  // If someone request ProcessCoreEvents during above ProcessCoreEvents call, we need to call ProcessCoreEvent one more times.
  mNotificationOnIdleInstalled = false;
  if(mRequiredIdleRepeat && DALI_LIKELY(mNotificationTrigger))
  {
    DALI_LOG_DEBUG_INFO("Required ProcessCoreEvents one more times\n");
    mNotificationTrigger->Trigger();
  }

  return false;
}

Dali::Internal::Adaptor::SceneHolder* Adaptor::GetWindow(Dali::Actor& actor)
{
  Dali::Integration::Scene scene = Dali::Integration::Scene::Get(actor);

  for(auto window : mWindows)
  {
    if(scene == window->GetScene())
    {
      return window;
    }
  }

  return nullptr;
}

Dali::WindowContainer Adaptor::GetWindows() const
{
  Dali::WindowContainer windows;

  for(auto iter = mWindows.begin(); iter != mWindows.end(); ++iter)
  {
    // Downcast to Dali::Window
    Dali::Window window(dynamic_cast<Dali::Internal::Adaptor::Window*>(*iter));
    if(window)
    {
      windows.push_back(window);
    }
  }

  return windows;
}

Dali::SceneHolderList Adaptor::GetSceneHolders() const
{
  Dali::SceneHolderList sceneHolderList;

  for(auto iter = mWindows.begin(); iter != mWindows.end(); ++iter)
  {
    sceneHolderList.push_back(Dali::Integration::SceneHolder(*iter));
  }

  return sceneHolderList;
}

Dali::ObjectRegistry Adaptor::GetObjectRegistry() const
{
  Dali::ObjectRegistry registry;
  if(mCore)
  {
    registry = mCore->GetObjectRegistry();
  }
  return registry;
}

void Adaptor::SetApplicationLocale(const std::string& locale)
{
  DALI_LOG_RELEASE_INFO("SetApplicationLocale:%s\n", locale.c_str());
  if(locale.empty())
  {
    DALI_LOG_ERROR("Locale is empty\n");
    return;
  }
  UpdateLocale(locale);
}

void Adaptor::UpdateLocale(const std::string& locale)
{
  Locale::SetLocale(locale);
  TextAbstraction::Internal::UpdateShapingLanguage();
  TextAbstraction::FontClient fontClient = TextAbstraction::FontClient::Get();
  fontClient.ClearCacheOnLocaleChanged();
  fontClient.InitDefaultFontDescription();

  SetRootLayoutDirection(locale);
  LocaleChangedSignal().Emit(locale);

  // After the bindings have been refreshed by LocaleChangedSignal, so that the text set by
  // the LanguageChangedSignal callbacks of actors is the final text.
  mCore->SetDefaultLanguage(Dali::Integration::ToDaliStringView(Locale::GetLocale()));
}

Adaptor::Adaptor(Dali::Integration::SceneHolder window, Dali::Adaptor& adaptor, Dali::Integration::RenderSurfaceInterface* surface, EnvironmentOptions* environmentOptions, ThreadMode threadMode)
: mResizedSignal(),
  mLanguageChangedSignal(),
  mWindowCreatedSignal(),
  mAdaptor(adaptor),
  mState(READY),
  mCore(nullptr),
  mThreadController(nullptr),
  mGraphicsLibraryHandle(nullptr),
  mDisplayConnection(nullptr),
  mWindows(),
  mConfigurationManager(nullptr),
  mPlatformAbstraction(nullptr),
  mCallbackManager(nullptr),
  mNotificationOnIdleInstalled(false),
  mRequiredIdleRepeat(false),
  mRenderingStopped(false),
  mResumeOnIdleInstalled(false),
  mAddingWindow(false),
  mNotificationTrigger(nullptr),
  mDaliFeedbackPlugin(),
  mFeedbackController(nullptr),
  mTtsPlayers(),
  mObservers(),
  mEnvironmentOptions(environmentOptions ? environmentOptions : new EnvironmentOptions /* Create the options if not provided */),
  mPerformanceInterface(nullptr),
  mKernelTracer(),
  mSystemTracer(),
  mTextureUploadManager(),
  mObjectProfiler(nullptr),
  mMemoryPoolTimerSlotDelegate(this),
  mSocketFactory(),
  mMutex(),
  mThreadMode(threadMode),
  mEnvironmentOptionsOwned(environmentOptions ? false : true /* If not provided then we own the object */),
  mRootLayoutDirection(Dali::LayoutDirection::LEFT_TO_RIGHT)
{
  DALI_ASSERT_ALWAYS(!IsAvailable() && "Cannot create more than one Adaptor per thread");
  mWindows.insert(mWindows.begin(), &Dali::GetImplementation(window));

  gThreadLocalAdaptor = this;
  gIsEventThread      = true;
}

void Adaptor::SetRootLayoutDirection(std::string locale)
{
  mRootLayoutDirection = static_cast<LayoutDirection::Type>(Internal::Adaptor::Locale::GetDirection(std::string(locale)));
  for(auto& window : mWindows)
  {
    Dali::Actor root = window->GetRootLayer();
    root.SetProperty(Dali::Actor::Property::LAYOUT_DIRECTION, mRootLayoutDirection);
  }
}

bool Adaptor::AddIdleEnterer(CallbackBase* callback)
{
  bool idleAdded(false);

  // We want to run the processes even when paused
  if(STOPPED != mState)
  {
    idleAdded = mCallbackManager->AddIdleEntererCallback(callback);
  }

  if(!idleAdded)
  {
    // Delete callback
    delete callback;
  }

  return idleAdded;
}

void Adaptor::RemoveIdleEnterer(CallbackBase* callback)
{
  mCallbackManager->RemoveIdleEntererCallback(callback);
}

bool Adaptor::MemoryPoolTimeout()
{
  mCore->LogMemoryPools();
  return true; // Keep logging forever
}

void Adaptor::ApplyEventEnvironmentVariables()
{
  if(mEnvironmentOptions->GetPanGestureLoggingLevel())
  {
    Integration::EnableProfiling(Dali::Integration::PROFILING_TYPE_PAN_GESTURE);
  }
  if(mEnvironmentOptions->GetPanGesturePredictionMode() >= 0)
  {
    Integration::SetPanGesturePredictionMode(mEnvironmentOptions->GetPanGesturePredictionMode());
  }
  if(mEnvironmentOptions->GetPanGesturePredictionAmount() >= 0)
  {
    Integration::SetPanGesturePredictionAmount(mEnvironmentOptions->GetPanGesturePredictionAmount());
  }
  if(mEnvironmentOptions->GetPanGestureMaximumPredictionAmount() >= 0)
  {
    Integration::SetPanGestureMaximumPredictionAmount(mEnvironmentOptions->GetPanGestureMaximumPredictionAmount());
  }
  if(mEnvironmentOptions->GetPanGestureMinimumPredictionAmount() >= 0)
  {
    Integration::SetPanGestureMinimumPredictionAmount(mEnvironmentOptions->GetPanGestureMinimumPredictionAmount());
  }
  if(mEnvironmentOptions->GetPanGesturePredictionAmountAdjustment() >= 0)
  {
    Integration::SetPanGesturePredictionAmountAdjustment(mEnvironmentOptions->GetPanGesturePredictionAmountAdjustment());
  }
  if(mEnvironmentOptions->GetPanGestureSmoothingMode() >= 0)
  {
    Integration::SetPanGestureSmoothingMode(mEnvironmentOptions->GetPanGestureSmoothingMode());
  }
  if(mEnvironmentOptions->GetPanGestureSmoothingAmount() >= 0.0f)
  {
    Integration::SetPanGestureSmoothingAmount(mEnvironmentOptions->GetPanGestureSmoothingAmount());
  }
  if(mEnvironmentOptions->GetPanGestureUseActualTimes() >= 0)
  {
    Integration::SetPanGestureUseActualTimes(mEnvironmentOptions->GetPanGestureUseActualTimes() == 0 ? true : false);
  }
  if(mEnvironmentOptions->GetPanGestureInterpolationTimeRange() >= 0)
  {
    Integration::SetPanGestureInterpolationTimeRange(mEnvironmentOptions->GetPanGestureInterpolationTimeRange());
  }
  if(mEnvironmentOptions->GetPanGestureScalarOnlyPredictionEnabled() >= 0)
  {
    Integration::SetPanGestureScalarOnlyPredictionEnabled(mEnvironmentOptions->GetPanGestureScalarOnlyPredictionEnabled() == 0 ? true : false);
  }
  if(mEnvironmentOptions->GetPanGestureTwoPointPredictionEnabled() >= 0)
  {
    Integration::SetPanGestureTwoPointPredictionEnabled(mEnvironmentOptions->GetPanGestureTwoPointPredictionEnabled() == 0 ? true : false);
  }
  if(mEnvironmentOptions->GetPanGestureTwoPointInterpolatePastTime() >= 0)
  {
    Integration::SetPanGestureTwoPointInterpolatePastTime(mEnvironmentOptions->GetPanGestureTwoPointInterpolatePastTime());
  }
  if(mEnvironmentOptions->GetPanGestureTwoPointVelocityBias() >= 0.0f)
  {
    Integration::SetPanGestureTwoPointVelocityBias(mEnvironmentOptions->GetPanGestureTwoPointVelocityBias());
  }
  if(mEnvironmentOptions->GetPanGestureTwoPointAccelerationBias() >= 0.0f)
  {
    Integration::SetPanGestureTwoPointAccelerationBias(mEnvironmentOptions->GetPanGestureTwoPointAccelerationBias());
  }
  if(mEnvironmentOptions->GetPanGestureMultitapSmoothingRange() >= 0)
  {
    Integration::SetPanGestureMultitapSmoothingRange(mEnvironmentOptions->GetPanGestureMultitapSmoothingRange());
  }
  if(mEnvironmentOptions->GetMinimumPanDistance() >= 0)
  {
    Integration::SetPanGestureMinimumDistance(mEnvironmentOptions->GetMinimumPanDistance());
  }
  if(mEnvironmentOptions->GetMinimumPanEvents() >= 0)
  {
    Integration::SetPanGestureMinimumPanEvents(mEnvironmentOptions->GetMinimumPanEvents());
  }
  if(mEnvironmentOptions->GetMinimumPinchDistance() >= 0)
  {
    Integration::SetPinchGestureMinimumDistance(mEnvironmentOptions->GetMinimumPinchDistance());
  }
  if(mEnvironmentOptions->GetMinimumPinchTouchEvents() >= 0)
  {
    Integration::SetPinchGestureMinimumTouchEvents(mEnvironmentOptions->GetMinimumPinchTouchEvents());
  }
  if(mEnvironmentOptions->GetMinimumPinchTouchEventsAfterStart() >= 0)
  {
    Integration::SetPinchGestureMinimumTouchEventsAfterStart(mEnvironmentOptions->GetMinimumPinchTouchEventsAfterStart());
  }
  if(mEnvironmentOptions->GetMinimumRotationTouchEvents() >= 0)
  {
    Integration::SetRotationGestureMinimumTouchEvents(mEnvironmentOptions->GetMinimumRotationTouchEvents());
  }
  if(mEnvironmentOptions->GetMinimumRotationTouchEventsAfterStart() >= 0)
  {
    Integration::SetRotationGestureMinimumTouchEventsAfterStart(mEnvironmentOptions->GetMinimumRotationTouchEventsAfterStart());
  }
  if(mEnvironmentOptions->GetLongPressGestureMinimumHoldingTime() >= 0)
  {
    Integration::SetLongPressGestureMinimumHoldingTime(mEnvironmentOptions->GetLongPressGestureMinimumHoldingTime());
  }
  if(mEnvironmentOptions->GetTapGestureMaximumMultiTapInterval() > 0)
  {
    Integration::SetTapGestureMaximumMultiTapInterval(mEnvironmentOptions->GetTapGestureMaximumMultiTapInterval());
  }
}

} //namespace DALI_NAMESPACE::Internal::Adaptor
