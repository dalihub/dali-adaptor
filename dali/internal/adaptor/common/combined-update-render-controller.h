#ifndef DALI_INTERNAL_COMBINED_UPDATE_RENDER_CONTROLLER_H
#define DALI_INTERNAL_COMBINED_UPDATE_RENDER_CONTROLLER_H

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
#include <dali/devel-api/threading/conditional-wait.h>
#include <dali/devel-api/threading/semaphore.h>
#include <dali/integration-api/core.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdint.h>
#include <atomic>

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/texture-upload-manager.h>
#include <dali/integration-api/adaptor-framework/thread-synchronization-interface.h>
#include <dali/integration-api/adaptor-framework/trigger-event-factory.h>
#include <dali/internal/adaptor/common/thread-controller-interface.h>
#include <dali/internal/system/common/fps-tracker.h>
#include <dali/internal/system/common/performance-interface.h>
#include <dali/internal/system/common/update-status-logger.h>
#include <dali/internal/window-system/common/display-connection.h>

namespace DALI_NAMESPACE
{
class RenderSurfaceInterface;

namespace Internal
{
namespace Adaptor
{
class AdaptorInternalServices;
class EnvironmentOptions;

/**
 * @brief Two threads where events/application interaction is handled on the main/event thread and the Update & Render
 * happen on the other thread.
 *
 * Key Points:
 *  1. Two Threads:
 *    a. Main/Event Thread.
 *    b. Update/Render Thread.
 *  2. There is NO VSync thread:
 *    a. We retrieve the time before Update.
 *    b. Then retrieve the time after Render.
 *    c. We calculate the difference between these two times and if:
 *      i.  The difference is less than the default frame time, we sleep.
 *      ii. If it’s more or the same, we continue.
 *  3. On the update/render thread, if we discover that we do not need to do any more updates, we use a trigger-event
 *     to inform the main/event thread. This is then processed as soon as the event thread is able to do so where it
 *     is easier to make a decision about whether we should stop the update/render thread or not (depending on any
 *     update requests etc.).
 *  4. The main thread is blocked while the surface is being replaced.
 *  5. When we resume from paused, elapsed time is used for the animations, i.e. the could have finished while we were paused.
 *     However, FinishedSignal emission will only happen upon resumption.
 *  6. Elapsed time is NOT used while if we are waking up from a sleep state or doing an UpdateOnce.
 */
class CombinedUpdateRenderController : public ThreadControllerInterface,
                                       public ThreadSynchronizationInterface
{
public:
  /**
   * Constructor
   */
  CombinedUpdateRenderController(AdaptorInternalServices& adaptorInterfaces, const EnvironmentOptions& environmentOptions, ThreadMode threadMode);

  /**
   * Non virtual destructor. Not intended as base class.
   */
  ~CombinedUpdateRenderController();

  /**
   * @copydoc ThreadControllerInterface::Initialize()
   */
  void Initialize() override;

  /**
   * @copydoc ThreadControllerInterface::Start()
   */
  void Start() override;

  /**
   * @copydoc ThreadControllerInterface::Pause()
   */
  void Pause() override;

  /**
   * @copydoc ThreadControllerInterface::Resume()
   */
  void Resume() override;

  /**
   * @copydoc ThreadControllerInterface::Stop()
   */
  void Stop() override;

  /**
   * @copydoc ThreadControllerInterface::StopRendering()
   */
  void StopRendering() override;

  /**
   * @copydoc ThreadControllerInterface::RequestUpdate()
   */
  void RequestUpdate() override;

  /**
   * @copydoc ThreadControllerInterface::RequestUpdateOnce()
   */
  void RequestUpdateOnce(UpdateMode updateMode) override;

  /**
   * @copydoc ThreadControllerInterface::ReplaceSurface()
   */
  void ReplaceSurface(Dali::Integration::RenderSurfaceInterface* surface) override;

  /**
   * @copydoc ThreadControllerInterface::DeleteSurface()
   */
  void DeleteSurface(Dali::Integration::RenderSurfaceInterface* surface) override;

  /**
   * @copydoc ThreadControllerInterface::ResizeSurface()
   */
  void ResizeSurface() override;

  /**
   * @copydoc ThreadControllerInterface::WaitForGraphicsInitialization()
   */
  void WaitForGraphicsInitialization() override;

  /**
   * @copydoc ThreadControllerInterface::SetRenderRefreshRate()
   */
  void SetRenderRefreshRate(unsigned int numberOfFramesPerRender) override;

  /**
   * @copydoc ThreadControllerInterface::SetMaximumFrameRate()
   */
  void SetMaximumRenderFrameRate(float maximumRenderFrameRate) override;

  /**
   * @copydoc ThreadControllerInterface::SetPreRenderCallback
   */
  void SetPreRenderCallback(CallbackBase* callback) override;

  /**
   * @copydoc ThreadControllerInterface::AddSurface()
   */
  void AddSurface(Dali::Integration::RenderSurfaceInterface* surface) override;

  /**
   * @copydoc ThreadControllerInterface::UpdateEnvironmentOptions()
   */
  void UpdateEnvironmentOptions() override;

  /**
   * @copydoc ThreadControllerInterface::GetThreadId()
   */
  int32_t GetThreadId() const override;

private:
  // Undefined copy constructor.
  CombinedUpdateRenderController(const CombinedUpdateRenderController&);

  // Undefined assignment operator.
  CombinedUpdateRenderController& operator=(const CombinedUpdateRenderController&);

  /////////////////////////////////////////////////////////////////////////////////////////////////
  // EventThread
  /////////////////////////////////////////////////////////////////////////////////////////////////

  enum AnimationProgression
  {
    USE_ELAPSED_TIME, ///< Animation progression using elapsed time
    NONE              ///< No animation progression
  };

  /**
   * Runs the Update/Render Thread.
   * This will lock the mutex in mUpdateRenderThreadWaitCondition.
   *
   * @param[in]  numberOfCycles           The number of times the update/render cycle should run. If -1, then it will run continuously.
   * @param[in]  animationProgression     Whether to progress animation using time elapsed since the last frame.
   * @param[in]  updateMode               The update mode (i.e. either update & render or skip rendering)
   */
  inline void RunUpdateRenderThread(int numberOfCycles, AnimationProgression animationProgression, UpdateMode updateMode);

  /**
   * Pauses the Update/Render Thread.
   * This will lock the mutex in mUpdateRenderThreadWaitCondition.
   */
  inline void PauseUpdateRenderThread();

  /**
   * Stops the Update/Render Thread.
   * This will lock the mutex in mUpdateRenderThreadWaitCondition.
   *
   * @note Should only be called in Stop as calling this will kill the update-thread.
   */
  inline void StopUpdateRenderThread();

  /**
   * Checks if the the Update/Render Thread is paused.
   * This will lock the mutex in mUpdateRenderThreadWaitCondition.
   *
   * @return true if paused, false otherwise
   */
  inline bool IsUpdateRenderThreadPaused();

  /**
   * Used as the callback for the sleep-trigger.
   *
   * Will sleep when enough requests are made without any requests.
   */
  void ProcessSleepRequest();

  /**
   * Change default duration of each frames.
   * Not protected by lock, but written to rarely so not worth adding a lock when reading.
   */
  void UpdateDefaultFrameDurations();

  /////////////////////////////////////////////////////////////////////////////////////////////////
  // UpdateRenderThread
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * The Update/Render thread loop. This thread will be destroyed on exit from this function.
   */
  void UpdateRenderThread();

  /**
   * Called by the Update/Render Thread which ensures a wait if required.
   *
   * @param[out] useElapsedTime    If true when returned, then the actual elapsed time will be used for animation.
   *                               If false when returned, then there should NOT be any animation progression in the next Update.
   * @param[in]  updateRequired    Whether another update is required.
   * @param[out] timeToSleepUntil  The time remaining in nanoseconds to keep the thread sleeping before resuming.
   * @return false, if the thread should stop.
   */
  bool UpdateRenderReady(bool& useElapsedTime, bool updateRequired, uint64_t& timeToSleepUntil);

  /**
   * Checks to see if the surface needs to be replaced.
   * This will lock the mutex in mUpdateRenderThreadWaitCondition.
   *
   * @return Pointer to the new surface, NULL otherwise
   */
  Dali::Integration::RenderSurfaceInterface* ShouldSurfaceBeReplaced();

  /**
   * Called by the Update/Render thread after a surface has been replaced.
   *
   * This will lock the mutex in mEventThreadWaitCondition
   */
  void SurfaceReplaced();

  /**
   * Checks to see if the surface needs to be deleted.
   * This will lock the mutex in mUpdateRenderThreadWaitCondition.
   *
   * @return Pointer to the deleted surface, nullptr otherwise
   */
  Dali::Integration::RenderSurfaceInterface* ShouldSurfaceBeDeleted();

  /**
   * Called by the Update/Render thread after a surface has been deleted.
   *
   * This will lock the mutex in mEventThreadWaitCondition
   */
  void SurfaceDeleted();

  /**
   * Called by the Update/Render thread after a surface has been resized.
   *
   * This will lock the mutex in mEventThreadWaitCondition
   * @param[in] resizedCount The number of resized count for given surface.
   */
  void SurfaceResized(uint32_t resizedCount);

  /**
   * Called by the Update/Render thread when it starts or finishes rendering a surface.
   *
   * This will lock the mutex in mSurfaceRenderWaitCondition.
   * @param[in] surface The surface to be rendered, or nullptr when the rendering is finished.
   */
  void SetRenderingSurface(Dali::Integration::RenderSurfaceInterface* surface);

  /**
   * PreCompile shaders for launching time
   *
   * @param[in] vertexShader vertexShader need to precompile
   * @param[in] fragmentShader fragmentShader need to precompile
   * @param[in] shaderName the name of precompile shader
   * @param[in] useFileCache whether to use file cache or not. Default value is false.
   */
  void PreCompileShader(std::string vertexShader, std::string fragmentShader, std::string shaderName, bool useFileCache);

  /**
   * Cancel the precompile
   */
  void CancelPreCompile();

  /**
   * Helper for the thread calling the entry function
   * @param[in] This A pointer to the current object
   */
  static void* InternalUpdateRenderThreadEntryFunc(void* This)
  {
    (static_cast<CombinedUpdateRenderController*>(This))->UpdateRenderThread();
    return NULL;
  }

  /////////////////////////////////////////////////////////////////////////////////////////////////
  // ALL Threads
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * Called by the update-render & v-sync threads when they up and running.
   *
   * This will lock the mutex in mEventThreadWaitCondition.
   */
  void NotifyThreadInitialised();

  /**
   * Called by the update-render thread when graphics has been initialised.
   */
  void NotifyGraphicsInitialised();

  /**
   * Helper to add a performance marker to the performance server (if it's active)
   * @param[in]  type  performance marker type
   */
  void AddPerformanceMarker(PerformanceInterface::MarkerType type);

  /////////////////////////////////////////////////////////////////////////////////////////////////
  // POST RENDERING - ThreadSynchronizationInterface overrides
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /////////////////////////////////////////////////////////////////////////////////////////////////
  //// Called by the Event Thread if post-rendering is required
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * @copydoc ThreadSynchronizationInterface::PostRenderComplete()
   */
  void PostRenderComplete() override;

  /////////////////////////////////////////////////////////////////////////////////////////////////
  //// Called by the Event Thread
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * @copydoc ThreadSynchronizationInterface::IsSurfaceRendering()
   */
  bool IsSurfaceRendering(Dali::Integration::RenderSurfaceInterface& surface) override;

  /**
   * @copydoc ThreadSynchronizationInterface::WaitForSurfaceRenderFinished()
   */
  bool WaitForSurfaceRenderFinished(Dali::Integration::RenderSurfaceInterface& surface, uint32_t timeoutMilliseconds) override;

  /////////////////////////////////////////////////////////////////////////////////////////////////
  //// Called by the Render Thread if post-rendering is required
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * @copydoc ThreadSynchronizationInterface::PostRenderStarted()
   */
  void PostRenderStarted() override;

  /**
   * @copydoc ThreadSynchronizationInterface::PostRenderStarted()
   */
  void PostRenderWaitForCompletion() override;

private:                                  // Attributes
  FpsTracker         mFpsTracker;         ///< Object that tracks the FPS
  UpdateStatusLogger mUpdateStatusLogger; ///< Object that logs the update-status as required.

  Semaphore<>     mEventThreadSemaphore;       ///< Used by the event thread to ensure all threads have been initialised, and when replacing the surface.
  bool            mGraphicsInitialized{false}; ///< Protected by mGraphicsInitializeWait.
  ConditionalWait mGraphicsInitializeWait;     ///< Used by the render thread to ensure the graphics has been initialised.
  Semaphore<>     mSurfaceSemaphore;           ///< Used by the event thread to ensure the surface has been deleted or replaced.

  ConditionalWait mUpdateRenderThreadWaitCondition; ///< The wait condition for the update-render-thread.
  ConditionalWait mSurfaceRenderWaitCondition;      ///< Used by the event thread to wait until the update-render-thread finishes rendering a surface.

  AdaptorInternalServices&             mAdaptorInterfaces;    ///< The adaptor internal interface
  PerformanceInterface*                mPerformanceInterface; ///< The performance logging interface
  Integration::Core&                   mCore;                 ///< Dali core reference
  const EnvironmentOptions&            mEnvironmentOptions;   ///< Environment options
  TriggerEventInterface&               mNotificationTrigger;  ///< Reference to notification event trigger
  TriggerEventFactory::TriggerEventPtr mSleepTrigger;         ///< Used by the update-render thread to trigger the event thread when it no longer needs to do any updates
  CallbackBase*                        mPreRenderCallback;    ///< Used by Update/Render thread when PreRender is about to be called on graphics.

  Dali::Devel::TextureUploadManager& mTextureUploadManager; ///< TextureUploadManager

  pthread_t* mUpdateRenderThread; ///< The Update/Render thread.

  float mDefaultFrameDelta; ///< Default time delta between each frame (used for animations). Not protected by lock, but written to rarely so not worth adding a lock when reading.
  // TODO: mDefaultFrameDurationMilliseconds is defined as uint64_t, the only place where it is used, it is converted to an unsigned int!!!
  uint64_t mDefaultFrameDurationMilliseconds; ///< Default duration of a frame (used for predicting the time of the next frame). Not protected by lock, but written to rarely so not worth adding a lock when reading.
  uint64_t mDefaultFrameDurationNanoseconds;  ///< Default duration of a frame (used for sleeping if not enough time elapsed). Not protected by lock, but written to rarely so not worth adding a lock when reading.
  uint32_t mNumberOfFramesPerRender;          ///< The number of frames per each render.
  float    mMaximumFramesPerSecond;           ///< Maximum fps per each frames. It will be used for Vsync.

  uint32_t mUpdateRequestCount; ///< Count of update-requests we have received to ensure we do not go to sleep too early.
  uint32_t mRunning;            ///< Read and set on the event-thread only to state whether we are running.
  uint32_t mVsyncRender;        ///< Whether vsync render required or not.
  int32_t  mThreadId;           ///< UpdateRender thread id

  ThreadMode mThreadMode; ///< Whether the thread runs continuously or runs when it is requested.

  //
  // NOTE: cannot use booleans as these are used from multiple threads, must use variable with machine word size for atomic read/write
  //

  volatile int          mUpdateRenderRunCount;       ///< The number of times Update/Render cycle should run. If -1, then will run continuously (set by the event-thread, read by v-sync-thread).
  volatile unsigned int mDestroyUpdateRenderThread;  ///< Whether the Update/Render thread be destroyed (set by the event-thread, read by the update-render-thread).
  volatile unsigned int mUpdateRenderThreadCanSleep; ///< Whether the Update/Render thread can sleep (set by the event-thread, read by the update-render-thread).
  volatile unsigned int mPendingRequestUpdate;       ///< Is set as soon as an RequestUpdate is made and unset when the next update happens (set by the event-thread and update-render thread, read by the update-render-thread).
                                                     ///< Ensures we do not go to sleep if we have not processed the most recent update-request.

  volatile unsigned int mUseElapsedTimeAfterWait; ///< Whether we should use the elapsed time after waiting (set by the event-thread, read by the update-render-thread).
  volatile unsigned int mIsPreCompileCancelled;   ///< Whether we need to do precompile shader.

  Dali::Integration::RenderSurfaceInterface* volatile mNewSurface;     ///< Will be set to the new-surface if requested (set by the event-thread, read & cleared by the update-render thread).
  Dali::Integration::RenderSurfaceInterface* volatile mDeletedSurface; ///< Will be set to the deleted surface if requested (set by the event-thread, read & cleared by the update-render thread).

  Dali::Integration::RenderSurfaceInterface* volatile mRenderingSurface;         ///< The surface being rendered (set by the update-render thread, read by the event-thread). Protected by mSurfaceRenderWaitCondition.
  Dali::Integration::RenderSurfaceInterface* volatile mPostRenderSkippedSurface; ///< The surface whose post-rendering should not wait for completion (set by the event-thread, read by the update-render thread). Protected by mUpdateRenderThreadWaitCondition.

  volatile unsigned int mPostRendering;  ///< Whether post-rendering is taking place (set by the event & render threads, read by the render-thread).
  volatile unsigned int mSurfaceResized; ///< Will be set to resize the surface (set by the event-thread, read & cleared by the update-render thread).
  volatile unsigned int mForceClear;     ///< Will be set to clear forcibly

  volatile unsigned int mUploadWithoutRendering; ///< Will be set to upload the resource only (with no rendering)

  volatile unsigned int mFirstFrameAfterResume; ///< Will be set to check the first frame after resume (for log)

  std::atomic<bool> mRenderingStopped; ///< Whether rendering new frames is stopped permanently (set by the event-thread, read by the update-render-thread).

  std::vector<BoundsInteger> mDamagedRects; ///< Keeps collected damaged render items rects for one render pass
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_COMBINED_UPDATE_RENDER_CONTROLLER_H
