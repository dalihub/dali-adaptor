#ifndef DALI_INTERNAL_WINDOWSYSTEM_TCOREWL_WINDOW_SYSTEM_TCORE_WL_H
#define DALI_INTERNAL_WINDOWSYSTEM_TCOREWL_WINDOW_SYSTEM_TCORE_WL_H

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
#include <tizen_core_wl.h>

// INTERNAL INCLUDES
#include <dali/public-api/common/dali-namespace.h>

namespace DALI_NAMESPACE::Internal::Adaptor::WindowSystem
{

/**
 * @brief Returns the tizen-core-wl display owned by the window system.
 *
 * This is the only tizen_core_wl_display_h of the process: the window system creates and
 * connects it when it is initialized (or on the first call here) and disconnects and
 * destroys it in Shutdown(). Nobody else creates, disconnects or destroys one. If connecting
 * failed, the next call tries again.
 *
 * The caller does not own the handle. It is valid until Shutdown(); after that this
 * function returns nullptr and logs an error, like GetWindowSystem().
 *
 * @return The display handle, or nullptr if it could not be connected or the window system has shut down.
 */
tizen_core_wl_display_h GetTcoreDisplay();

/**
 * @brief Observer of the display returned by GetTcoreDisplay().
 *
 * Implemented by an object that keeps handles obtained from that display and may still exist
 * when the window system shuts down, e.g. because the application holds it until after the main
 * loop has returned.
 */
class TcoreDisplayObserver
{
public:
  /**
   * @brief Called by Shutdown() just before the display is disconnected and destroyed.
   *
   * Remove the listeners added to the display's event object, destroy the windows created on
   * the display and forget every handle obtained from it: they are all invalid once this returns.
   */
  virtual void OnTcoreDisplayDestroy() = 0;

  virtual ~TcoreDisplayObserver() = default;
};

/**
 * @brief Adds an observer to be notified before the display is destroyed.
 *
 * Does nothing after Shutdown(): the display is already gone.
 *
 * @param[in] observer The observer; remove it with RemoveTcoreDisplayObserver() before it is destroyed
 */
void AddTcoreDisplayObserver(TcoreDisplayObserver& observer);

/**
 * @brief Removes an observer added with AddTcoreDisplayObserver().
 *
 * May be called after Shutdown(); the observers were dropped together with the display.
 *
 * @param[in] observer The observer to remove
 */
void RemoveTcoreDisplayObserver(TcoreDisplayObserver& observer);

} // namespace DALI_NAMESPACE::Internal::Adaptor::WindowSystem

#endif // DALI_INTERNAL_WINDOWSYSTEM_TCOREWL_WINDOW_SYSTEM_TCORE_WL_H
