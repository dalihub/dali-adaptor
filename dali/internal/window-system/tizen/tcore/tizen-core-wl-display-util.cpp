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
#include <dali/internal/window-system/tizen/tcore/tizen-core-wl-display-util.h>

// EXTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <cstdint>
#include <mutex>

namespace DALI_NAMESPACE::Internal::Adaptor
{
namespace
{
// tizen-core-wl ties its event source, registry listener, seats and outputs to
// the first handle that connected. Keeping exactly one handle alive for as long
// as anyone needs the display avoids a per-window handle and keeps that owner
// handle valid while other windows still use the connection.
std::mutex              gDisplayMutex;
tizen_core_wl_display_h gSharedDisplay   = nullptr;
uint32_t                gDisplayRefCount = 0u;
} // unnamed namespace

bool TcoreWlAcquireDisplay(tizen_core_wl_display_h* display)
{
  if(!display)
  {
    return false;
  }

  *display = nullptr;

  std::lock_guard<std::mutex> lock(gDisplayMutex);

  if(!gSharedDisplay)
  {
    tizen_core_wl_display_h newDisplay = nullptr;
    int                     error      = tizen_core_wl_display_create(&newDisplay);
    if(error != TIZEN_CORE_WL_ERROR_NONE || !newDisplay)
    {
      DALI_LOG_ERROR("tizen_core_wl_display_create failed: %d\n", error);
      return false;
    }

    error = tizen_core_wl_display_connect(newDisplay, nullptr);
    if(error != TIZEN_CORE_WL_ERROR_NONE)
    {
      DALI_LOG_ERROR("tizen_core_wl_display_connect failed: %d\n", error);
      tizen_core_wl_display_destroy(newDisplay);
      return false;
    }

    gSharedDisplay   = newDisplay;
    gDisplayRefCount = 0u;
    DALI_LOG_RELEASE_INFO("tizen-core-wl display created and connected: %p\n", static_cast<void*>(gSharedDisplay));
  }

  ++gDisplayRefCount;
  *display = gSharedDisplay;
  return true;
}

void TcoreWlReleaseDisplay(tizen_core_wl_display_h display)
{
  if(!display)
  {
    return;
  }

  std::lock_guard<std::mutex> lock(gDisplayMutex);

  if(display != gSharedDisplay || gDisplayRefCount == 0u)
  {
    // Not a handle handed out by TcoreWlAcquireDisplay() (or already fully released).
    // Do not touch it: it may be owned by someone else or already freed.
    DALI_LOG_ERROR("Unbalanced TcoreWlReleaseDisplay: display=%p shared=%p refCount=%u\n", static_cast<void*>(display), static_cast<void*>(gSharedDisplay), gDisplayRefCount);
    return;
  }

  if(--gDisplayRefCount == 0u)
  {
    DALI_LOG_RELEASE_INFO("tizen-core-wl display disconnected and destroyed: %p\n", static_cast<void*>(gSharedDisplay));
    tizen_core_wl_display_disconnect(gSharedDisplay);
    tizen_core_wl_display_destroy(gSharedDisplay);
    gSharedDisplay = nullptr;
  }
}

} //namespace DALI_NAMESPACE::Internal::Adaptor
