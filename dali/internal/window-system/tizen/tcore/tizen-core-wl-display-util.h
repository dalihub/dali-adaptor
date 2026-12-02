#ifndef DALI_INTERNAL_WINDOWSYSTEM_TCOREWL_TIZEN_CORE_WL_DISPLAY_UTIL_H
#define DALI_INTERNAL_WINDOWSYSTEM_TCOREWL_TIZEN_CORE_WL_DISPLAY_UTIL_H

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

#include <dali/public-api/common/dali-namespace.h>
#include <tizen_core_wl.h>

namespace DALI_NAMESPACE::Internal::Adaptor
{

/**
 * @brief Acquires the process-wide tizen-core-wl display handle.
 *
 * The first call creates the handle and connects it to the Wayland compositor.
 * Every later call returns that same handle and only increments its reference
 * count, so all windows and helpers in the process share a single
 * tizen_core_wl_display_h instead of creating one per window.
 *
 * Each successful call must be paired with one TcoreWlReleaseDisplay().
 *
 * @param[out] display The shared, connected display handle (nullptr on failure).
 * @return true on success, false otherwise.
 */
bool TcoreWlAcquireDisplay(tizen_core_wl_display_h* display);

/**
 * @brief Releases a reference taken by TcoreWlAcquireDisplay().
 *
 * The handle is disconnected and destroyed only when the last reference is
 * released (i.e. when the last window / user goes away).
 *
 * @param[in] display The handle returned by TcoreWlAcquireDisplay().
 */
void TcoreWlReleaseDisplay(tizen_core_wl_display_h display);

/**
 * @brief Holds one reference on the process-wide tizen-core-wl display for a scope.
 *
 * The reference is taken in the constructor and released in the destructor, so
 * it is given back on every way out of the scope, including an exception.
 * Release() hands the reference over to the caller, who then has to pair it
 * with TcoreWlReleaseDisplay().
 */
class TcoreWlDisplayReference
{
public:
  TcoreWlDisplayReference()
  {
    if(!TcoreWlAcquireDisplay(&mDisplay))
    {
      mDisplay = nullptr;
    }
  }

  ~TcoreWlDisplayReference()
  {
    Reset();
  }

  TcoreWlDisplayReference(const TcoreWlDisplayReference&)            = delete;
  TcoreWlDisplayReference& operator=(const TcoreWlDisplayReference&) = delete;

  /// @return true if the display was acquired.
  explicit operator bool() const
  {
    return mDisplay != nullptr;
  }

  /// @return The shared display handle, nullptr if it could not be acquired.
  tizen_core_wl_display_h Get() const
  {
    return mDisplay;
  }

  /// @brief Gives the reference to the caller; this object no longer releases it.
  tizen_core_wl_display_h Release()
  {
    tizen_core_wl_display_h display = mDisplay;
    mDisplay                        = nullptr;
    return display;
  }

  /// @brief Releases the reference now.
  void Reset()
  {
    if(mDisplay)
    {
      TcoreWlReleaseDisplay(mDisplay);
      mDisplay = nullptr;
    }
  }

private:
  tizen_core_wl_display_h mDisplay{nullptr};
};

} //namespace DALI_NAMESPACE::Internal::Adaptor

#endif // DALI_INTERNAL_WINDOWSYSTEM_TCOREWL_TIZEN_CORE_WL_DISPLAY_UTIL_H
