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
#include <dali/devel-api/adaptor-framework/screen-information.h>
#include <dali/integration-api/adaptor-framework/adaptor.h>
#include <dali/integration-api/adaptor-framework/scene-holder.h>
#include <dali/integration-api/debug.h>

#include <dali/internal/system/tizen/tizen-dlog.h>
#include <tizen_core_wl.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>

// INTERNAL INCLUDES
#include <dali/internal/system/common/time-service.h>
#include <dali/internal/window-system/common/window-system-impl.h>
#include <dali/internal/window-system/tizen/keymap.h>
#include <dali/internal/window-system/tizen/tcore/window-system-tcore-wl.h>

#define START_DURATION_CHECK()                               \
  uint32_t durationMilliSeconds = static_cast<uint32_t>(-1); \
  uint32_t startTime, endTime;                               \
  startTime = TimeService::GetMilliSeconds();

// Since dali adaptor doesn't initialize this time, we should use dlog.
#define FINISH_DURATION_CHECK(functionName)                                                                                                         \
  endTime              = TimeService::GetMilliSeconds();                                                                                            \
  durationMilliSeconds = endTime - startTime;                                                                                                       \
  if(durationMilliSeconds > 0)                                                                                                                      \
  {                                                                                                                                                 \
    DALI_TIZEN_DLOG(DLOG_DEBUG, DALI_LOG_FORMAT_PREFIX "%s : duration [%u ms]\n", DALI_LOG_FORMAT_PREFIX_ARGS, functionName, durationMilliSeconds); \
  }

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace WindowSystem
{
namespace
{
/**
 * @brief Retrieves the preferred screen size of the given display.
 *
 * Queries the preferred screen geometry via tizen_core_wl_display_get_preferred_screen().
 *
 * @param[in]  display The display owned by the window system.
 * @param[out] width  The preferred screen width (unchanged on failure).
 * @param[out] height The preferred screen height (unchanged on failure).
 * @return true if a valid (w > 0, h > 0) geometry was obtained, false otherwise.
 */
static bool FetchPreferredScreenSize(tizen_core_wl_display_h display, int32_t& width, int32_t& height)
{
  if(!display)
  {
    DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "FetchPreferredScreenSize() but there is no display", DALI_LOG_FORMAT_PREFIX_ARGS);
    return false;
  }

  bool result = false;
  START_DURATION_CHECK();

  tizen_core_wl_screen_h screen = nullptr;
  if(tizen_core_wl_display_get_preferred_screen(display, &screen) == TIZEN_CORE_WL_ERROR_NONE)
  {
    if(screen)
    {
      int x = 0, y = 0, w = 0, h = 0;
      if(tizen_core_wl_screen_get_geometry(screen, &x, &y, &w, &h) == TIZEN_CORE_WL_ERROR_NONE && w > 0 && h > 0)
      {
        width  = w;
        height = h;
        result = true;
        DALI_LOG_RELEASE_INFO("Get Default Screen() screen size %d x %d", w, h);
      }
    }
    else
    {
      DALI_LOG_RELEASE_INFO("Get Default Screen() but screen is null", DALI_LOG_FORMAT_PREFIX_ARGS);
    }
  }
  else
  {
    DALI_LOG_RELEASE_INFO("Get Default Screen() but display is null", DALI_LOG_FORMAT_PREFIX_ARGS);

    GList* list = NULL;
    if(tizen_core_wl_display_get_output_device_list(display, &list) == TIZEN_CORE_WL_ERROR_NONE && list)
    {
      GList* l;
      int    idx = 0;
      for(l = list; l != NULL; l = l->next)
      {
        tizen_core_wl_output_h output = (tizen_core_wl_output_h)l->data;
        int                    w = 0, h = 0;
        if(tizen_core_wl_output_device_get_geometry(output, &w, &h) == TIZEN_CORE_WL_ERROR_NONE)
        {
          DALI_LOG_RELEASE_INFO("tizen_core_wl_output_device_get_geometry %d x %d\n", w, h);
          width  = w;
          height = h;
          break;
        }
        else
        {
          DALI_LOG_RELEASE_INFO("Output %d: Failed to get output information\n", idx);
        }
        idx++;
      }
      g_list_free(list);
    }
  }

  FINISH_DURATION_CHECK("tizen_core_wl_screen_get_geometry");

  DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "FetchPreferredScreenSize() for display(%p) return %d x %d", DALI_LOG_FORMAT_PREFIX_ARGS, static_cast<void*>(display), width, height);

  return result;
}

/**
 * @brief Gets the default seat of the given display.
 */
static bool GetDefaultSeat(tizen_core_wl_display_h display, tizen_core_wl_seat_h& seat)
{
  seat = nullptr;

  if(!display)
  {
    return false;
  }

  if(tizen_core_wl_display_get_default_seat(display, &seat) != TIZEN_CORE_WL_ERROR_NONE || !seat)
  {
    seat = nullptr;
    return false;
  }

  return true;
}

class WindowSystemTcoreWl : public WindowSystemBase
{
public:
  WindowSystemTcoreWl()
  {
    ConnectDisplay();
  }

  ~WindowSystemTcoreWl()
  {
    // The observers drop their listeners, handles and windows while the display is still alive.
    // The list is taken first, so an observer that removes itself from inside the callback is harmless.
    std::vector<TcoreDisplayObserver*> observers;
    observers.swap(mDisplayObservers);
    for(auto* observer : observers)
    {
      observer->OnTcoreDisplayDestroy();
    }

    if(mKeyboardRepeatListener && mTcoreEvent)
    {
      tizen_core_wl_event_remove_listener(mTcoreEvent, mKeyboardRepeatListener);
    }
    if(mTcoreDisplay)
    {
      // Every window created on this display has been destroyed by now: the adaptor is destroyed
      // before Shutdown(), and a window that outlived it was destroyed by its observer callback above.
      DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "tizen-core-wl display disconnected and destroyed: %p", DALI_LOG_FORMAT_PREFIX_ARGS, static_cast<void*>(mTcoreDisplay));
      tizen_core_wl_display_disconnect(mTcoreDisplay);
      tizen_core_wl_display_destroy(mTcoreDisplay);
      mTcoreDisplay = nullptr;
    }
    if(mTcoreInitialized)
    {
      DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "tizen_core_wl_shutdown()", DALI_LOG_FORMAT_PREFIX_ARGS);
      tizen_core_wl_shutdown();
    }
  }

  WindowSystemTcoreWl(const WindowSystemTcoreWl&)            = delete; ///< Deleted copy constructor.
  WindowSystemTcoreWl& operator=(const WindowSystemTcoreWl&) = delete; ///< Deleted copy assignment operator.

  /// @return The display this window system owns, connected now if an earlier attempt failed; nullptr if it still cannot be connected.
  tizen_core_wl_display_h GetTcoreDisplay()
  {
    if(!mTcoreDisplay)
    {
      ConnectDisplay();
    }
    return mTcoreDisplay;
  }

  void AddDisplayObserver(TcoreDisplayObserver& observer)
  {
    mDisplayObservers.push_back(&observer);
  }

  void RemoveDisplayObserver(TcoreDisplayObserver& observer)
  {
    auto it = std::find(mDisplayObservers.begin(), mDisplayObservers.end(), &observer);
    if(it != mDisplayObservers.end())
    {
      mDisplayObservers.erase(it);
    }
  }

  bool GetKeyCodeFromKeymap(const char* keyName, uint32_t& keyCode)
  {
    tizen_core_wl_display_h display = GetTcoreDisplay();

    tizen_core_wl_seat_h          seat   = nullptr;
    tizen_core_wl_native_keymap_h keymap = nullptr;
    if(!display ||
       tizen_core_wl_display_get_default_seat(display, &seat) != TIZEN_CORE_WL_ERROR_NONE || !seat ||
       tizen_core_wl_seat_get_native_keymap(seat, &keymap) != TIZEN_CORE_WL_ERROR_NONE || !keymap)
    {
      return false;
    }
    return GetKeyCodeFromXkbKeymap(static_cast<xkb_keymap*>(keymap), keyName, keyCode);
  }

  void GetScreenSize(int32_t& width, int32_t& height) override
  {
    if(mScreenWidth == 0 || mScreenHeight == 0)
    {
      FetchPreferredScreenSize(GetTcoreDisplay(), mScreenWidth, mScreenHeight);
      DALI_ASSERT_ALWAYS((mScreenWidth > 0) && "screen width is 0");
      DALI_ASSERT_ALWAYS((mScreenHeight > 0) && "screen height is 0");
    }
    width  = mScreenWidth;
    height = mScreenHeight;
  }

  void UpdateScreenSize() override
  {
    FetchPreferredScreenSize(GetTcoreDisplay(), mScreenWidth, mScreenHeight);
    DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "UpdateScreenSize() return %d x %d", DALI_LOG_FORMAT_PREFIX_ARGS, mScreenWidth, mScreenHeight);
  }

  std::vector<Dali::ScreenInformation> GetAvailableScreens() override
  {
    if(mScreenList.empty())
    {
      tizen_core_wl_display_h display = GetTcoreDisplay();
      if(!display)
      {
        DALI_TIZEN_DLOG(DLOG_ERROR, DALI_LOG_FORMAT_PREFIX "There is no tizen-core-wl display", DALI_LOG_FORMAT_PREFIX_ARGS);
        return mScreenList;
      }

      // Building the list allocates (std::string, std::vector growth), so the buffers
      // handed out by tizen-core-wl are held by scope guards: they are freed even if
      // an allocation throws.
      START_DURATION_CHECK();
      tizen_core_wl_screen_h*                                  screens  = nullptr;
      int                                                      num_list = 0;
      int                                                      err      = tizen_core_wl_display_get_screen_list(display, &screens, &num_list);
      std::unique_ptr<tizen_core_wl_screen_h, decltype(&free)> screensGuard(screens, &free);
      FINISH_DURATION_CHECK("tizen_core_wl_display_get_screen_list");
      DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "try to get Screens Information: %p, num=%d", DALI_LOG_FORMAT_PREFIX_ARGS, static_cast<void*>(screens), num_list);
      if(err == TIZEN_CORE_WL_ERROR_NONE && screens && num_list > 0)
      {
        for(int i = 0; i < num_list; ++i)
        {
          int x = 0, y = 0, w = 0, h = 0;
          if(tizen_core_wl_screen_get_geometry(screens[i], &x, &y, &w, &h) != TIZEN_CORE_WL_ERROR_NONE)
          {
            continue;
          }
          if(w == 0 || h == 0)
          {
            DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "screen[%d] size 0, width(%d), height(%d)", DALI_LOG_FORMAT_PREFIX_ARGS, i, w, h);
            continue;
          }
          // Use the server's screen name: WindowBaseTcoreWl::SetScreen() matches against tizen_core_wl_screen_get_name().
          char*                                  name      = nullptr;
          const int                              nameError = tizen_core_wl_screen_get_name(screens[i], &name);
          std::unique_ptr<char, decltype(&free)> nameGuard(name, &free);
          if(nameError != TIZEN_CORE_WL_ERROR_NONE || !name)
          {
            DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "screen[%d] name is empty", DALI_LOG_FORMAT_PREFIX_ARGS, i);
            continue;
          }
          DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "Get screen[%d] name: %s size(%d x %d)", DALI_LOG_FORMAT_PREFIX_ARGS, i, name, w, h);
          mScreenList.push_back(Dali::ScreenInformation{std::string(name), w, h});
        }
      }
    }
    DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "Update Screen List:%zu", DALI_LOG_FORMAT_PREFIX_ARGS, mScreenList.size());
    return mScreenList;
  }

  bool SetKeyboardRepeatInfo(float rate, float delay) override
  {
    tizen_core_wl_seat_h seat = nullptr;
    if(!GetDefaultSeat(GetTcoreDisplay(), seat))
    {
      return false;
    }
    return tizen_core_wl_seat_set_keyboard_repeat(seat, TIZEN_CORE_WL_KEYBOARD_REPEAT_DEFAULT, static_cast<double>(rate), static_cast<double>(delay)) == TIZEN_CORE_WL_ERROR_NONE;
  }

  bool GetKeyboardRepeatInfo(float& rate, float& delay) override
  {
    tizen_core_wl_seat_h seat = nullptr;
    if(!GetDefaultSeat(GetTcoreDisplay(), seat))
    {
      return false;
    }
    double rateVal = 0.0, delayVal = 0.0;
    bool   ret = tizen_core_wl_seat_get_keyboard_repeat(seat, TIZEN_CORE_WL_KEYBOARD_REPEAT_DEFAULT, &rateVal, &delayVal) == TIZEN_CORE_WL_ERROR_NONE;
    rate       = static_cast<float>(rateVal);
    delay      = static_cast<float>(delayVal);
    return ret;
  }

  bool SetKeyboardHorizontalRepeatInfo(float rate, float delay) override
  {
    tizen_core_wl_seat_h seat = nullptr;
    if(!GetDefaultSeat(GetTcoreDisplay(), seat))
    {
      return false;
    }
    return tizen_core_wl_seat_set_keyboard_repeat(seat, TIZEN_CORE_WL_KEYBOARD_REPEAT_HORIZONTAL, static_cast<double>(rate), static_cast<double>(delay)) == TIZEN_CORE_WL_ERROR_NONE;
  }

  bool GetKeyboardHorizontalRepeatInfo(float& rate, float& delay) override
  {
    tizen_core_wl_seat_h seat = nullptr;
    if(!GetDefaultSeat(GetTcoreDisplay(), seat))
    {
      return false;
    }
    double rateVal = 0.0, delayVal = 0.0;
    bool   ret = tizen_core_wl_seat_get_keyboard_repeat(seat, TIZEN_CORE_WL_KEYBOARD_REPEAT_HORIZONTAL, &rateVal, &delayVal) == TIZEN_CORE_WL_ERROR_NONE;
    rate       = static_cast<float>(rateVal);
    delay      = static_cast<float>(delayVal);
    return ret;
  }

  bool SetKeyboardVerticalRepeatInfo(float rate, float delay) override
  {
    tizen_core_wl_seat_h seat = nullptr;
    if(!GetDefaultSeat(GetTcoreDisplay(), seat))
    {
      return false;
    }
    return tizen_core_wl_seat_set_keyboard_repeat(seat, TIZEN_CORE_WL_KEYBOARD_REPEAT_VERTICAL, static_cast<double>(rate), static_cast<double>(delay)) == TIZEN_CORE_WL_ERROR_NONE;
  }

  bool GetKeyboardVerticalRepeatInfo(float& rate, float& delay) override
  {
    tizen_core_wl_seat_h seat = nullptr;
    if(!GetDefaultSeat(GetTcoreDisplay(), seat))
    {
      return false;
    }
    double rateVal = 0.0, delayVal = 0.0;
    bool   ret = tizen_core_wl_seat_get_keyboard_repeat(seat, TIZEN_CORE_WL_KEYBOARD_REPEAT_VERTICAL, &rateVal, &delayVal) == TIZEN_CORE_WL_ERROR_NONE;
    rate       = static_cast<float>(rateVal);
    delay      = static_cast<float>(delayVal);
    return ret;
  }

private:
  /**
   * @brief Brings up tizen-core-wl and connects the display, if not done yet.
   *
   * Called from the constructor and again by GetTcoreDisplay() while there is no display, so a
   * connection that failed at start-up is retried on the next use.
   */
  void ConnectDisplay()
  {
    if(!mTcoreInitialized)
    {
      DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "tizen_core_wl_init()", DALI_LOG_FORMAT_PREFIX_ARGS);
      if(tizen_core_wl_init() != TIZEN_CORE_WL_ERROR_NONE)
      {
        DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "Fail to tizen_core_wl_init()", DALI_LOG_FORMAT_PREFIX_ARGS);
        return;
      }
      mTcoreInitialized = true;
    }

    // The only tizen_core_wl_display_h of the process, handed out by GetTcoreDisplay().
    // It lives until Shutdown().
    tizen_core_wl_display_h display = nullptr;
    int                     error   = tizen_core_wl_display_create(&display);
    if(error != TIZEN_CORE_WL_ERROR_NONE || !display)
    {
      DALI_TIZEN_DLOG(DLOG_ERROR, DALI_LOG_FORMAT_PREFIX "tizen_core_wl_display_create failed: %d", DALI_LOG_FORMAT_PREFIX_ARGS, error);
      return;
    }

    error = tizen_core_wl_display_connect(display, nullptr);
    if(error != TIZEN_CORE_WL_ERROR_NONE)
    {
      DALI_TIZEN_DLOG(DLOG_ERROR, DALI_LOG_FORMAT_PREFIX "tizen_core_wl_display_connect failed: %d", DALI_LOG_FORMAT_PREFIX_ARGS, error);
      tizen_core_wl_display_destroy(display);
      return;
    }
    mTcoreDisplay = display;
    DALI_TIZEN_DLOG(DLOG_INFO, DALI_LOG_FORMAT_PREFIX "tizen-core-wl display created and connected: %p", DALI_LOG_FORMAT_PREFIX_ARGS, static_cast<void*>(mTcoreDisplay));

    tizen_core_event_h event = nullptr;
    if(tizen_core_wl_display_get_event(mTcoreDisplay, &event) == TIZEN_CORE_WL_ERROR_NONE && event)
    {
      tizen_core_wl_event_listener_h listener = nullptr;
      if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_SEAT_KEYREPEAT_CHANGED, OnKeyboardRepeatChanged, this, &listener) == TIZEN_CORE_WL_ERROR_NONE && listener)
      {
        mKeyboardRepeatListener = listener;
        mTcoreEvent             = event;
      }
    }
  }

  static void OnKeyboardRepeatChanged(void* event, tizen_core_wl_event_type_e event_type, void* user_data)
  {
    if(Dali::Adaptor::IsAvailable())
    {
      static_cast<WindowSystemTcoreWl*>(user_data)->mKeyboardRepeatSettingsChangedSignal.Emit();
    }
  }

  int32_t                              mScreenWidth{0};
  int32_t                              mScreenHeight{0};
  std::vector<Dali::ScreenInformation> mScreenList;
  tizen_core_wl_display_h              mTcoreDisplay{nullptr};
  tizen_core_event_h                   mTcoreEvent{nullptr};
  tizen_core_wl_event_listener_h       mKeyboardRepeatListener{nullptr};
  std::vector<TcoreDisplayObserver*>   mDisplayObservers;
  bool                                 mTcoreInitialized{false};
};

// The lifetime is managed explicitly by Initialize() / Shutdown().
WindowSystemTcoreWl* gWindowSystem{nullptr};
bool                 gShutdown{false}; ///< Set by Shutdown(), cleared by Initialize().

WindowSystemTcoreWl& GetImpl()
{
  if(!gWindowSystem)
  {
    gWindowSystem = new WindowSystemTcoreWl();
  }
  return *gWindowSystem;
}

} // unnamed namespace

void Initialize()
{
  gShutdown = false;
  GetImpl(); // triggers singleton construction
}

void Shutdown()
{
  delete gWindowSystem;
  gWindowSystem = nullptr;
  gShutdown     = true;
}

bool GetKeyCodeFromKeymap(const char* keyName, uint32_t& keyCode)
{
  return !gShutdown && gWindowSystem && gWindowSystem->GetKeyCodeFromKeymap(keyName, keyCode);
}

tizen_core_wl_display_h GetTcoreDisplay()
{
  if(gShutdown)
  {
    // The display went with the window system; do not create another one during teardown.
    DALI_LOG_ERROR("WindowSystem display is used after Shutdown()\n");
    return nullptr;
  }
  return GetImpl().GetTcoreDisplay();
}

void AddTcoreDisplayObserver(TcoreDisplayObserver& observer)
{
  if(gShutdown)
  {
    // The display is already gone; there is nothing left to tell the observer about.
    return;
  }
  GetImpl().AddDisplayObserver(observer);
}

void RemoveTcoreDisplayObserver(TcoreDisplayObserver& observer)
{
  // After Shutdown() there is no window system: the observers were notified and dropped by then.
  if(gWindowSystem)
  {
    gWindowSystem->RemoveDisplayObserver(observer);
  }
}

WindowSystemBase* GetWindowSystem()
{
  if(gShutdown)
  {
    // Do not create the window system again; that would re-initialize tizen core during teardown.
    DALI_LOG_ERROR("WindowSystem is used after Shutdown()\n");
    return nullptr;
  }
  return &GetImpl();
}

} // namespace WindowSystem

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE
