#ifndef DALI_INTEGRATION_THREAD_SYNCHRONIZATION_INTERFACE_H
#define DALI_INTEGRATION_THREAD_SYNCHRONIZATION_INTERFACE_H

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
#include <cstdint>

// INTERNAL INCLUDES
#include <dali/public-api/common/dali-namespace.h>

namespace DALI_NAMESPACE
{
namespace Integration
{
class RenderSurfaceInterface;
}

/**
 * @brief Interface for the ThreadSyncrhonization handler.
 *
 * This handler ensure the threads are synchronized properly.
 */
class ThreadSynchronizationInterface
{
public:
  /////////////////////////////////////////////////////////////////////////////////////////////////
  // Called by the Event Thread if post-rendering is required
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * @brief Surface informs that the post-render has been completed.
   *
   * @note Should only be called by the Event Thread if post-rendering is required.
   */
  virtual void PostRenderComplete() = 0;

  /////////////////////////////////////////////////////////////////////////////////////////////////
  // Called by the Event Thread
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * @brief Checks whether the render thread is rendering the given surface, without blocking.
   *
   * @param[in] surface The surface to check
   * @return True if the surface is being rendered
   * @note Should only be called by the Event Thread.
   */
  virtual bool IsSurfaceRendering(Integration::RenderSurfaceInterface& surface) = 0;

  /**
   * @brief Blocks the event thread until the render thread finishes rendering the given surface.
   *
   * Returns immediately if the surface is not being rendered.
   * The post-rendering of the surface does not wait for its completion meanwhile.
   *
   * @param[in] surface The surface to wait for
   * @param[in] timeoutMilliseconds The maximum time to wait in milliseconds
   * @return True if the surface is not being rendered, false if timed out
   * @note Should only be called by the Event Thread.
   */
  virtual bool WaitForSurfaceRenderFinished(Integration::RenderSurfaceInterface& surface, uint32_t timeoutMilliseconds) = 0;

  /////////////////////////////////////////////////////////////////////////////////////////////////
  // Called by the Render Thread if post-rendering is required
  /////////////////////////////////////////////////////////////////////////////////////////////////

  /**
   * @brief Called just before the post rendering is done by the surface.
   *
   * @note Should only be called by the Render Thread if post-rendering is required.
   */
  virtual void PostRenderStarted() = 0;

  /**
   * @brief Blocks the render thread until the post rendering has been completed by the surface.
   *
   * @note Should only be called by the Render Thread if post-rendering is required.
   */
  virtual void PostRenderWaitForCompletion() = 0;

protected:
  /**
   * @brief Protected constructor, no creation through this interface
   */
  ThreadSynchronizationInterface()
  {
  }

  /**
   * Virtual protected destructor, no deletion through this interface
   */
  virtual ~ThreadSynchronizationInterface()
  {
  }

private:
  // Undefined copy constructor.
  ThreadSynchronizationInterface(const ThreadSynchronizationInterface&);

  // Undefined assignment operator.
  ThreadSynchronizationInterface& operator=(const ThreadSynchronizationInterface&);
};

} //namespace DALI_NAMESPACE

#endif // DALI_INTEGRATION_THREAD_SYNCHRONIZATION_INTERFACE_H
