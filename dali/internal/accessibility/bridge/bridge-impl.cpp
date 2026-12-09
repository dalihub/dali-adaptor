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

// EXTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <dali/integration-api/string-utils.h>
#include <dali/public-api/actors/layer.h>
#include <iostream>
#include <locale>
#include <unordered_map>

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/actor-accessible.h>
#include <dali/devel-api/adaptor-framework/environment-variable.h>
#include <dali/devel-api/atspi-interfaces/accessible.h>
#include <dali/internal/accessibility/bridge/accessibility-common.h>
#include <dali/internal/accessibility/bridge/bridge-accessible.h>
#include <dali/internal/accessibility/bridge/bridge-action.h>
#include <dali/internal/accessibility/bridge/bridge-application.h>
#include <dali/internal/accessibility/bridge/bridge-collection.h>
#include <dali/internal/accessibility/bridge/bridge-component.h>
#include <dali/internal/accessibility/bridge/bridge-editable-text.h>
#include <dali/internal/accessibility/bridge/bridge-hyperlink.h>
#include <dali/internal/accessibility/bridge/bridge-hypertext.h>
#include <dali/internal/accessibility/bridge/bridge-object.h>
#include <dali/internal/accessibility/bridge/bridge-selection.h>
#include <dali/internal/accessibility/bridge/bridge-socket.h>
#include <dali/internal/accessibility/bridge/bridge-text.h>
#include <dali/internal/accessibility/bridge/bridge-value.h>
#include <dali/internal/accessibility/bridge/dummy/dummy-atspi.h>
#include <dali/internal/adaptor/common/adaptor-impl.h>
#include <dali/internal/system/common/environment-variables.h>
#include <dali/public-api/common/shared-ptr.h>

using namespace Dali::Accessibility;
using Dali::Integration::Accessibility::Bridge;

namespace // unnamed namespace
{
const int RETRY_INTERVAL = 1000;

/**
 * @brief Bit flags carried in detail1 of the AT-SPI "window:activate" signal.
 *
 * These values are part of the Tizen AT-SPI protocol, so they must stay in sync with
 * at-spi2-core (registryd/registry.h) and EFL (elm_atspi_bridge.c).
 */
enum WindowActivateInfo
{
  WINDOW_ACTIVATE_INFO_DEFAULT_LABEL_ENABLED                = 0,
  WINDOW_ACTIVATE_INFO_DEFAULT_LABEL_ENABLED_WITHOUT_WINDOW = 1 << 0,
  WINDOW_ACTIVATE_INFO_DEFAULT_LABEL_DISABLED               = 1 << 1,
  WINDOW_ACTIVATE_INFO_KEYBOARD                             = 1 << 2,
};

/**
 * @brief Builds the detail1 value to send along with a "window:activate" signal.
 *
 * A window whose role is INPUT_METHOD_WINDOW is flagged as a keyboard window, so that
 * at-spi2-core keeps it out of GetActiveWindow and the screen-reader excludes it from
 * its window stack instead of switching the reading context to it.
 *
 * @param[in] windowAccessible The accessible object of the activated window
 * @return The detail1 value
 */
unsigned int GetWindowActivateInfo(const Dali::Accessibility::Accessible* windowAccessible)
{
  unsigned int info = WINDOW_ACTIVATE_INFO_DEFAULT_LABEL_ENABLED;

  if(windowAccessible->GetRole() == Dali::Integration::Accessibility::Role::INPUT_METHOD_WINDOW)
  {
    info |= WINDOW_ACTIVATE_INFO_KEYBOARD;
  }

  return info;
}
} // unnamed namespace

/**
 * @brief The BridgeImpl class is to implement some Bridge functions.
 */
class BridgeImpl : public virtual BridgeBase,
                   public BridgeAccessible,
                   public BridgeObject,
                   public BridgeComponent,
                   public BridgeCollection,
                   public BridgeAction,
                   public BridgeValue,
                   public BridgeText,
                   public BridgeEditableText,
                   public BridgeSelection,
                   public BridgeApplication,
                   public BridgeHypertext,
                   public BridgeHyperlink,
                   public BridgeSocket
{
  DBus::DBusClient                                              mAccessibilityStatusClient{};
  DBus::DBusClient                                              mRegistryClient{};
  DBus::DBusClient                                              mDirectReadingClient{};
  bool                                                          mIsScreenReaderEnabled{false};
  bool                                                          mIsEnabled{false};
  bool                                                          mIsApplicationRunning{false};
  std::unordered_map<int32_t, std::function<void(std::string)>> mDirectReadingCallbacks{};
  Dali::CallbackBase*                                           mIdleCallback{};
  Dali::Timer                                                   mInitializeTimer;
  Dali::Timer                                                   mReadIsEnabledTimer;
  Dali::Timer                                                   mReadScreenReaderEnabledTimer;
  Dali::Timer                                                   mForceUpTimer;
  std::string                                                   mPreferredBusName;
  std::map<uint32_t, Dali::SharedPtr<Accessible>>               mAccessibles; // Actor.ID to Accessible map

public:
  BridgeImpl() = default;
  ~BridgeImpl()
  {
    mBridgeTerminated = true;
    try
    {
      TerminateInternal();
    }
    catch(...)
    {
      // Do nothing.
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::AddAccessible()
   */
  bool AddAccessible(uint32_t actorId, Dali::SharedPtr<Accessible> accessible) override
  {
    mAccessibles[actorId] = std::move(accessible);
    return true;
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::RemoveAccessible()
   */
  void RemoveAccessible(uint32_t actorId) override
  {
    mAccessibles.erase(actorId);
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::GetAccessible()
   */
  Dali::SharedPtr<Accessible> GetAccessible(Dali::Actor actor) const override
  {
    uint32_t actorId = actor.GetProperty<int>(Dali::Actor::Property::ID);
    auto     iter    = mAccessibles.find(actorId);
    return iter != mAccessibles.end() ? iter->second : Dali::SharedPtr<Accessible>();
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::GetAccessible()
   */
  Dali::SharedPtr<Accessible> GetAccessible(const std::string& path) const override
  {
    try
    {
      uint32_t actorId = static_cast<uint32_t>(std::stoi(path));
      auto     iter    = mAccessibles.find(actorId);
      return iter != mAccessibles.end() ? iter->second : Dali::SharedPtr<Accessible>();
    }
    catch(const std::invalid_argument& ia)
    {
      // Handle invalid argument (e.g., non-numeric characters in the string)
      throw std::runtime_error("Invalid argument: string is not a valid integer");
    }
    catch(const std::out_of_range& oor)
    {
      // Handle out of Dali::Devel::Accessibility::Range (e.g., the number is too large for uint32_t)
      throw std::runtime_error("Out of Dali::Devel::Accessibility::Range: number is too large for uint32_t");
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::ShouldIncludeHidden()
   */
  bool ShouldIncludeHidden() const override
  {
    if(auto application = mApplication->GetFeature<Application>())
    {
      return application->GetIncludeHidden();
    }
    return false;
  }

  void NotifyIncludeHiddenChanged() override
  {
    for(auto& iter : mAccessibles)
    {
      auto& accessible = iter.second;
      if(accessible->IsHidden())
      {
        auto* parent = dynamic_cast<ActorAccessible*>(accessible->GetParent());
        if(parent)
        {
          parent->OnChildrenChanged();
        }
      }
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::EmitKeyEvent()
   */
  bool EmitKeyEvent(Dali::KeyEvent keyEvent, std::function<void(Dali::KeyEvent, bool)> callback) override
  {
    using ArgumentTypes = std::tuple<uint32_t, int32_t, int32_t, int32_t, int32_t, std::string, bool>;

    static const char* methodName = "NotifyListenersSync";

    if(!IsUp())
    {
      return false;
    }

    uint32_t keyType   = (keyEvent.GetState() == Dali::KeyEvent::DOWN ? 0U : 1U);
    auto     timeStamp = static_cast<std::int32_t>(keyEvent.GetTime());
    bool     isText    = !keyEvent.GetKeyString().Empty();

    ArgumentTypes arguments(keyType, 0, keyEvent.GetKeyCode(), 0, timeStamp, Dali::Integration::ToStdString(keyEvent.GetKeyName()), isText);

    auto functor = [keyEvent = std::move(keyEvent), callback = std::move(callback)](DBus::ValueOrError<bool> reply)
    {
      bool consumed = false;

      if(!reply)
      {
        DALI_LOG_ERROR("%s call failed: %s", methodName, reply.getError().message.c_str());
      }
      else
      {
        consumed = std::get<0>(reply.getValues());
      }

      callback(std::move(keyEvent), consumed);
    };

    mRegistryClient.method<bool(ArgumentTypes)>(methodName).asyncCall(std::move(functor), arguments);

    return true;
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::Pause()
   */
  void Pause() override
  {
    if(!IsUp())
    {
      return;
    }

    mDirectReadingClient.method<DBus::ValueOrError<void>(bool)>("PauseResume").asyncCall([](DBus::ValueOrError<void> msg)
    {
      if(!msg)
      {
        LOG() << "Direct reading command failed (" << msg.getError().message << ")\n";
      }
    }, true);
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::Resume()
   */
  void Resume() override
  {
    if(!IsUp())
    {
      return;
    }

    mDirectReadingClient.method<DBus::ValueOrError<void>(bool)>("PauseResume").asyncCall([](DBus::ValueOrError<void> msg)
    {
      if(!msg)
      {
        LOG() << "Direct reading command failed (" << msg.getError().message << ")\n";
      }
    }, false);
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::StopReading()
   */
  void StopReading(bool alsoNonDiscardable) override
  {
    if(!IsUp())
    {
      return;
    }

    mDirectReadingClient.method<DBus::ValueOrError<void>(bool)>("StopReading").asyncCall([](DBus::ValueOrError<void> msg)
    {
      if(!msg)
      {
        LOG() << "Direct reading command failed (" << msg.getError().message << ")\n";
      }
    }, alsoNonDiscardable);
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::Say()
   */
  void Say(const std::string& text, bool discardable, std::function<void(std::string)> callback) override
  {
    if(!IsUp())
    {
      return;
    }

    mDirectReadingClient.method<DBus::ValueOrError<std::string, bool, int32_t>(std::string, bool)>("ReadCommand").asyncCall([this, callback](DBus::ValueOrError<std::string, bool, int32_t> msg)
    {
      if(!msg)
      {
        LOG() << "Direct reading command failed (" << msg.getError().message << ")\n";
      }
      else if(callback)
      {
        mDirectReadingCallbacks.emplace(std::get<2>(msg), callback);
      }
    }, text, discardable);
  }

  void ClearCurrentHighlight()
  {
    auto data = mData;
    if(!data || !data->mCurrentlyHighlightedActor)
    {
      return;
    }

    auto highlightedActor = data->mCurrentlyHighlightedActor;
    auto highlight        = data->mHighlightActor;
    // The accessible can clear a highlight hosted outside the focused actor.
    auto accessible = GetAccessible(highlightedActor);
    if((!accessible || !accessible->ClearHighlight()) && highlight)
    {
      highlight.Unparent();
    }
    data->mCurrentlyHighlightedActor = {};
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::ForceDown()
   */
  void ForceDown() override
  {
    ClearCurrentHighlight();
    if(mData)
    {
      mData->mHighlightActor = {};

      mDisabledSignal.Emit();
      UnembedSocket(mApplication->GetAddress(), {AtspiDbusNameRegistry, "root"});
      ReleaseBusName(mPreferredBusName);
    }

    BridgeAccessible::ForceDown();
    mRegistryClient      = {};
    mDirectReadingClient = {};
    mDirectReadingCallbacks.clear();
    mApplication->mChildren.clear();
    ClearTimer();

    for(auto& [key, obj] : mAccessibles)
    {
      if(auto actorAccessible = Dali::DynamicPointerCast<ActorAccessible>(obj))
      {
        actorAccessible->ClearCache();
      }
    }
  }

  void ClearTimer()
  {
    if(mInitializeTimer)
    {
      mInitializeTimer.Stop();
      mInitializeTimer.Reset();
    }

    if(mReadIsEnabledTimer)
    {
      mReadIsEnabledTimer.Stop();
      mReadIsEnabledTimer.Reset();
    }

    if(mReadScreenReaderEnabledTimer)
    {
      mReadScreenReaderEnabledTimer.Stop();
      mReadScreenReaderEnabledTimer.Reset();
    }

    if(mForceUpTimer)
    {
      mForceUpTimer.Stop();
      mForceUpTimer.Reset();
    }
  }
  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::Terminate()
   */
  void Terminate() override
  {
    TerminateInternal();
  }

  // Seperated method that we can call at constructor/destructor (to avoid pure virtual method exception)
  void TerminateInternal()
  {
    if(DALI_UNLIKELY(mTerminateFunctionCalled))
    {
      // Skip terminate function if it called twice.
      return;
    }
    mTerminateFunctionCalled = true;

    ClearCurrentHighlight();
    if(mData)
    {
      // The ~Window() after this Dali::Devel::Accessibility::Point cannot emit DESTROY, because Bridge is not available. So emit DESTROY here.
      for(auto windowAccessible : mApplication->mChildren)
      {
        BridgeObject::Emit(windowAccessible, Dali::Devel::Accessibility::WindowEvent::DESTROY);
      }
      mData->mHighlightActor = {};
    }
    mAccessibles.clear();
    ForceDown();
    if((nullptr != mIdleCallback) && Dali::Adaptor::IsAvailable())
    {
      Dali::Adaptor::Get().RemoveIdle(mIdleCallback);
    }
    mIdleCallback              = nullptr;
    mAccessibilityStatusClient = {};
    mDbusServer                = {};
    mConnectionPtr             = {};
  }

  bool ForceUpTimerCallback()
  {
    if(ForceUp() != ForceUpResult::FAILED)
    {
      return false;
    }
    return true;
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::ForceUp()
   */
  ForceUpResult ForceUp() override
  {
    auto forceUpResult = BridgeAccessible::ForceUp();
    if(forceUpResult == ForceUpResult::ALREADY_UP)
    {
      return forceUpResult;
    }
    else if(forceUpResult == ForceUpResult::FAILED)
    {
      if(!mForceUpTimer)
      {
        mForceUpTimer = Dali::Timer::New(RETRY_INTERVAL);
        mForceUpTimer.TickSignal().Connect(this, &BridgeImpl::ForceUpTimerCallback);
        mForceUpTimer.Start();
      }
      return forceUpResult;
    }

    BridgeObject::RegisterInterfaces();
    BridgeAccessible::RegisterInterfaces();
    BridgeComponent::RegisterInterfaces();
    BridgeCollection::RegisterInterfaces();
    BridgeAction::RegisterInterfaces();
    BridgeValue::RegisterInterfaces();
    BridgeText::RegisterInterfaces();
    BridgeEditableText::RegisterInterfaces();
    BridgeSelection::RegisterInterfaces();
    BridgeApplication::RegisterInterfaces();
    BridgeHypertext::RegisterInterfaces();
    BridgeHyperlink::RegisterInterfaces();
    BridgeSocket::RegisterInterfaces();

    mRegistryClient      = {AtspiDbusNameRegistry, AtspiDbusPathDec, Accessible::GetInterfaceName(Dali::Integration::Accessibility::AccessibilityInterface::DEVICE_EVENT_CONTROLLER), mConnectionPtr};
    mDirectReadingClient = DBus::DBusClient{DirectReadingDBusName, DirectReadingDBusPath, DirectReadingDBusInterface, mConnectionPtr};

    mDirectReadingClient.addSignal<void(int32_t, std::string)>("ReadingStateChanged", [this](int32_t id, std::string readingState)
    {
      auto it = mDirectReadingCallbacks.find(id);
      if(it != mDirectReadingCallbacks.end())
      {
        it->second(readingState);
        if(readingState != "ReadingPaused" && readingState != "ReadingResumed" && readingState != "ReadingStarted")
        {
          mDirectReadingCallbacks.erase(it);
        }
      }
    });

    RequestBusName(mPreferredBusName);

    auto parentAddress = EmbedSocket(mApplication->GetAddress(), {AtspiDbusNameRegistry, "root"});
    if(auto proxyAccessible = dynamic_cast<ProxyAccessible*>(mApplication->GetParent()))
    {
      proxyAccessible->SetAddress(std::move(parentAddress));
    }
    mEnabledSignal.Emit();

    return ForceUpResult::JUST_STARTED;
  }

  /**
   * @brief Sends a signal to dbus that the window is created.
   *
   * @param[in] window The window to be created
   * @see BridgeObject::Emit()
   */
  void EmitCreated(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->Emit(Dali::Devel::Accessibility::WindowEvent::CREATE, 0);
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is shown.
   *
   * @param[in] window The window to be shown
   * @see Accessible::EmitShowing() and BridgeObject::EmitStateChanged()
   */
  void EmitShown(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->EmitShowing(true);
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is hidden.
   *
   * @param[in] window The window to be hidden
   * @see Accessible::EmitShowing() and BridgeObject::EmitStateChanged()
   */
  void EmitHidden(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->EmitShowing(false);
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is activated.
   *
   * @param[in] window The window to be activated
   * @see BridgeObject::Emit()
   */
  void EmitActivate(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->Emit(Dali::Devel::Accessibility::WindowEvent::ACTIVATE, GetWindowActivateInfo(windowAccessible));
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is deactivated.
   *
   * @param[in] window The window to be deactivated
   * @see BridgeObject::Emit()
   */
  void EmitDeactivate(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->Emit(Dali::Devel::Accessibility::WindowEvent::DEACTIVATE, 0);
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is minimized.
   *
   * @param[in] window The window to be minimized
   * @see BridgeObject::Emit()
   */
  void EmitMinimize(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->Emit(Dali::Devel::Accessibility::WindowEvent::MINIMIZE, 0);
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is restored.
   *
   * @param[in] window The window to be restored
   * @param[in] detail Restored window state
   * @see BridgeObject::Emit()
   */
  void EmitRestore(Dali::Window window, Dali::Devel::Accessibility::WindowRestoreType detail)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->Emit(Dali::Devel::Accessibility::WindowEvent::RESTORE, static_cast<unsigned int>(detail));
    }
  }

  /**
   * @brief Sends a signal to dbus that the window is maximized.
   *
   * @param[in] window The window to be maximized
   * @see BridgeObject::Emit()
   */
  void EmitMaximize(Dali::Window window)
  {
    auto windowAccessible = mApplication->GetWindowAccessible(window);
    if(windowAccessible)
    {
      windowAccessible->Emit(Dali::Devel::Accessibility::WindowEvent::MAXIMIZE, 0);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowCreated()
   */
  void WindowCreated(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitCreated(window);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowShown()
   */
  void WindowShown(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitShown(window);

      // An IME window is never focused, so WindowFocused() would never emit "window:activate"
      // for it. Emit it on show instead, so that at-spi2-core and the screen-reader get told a
      // keyboard window appeared. This mirrors what EFL does in _elm_win_atspi().
      auto windowAccessible = mApplication->GetWindowAccessible(window);
      if(windowAccessible && windowAccessible->GetRole() == Dali::Integration::Accessibility::Role::INPUT_METHOD_WINDOW)
      {
        EmitActivate(window);
      }
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowHidden()
   */
  void WindowHidden(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitHidden(window);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowFocused()
   */
  void WindowFocused(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitActivate(window);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowUnfocused()
   */
  void WindowUnfocused(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitDeactivate(window);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowMinimized()
   */
  void WindowMinimized(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitMinimize(window);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowRestored()
   */
  void WindowRestored(Dali::Window window, Dali::Devel::Accessibility::WindowRestoreType detail) override
  {
    if(IsUp())
    {
      EmitRestore(window, detail);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::WindowMaximized()
   */
  void WindowMaximized(Dali::Window window) override
  {
    if(IsUp())
    {
      EmitMaximize(window);
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::ApplicationPaused()
   */
  void ApplicationPaused() override
  {
    mIsApplicationRunning = false;
    SwitchBridge();
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::ApplicationResumed()
   */
  void ApplicationResumed() override
  {
    mIsApplicationRunning = true;
    SwitchBridge();
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::SuppressScreenReader()
   */
  void SuppressScreenReader(bool suppress) override
  {
    if(mIsScreenReaderSuppressed == suppress)
    {
      return;
    }
    mIsScreenReaderSuppressed = suppress;
    if(suppress && mIsScreenReaderEnabled)
    {
      ClearCurrentHighlight();
    }
    ReadScreenReaderEnabledProperty();
  }

  void SwitchBridge()
  {
    if(DALI_UNLIKELY(mTerminateFunctionCalled))
    {
      // fast-out for terminate case.
      return;
    }

    //If DBusClient is not ready, don't remove initialize timer.
    if(mInitializeTimer && mInitializeTimer.IsRunning())
    {
      return;
    }

    bool isScreenReaderEnabled = mIsScreenReaderEnabled && !mIsScreenReaderSuppressed;

    if((isScreenReaderEnabled || mIsEnabled) && mIsApplicationRunning)
    {
      ForceUp();
    }
    else
    {
      ForceDown();
    }
  }

  bool ReadIsEnabledTimerCallback()
  {
    ReadIsEnabledProperty();
    return false;
  }

  void ReadIsEnabledProperty()
  {
    mAccessibilityStatusClient.property<bool>("IsEnabled").asyncGet([this](DBus::ValueOrError<bool> msg)
    {
      if(DALI_UNLIKELY(mTerminateFunctionCalled))
      {
        // fast-out for terminate case.
        return;
      }

      if(!msg)
      {
        DALI_LOG_ERROR("Get IsEnabled property error: %s\n", msg.getError().message.c_str());
        if(msg.getError().errorType == DBus::ErrorType::INVALID_REPLY)
        {
          if(!mReadIsEnabledTimer)
          {
            mReadIsEnabledTimer = Dali::Timer::New(RETRY_INTERVAL);
            mReadIsEnabledTimer.TickSignal().Connect(this, &BridgeImpl::ReadIsEnabledTimerCallback);
          }
          mReadIsEnabledTimer.Start();
        }
        return;
      }

      if(mReadIsEnabledTimer)
      {
        mReadIsEnabledTimer.Stop();
        mReadIsEnabledTimer.Reset();
      }

      UpdateIsEnabled(std::get<0>(msg));
      SwitchBridge();
    });
  }

  void ListenIsEnabledProperty()
  {
    mAccessibilityStatusClient.addPropertyChangedEvent<bool>("IsEnabled", [this](bool res)
    {
      UpdateIsEnabled(res);
      SwitchBridge();
    });
  }

  void UpdateIsEnabled(bool enabled)
  {
    if(mIsEnabled && !enabled)
    {
      // ClearHighlight() requires the accessibility integration to still be up.
      ClearCurrentHighlight();
    }
    mIsEnabled = enabled;
  }

  bool ReadScreenReaderEnabledTimerCallback()
  {
    ReadScreenReaderEnabledProperty();
    return false;
  }

  void ReadScreenReaderEnabledProperty()
  {
    // can be true because of SuppressScreenReader before init
    if(!mAccessibilityStatusClient)
    {
      return;
    }

    mAccessibilityStatusClient.property<bool>("ScreenReaderEnabled").asyncGet([this](DBus::ValueOrError<bool> msg)
    {
      if(DALI_UNLIKELY(mTerminateFunctionCalled))
      {
        // fast-out for terminate case.
        return;
      }

      if(!msg)
      {
        DALI_LOG_ERROR("Get ScreenReaderEnabled property error: %s\n", msg.getError().message.c_str());
        if(msg.getError().errorType == DBus::ErrorType::INVALID_REPLY)
        {
          if(!mReadScreenReaderEnabledTimer)
          {
            mReadScreenReaderEnabledTimer = Dali::Timer::New(RETRY_INTERVAL);
            mReadScreenReaderEnabledTimer.TickSignal().Connect(this, &BridgeImpl::ReadScreenReaderEnabledTimerCallback);
          }
          mReadScreenReaderEnabledTimer.Start();
        }
        return;
      }

      if(mReadScreenReaderEnabledTimer)
      {
        mReadScreenReaderEnabledTimer.Stop();
        mReadScreenReaderEnabledTimer.Reset();
      }

      UpdateScreenReaderEnabled(std::get<0>(msg));
      SwitchBridge();
    });
  }

  void UpdateScreenReaderEnabled(bool enabled)
  {
    const bool wasEnabled = mIsScreenReaderEnabled;
    mIsScreenReaderEnabled = enabled;
    if(wasEnabled && !enabled)
    {
      // Other accessibility clients can keep the bridge running.
      ClearCurrentHighlight();
    }
  }

  void EmitScreenReaderEnabledSignal()
  {
    if(mIsScreenReaderEnabled)
    {
      mScreenReaderEnabledSignal.Emit();
    }
    else
    {
      mScreenReaderDisabledSignal.Emit();
    }
  }

  void ListenScreenReaderEnabledProperty()
  {
    mAccessibilityStatusClient.addPropertyChangedEvent<bool>("ScreenReaderEnabled", [this](bool res)
    {
      UpdateScreenReaderEnabled(res);
      EmitScreenReaderEnabledSignal();
      SwitchBridge();
    });
  }

  void ReadAndListenProperties()
  {
    ListenIsEnabledProperty();
    ListenScreenReaderEnabledProperty();

    if(!mAccessibilityStatusClient.propertyChangedEventsIncludeInitialValue())
    {
      ReadIsEnabledProperty();
      ReadScreenReaderEnabledProperty();
    }
  }

  bool InitializeAccessibilityStatusClient()
  {
    mAccessibilityStatusClient = DBus::DBusClient{A11yDbusName, A11yDbusPath, A11yDbusStatusInterface, DBus::ConnectionType::SESSION};

    if(!mAccessibilityStatusClient)
    {
      DALI_LOG_ERROR("Accessibility Status DbusClient is not ready\n");
      return false;
    }

    return true;
  }

  bool InitializeTimerCallback()
  {
    if(InitializeAccessibilityStatusClient())
    {
      ReadAndListenProperties();
      return false;
    }
    return true;
  }

  bool OnIdleSignal()
  {
    if(InitializeAccessibilityStatusClient())
    {
      ReadAndListenProperties();
      mIdleCallback = nullptr;
      return false;
    }

    if(!mInitializeTimer)
    {
      mInitializeTimer = Dali::Timer::New(RETRY_INTERVAL);
      mInitializeTimer.TickSignal().Connect(this, &BridgeImpl::InitializeTimerCallback);
    }
    mInitializeTimer.Start();

    mIdleCallback = nullptr;
    return false;
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::Initialize()
   */
  void Initialize() override
  {
    if(InitializeAccessibilityStatusClient())
    {
      ReadAndListenProperties();
      return;
    }

    // Initialize failed. Try it again on Idle
    if(Dali::Adaptor::IsAvailable())
    {
      Dali::Adaptor& adaptor = Dali::Adaptor::Get();
      if(nullptr == mIdleCallback)
      {
        mIdleCallback = MakeCallback(this, &BridgeImpl::OnIdleSignal);
        if(DALI_UNLIKELY(!adaptor.AddIdle(mIdleCallback, true)))
        {
          DALI_LOG_ERROR("Fail to add idle callback for bridge initialize. Call it synchronously.\n");
          OnIdleSignal();
        }
      }
    }
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::GetScreenReaderEnabled()
   */
  bool GetScreenReaderEnabled() override
  {
    return mIsScreenReaderEnabled;
  }

  /**
   * @copydoc Dali::Integration::Accessibility::Bridge::IsEnabled()
   */
  bool IsEnabled() override
  {
    return mIsEnabled;
  }

  Dali::Devel::Accessibility::Address EmbedSocket(const Dali::Devel::Accessibility::Address& plug, const Dali::Devel::Accessibility::Address& socket) override
  {
    auto client = CreateSocketClient(socket);
    auto reply  = client.method<Dali::Devel::Accessibility::Address(Dali::Devel::Accessibility::Address)>("Embed").call(plug);

    if(!reply)
    {
      DALI_LOG_ERROR("Failed to embed socket %s: %s", socket.ToString().c_str(), reply.getError().message.c_str());
      return {};
    }

    return std::get<0>(reply.getValues());
  }

  void UnembedSocket(const Dali::Devel::Accessibility::Address& plug, const Dali::Devel::Accessibility::Address& socket) override
  {
    auto client = CreateSocketClient(socket);

    client.method<void(Dali::Devel::Accessibility::Address)>("Unembed").asyncCall([](DBus::ValueOrError<void>) {}, plug);
  }

  void SetSocketOffset(ProxyAccessible* socket, std::int32_t x, std::int32_t y) override
  {
    AddCoalescableMessage(CoalescableMessages::SET_OFFSET, socket, 1.0f, [this, socket, x, y]()
    {
      auto client = CreateSocketClient(socket->GetAddress());

      client.method<void(std::int32_t, std::int32_t)>("SetOffset").asyncCall([](DBus::ValueOrError<void>) {}, x, y);
    });
  }

  void SetExtentsOffset(std::int32_t x, std::int32_t y) override
  {
    if(mData)
    {
      mData->mExtentsOffset = {x, y};
    }
  }

  void SetPreferredBusName(std::string_view preferredBusName) override
  {
    if(preferredBusName == mPreferredBusName)
    {
      return;
    }

    std::string oldPreferredBusName = std::move(mPreferredBusName);
    mPreferredBusName               = std::string{preferredBusName};

    if(IsUp())
    {
      ReleaseBusName(oldPreferredBusName);
      RequestBusName(mPreferredBusName);
    }
    // else: request/release will be handled by ForceUp/ForceDown, respectively
  }

private:
  DBus::DBusClient CreateSocketClient(const Dali::Devel::Accessibility::Address& socket)
  {
    return {socket.GetBus(), ATSPI_PREFIX_PATH + socket.GetPath(), Accessible::GetInterfaceName(Dali::Integration::Accessibility::AccessibilityInterface::SOCKET), mConnectionPtr};
  }

  void RequestBusName(const std::string& busName)
  {
    if(busName.empty())
    {
      return;
    }

    DBus::requestBusName(mConnectionPtr, busName);
  }

  void ReleaseBusName(const std::string& busName)
  {
    if(busName.empty())
    {
      return;
    }

    DBus::releaseBusName(mConnectionPtr, busName);
  }

  bool mTerminateFunctionCalled{false};
}; // BridgeImpl

namespace // unnamed namespace
{
static bool INITIALIZED_BRIDGE = false;

/**
 * @brief Creates BridgeImpl instance.
 *
 * @return The BridgeImpl instance
 * @note This method is to check environment variable first. If ATSPI is disable using env, it returns dummy bridge instance.
 */
Dali::SharedPtr<Bridge> CreateBridge()
{
  INITIALIZED_BRIDGE = true;

  try
  {
    /* check environment variable first */
    const char* envAtspiDisabled = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_DISABLE_ATSPI);
    if(envAtspiDisabled && std::atoi(envAtspiDisabled) != 0)
    {
      DALI_LOG_DEBUG_INFO("AT-SPI Disabled. Return dummy instance\n");
      return Dali::Accessibility::DummyBridge::GetInstance();
    }

    return Dali::MakeShared<BridgeImpl>();
  }
  catch(const std::exception&)
  {
    DALI_LOG_ERROR("Failed to initialize AT-SPI bridge");
    return Dali::Accessibility::DummyBridge::GetInstance();
  }
}

} // unnamed namespace

// Dali::Integration::Accessibility::Bridge class implementation

Dali::SharedPtr<Bridge> Bridge::GetCurrentBridge()
{
  static Dali::SharedPtr<Bridge> bridge;

  // Guard rare case that call this API after Bridge destructor.
  // (Since static bridge didn't be nullptr at static variables destroy case.)
  if(DALI_UNLIKELY(Dali::Integration::Accessibility::Bridge::IsTerminated()))
  {
    DALI_LOG_ERROR("Bridge destroyed! It is static destructor case. So their is no valid bridge anymore. Return nullptr instead\n");
    return Dali::SharedPtr<Bridge>();
  }

  if(bridge)
  {
    return bridge;
  }
  else if(mAutoInitState == AutoInitState::ENABLED)
  {
    bridge = CreateBridge();

    /* check environment variable for suppressing screen-reader */
    const char* envSuppressScreenReader = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_SUPPRESS_SCREEN_READER);
    if(envSuppressScreenReader && std::atoi(envSuppressScreenReader) != 0)
    {
      bridge->SuppressScreenReader(true);
    }

    return bridge;
  }
  DALI_LOG_DEBUG_INFO("Bridge::DisableAutoInit() called. Return dummy instance\n");

  return Dali::Accessibility::DummyBridge::GetInstance();
}

void Bridge::DisableAutoInit()
{
  if(INITIALIZED_BRIDGE)
  {
    DALI_LOG_ERROR("Bridge::DisableAutoInit() called after bridge auto-initialization");
  }

  mAutoInitState = AutoInitState::DISABLED;
}

void Bridge::EnableAutoInit()
{
  mAutoInitState = AutoInitState::ENABLED;

  if(INITIALIZED_BRIDGE)
  {
    return;
  }

  auto windows = Dali::Adaptor::Get().GetWindows();
  if(windows.empty())
  {
    DALI_LOG_ERROR("Accessibility bridge auto-init failed: no default window\n");
    return;
  }

  auto window          = windows[0];
  auto rootLayer       = window.GetRootLayer(); // A root layer of the default window.
  auto applicationName = Dali::Internal::Adaptor::Adaptor::GetApplicationPackageName();

  auto bridge = Bridge::GetCurrentBridge();
  if(DALI_LIKELY(bridge))
  {
    if(auto accessible = Accessibility::Accessible::Get(rootLayer))
    {
      bridge->AddTopLevelWindow(accessible);
    }
    bridge->SetApplicationName(applicationName);
    bridge->Initialize();

    if(window && window.IsVisible())
    {
      bridge->WindowShown(window);
    }
  }
}

std::string Bridge::MakeBusNameForWidget(std::string_view widgetInstanceId, int widgetProcessId)
{
  // The bus name should consist of dot-separated alphanumeric elements, e.g. "com.example.BusName123".
  // Allowed characters in each element: "[A-Z][a-z][0-9]_-", but no element may start with a digit.

  static const char prefix[]   = "elm.atspi.proxy.socket-";
  static const char underscore = '_';

  std::stringstream tmp;
  tmp.imbue(std::locale::classic());

  tmp << prefix;

  for(char ch : widgetInstanceId)
  {
    tmp << (!std::isalnum(ch) && ch != '_' && ch != '-' && ch != '.' ? underscore : ch);
  }

  tmp << '-' << widgetProcessId;

  return tmp.str();
}
