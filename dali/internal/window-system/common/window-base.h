#ifndef DALI_INTERNAL_WINDOWSYSTEM_COMMON_WINDOW_BASE_H
#define DALI_INTERNAL_WINDOWSYSTEM_COMMON_WINDOW_BASE_H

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
#include <dali/integration-api/events/key-event-integ.h>
#include <dali/integration-api/events/point.h>
#include <dali/integration-api/events/wheel-event-integ.h>
#include <cstdint>
#include <string>
#include <vector>

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/window-devel.h>
#include <dali/internal/window-system/common/damage-observer.h>
#include <dali/internal/window-system/common/mouse-input-state.h>
#include <dali/internal/window-system/common/rotation-event.h>
#include <dali/public-api/adaptor-framework/key-grab.h>
#include <dali/public-api/adaptor-framework/mouse-in-out-event.h>
#include <dali/public-api/adaptor-framework/style-change.h>
#include <dali/public-api/adaptor-framework/window-definitions.h>
#include <dali/public-api/adaptor-framework/window.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
/**
 * WindowBase interface
 *
 * Needs exporting as it's used by the GlWindow library
 */
class DALI_ADAPTOR_API WindowBase
{
public:
  /**
   * @brief Struct used to retrieve accessibility information
   */
  struct AccessibilityInfo
  {
    int gestureValue;
    int startX;
    int startY;
    int endX;
    int endY;
    int state;
    int eventTime;
  };

  // Window
  typedef Signal<void(bool)>                                                           IconifySignalType;
  typedef Signal<void(bool)>                                                           MaximizeSignalType;
  typedef Signal<void(bool)>                                                           FocusSignalType;
  typedef Signal<void(int)>                                                            OutputSignalType;
  typedef Signal<void()>                                                               DeleteSignalType;
  typedef Signal<void(const DamageArea&)>                                              DamageSignalType;
  typedef Signal<void(const RotationEvent&)>                                           RotationSignalType;
  typedef Signal<void(WindowEffectState, WindowEffectType)>                            TransitionEffectEventSignalType;
  typedef Signal<void()>                                                               WindowRedrawRequestSignalType;
  typedef Signal<void(Dali::PositionSize&)>                                            UpdatePositionSizeType;
  typedef Signal<void(const std::string&, const std::string&, const Property::Array&)> AuxiliaryMessageSignalType;
  typedef Signal<void(const Dali::MouseInOutEvent&)>                                   MouseInOutEventSignalType;
  typedef Signal<void(const Dali::DevelWindow::MouseRelativeEvent&)>                   MouseRelativeEventSignalType;
  typedef Signal<void(Dali::Int32Pair&)>                                               MoveCompletedSignalType;
  typedef Signal<void(Dali::Int32Pair&)>                                               ResizeCompletedSignalType;
  typedef Signal<void(const Dali::WindowInsetsInfo&)>                                  InsetsChangedSignalType; // WindowBase는 Window를 모르므로 insets info만 전달
  typedef Signal<void(const Dali::Int32Pair&, bool, bool)>                             PointerConstraintsSignalType;

  // Input events
  typedef Signal<void(Integration::Point&, uint32_t)> TouchEventSignalType;
  typedef Signal<void()>                              MouseFrameEventSignalType;
  typedef Signal<void(Integration::WheelEvent&)>      WheelEventSignalType;
  typedef Signal<void(Integration::KeyEvent&)>        KeyEventSignalType;

  // Clipboard
  typedef Signal<void(void*)> SelectionSignalType;

  // Accessibility
  typedef Signal<void(StyleChange::Type)> StyleSignalType;

  /**
   * @brief Default constructor
   */
  WindowBase();

  /**
   * @brief Destructor
   */
  virtual ~WindowBase();

  /**
   * @copydoc Dali::DevelWindow::SetMouseInputEnabled()
   */
  bool SetMouseInputEnabled(bool enabled);

  /**
   * @copydoc Dali::DevelWindow::IsMouseInputEnabled()
   */
  bool IsMouseInputEnabled() const;

public:
  /**
   * @brief Get the native window handle
   * @return The native window handle
   */
  virtual Any GetNativeWindow() = 0;

  /**
   * @brief Get the native raw handle as void pointer
   * @return The native raw handle as void*, or nullptr if unavailable
   */
  virtual void* GetNativeRawHandle()
  {
    return nullptr;
  }

  /**
   * @brief Get the native window id
   * @return The native window id
   */
  virtual int GetNativeWindowId() = 0;

  /**
   * @brief Get the native window resource id assigned by window manager
   * @return The native window resource id
   */
  virtual std::string GetNativeWindowResourceId() = 0;

  /**
   * @brief Create the window
   */
  virtual Any CreateWindow(int width, int height) = 0;

  /**
   * @brief Returns whether the native window requires DirectComposition.
   *
   * @return True when DirectComposition is required
   */
  virtual bool RequiresDirectComposition() const
  {
    return false;
  }

  /**
   * @brief Returns whether the window's EGL surface requires an alpha channel
   * even when the window itself is opaque.
   *
   * @return True when the EGL surface requires an alpha channel
   */
  virtual bool RequiresSurfaceAlpha() const
  {
    return false;
  }

  /**
   * @brief Destroy the window
   */
  virtual void DestroyWindow() = 0;

  /**
   * @brief Set the window rotation
   */
  virtual void SetWindowRotation(int angle) = 0;

  /**
   * @brief Set the window buffer transform
   */
  virtual void SetWindowBufferTransform(int angle) = 0;

  /**
   * @brief Set the window transform
   */
  virtual void SetWindowTransform(int angle) = 0;

  /**
   * @brief Resize the window
   */
  virtual void ResizeWindow(Dali::PositionSize positionSize) = 0;

  /**
   * @brief Returns whether the window support rotation or not
   */
  virtual bool IsWindowRotationSupported() = 0;

  /**
   * @brief Move the window
   */
  virtual void Move(Dali::PositionSize positionSize) = 0;

  /**
   * @brief Resize the window
   */
  virtual void Resize(Dali::PositionSize positionSize) = 0;

  /**
   * @brief Move and resize the window
   */
  virtual void MoveResize(Dali::PositionSize positionSize) = 0;

  /**
   * @copydoc Dali::Window::SetLayout()
   */
  virtual void SetLayout(unsigned int numCols, unsigned int numRows, unsigned int column, unsigned int row, unsigned int colSpan, unsigned int rowSpan) = 0;

  /**
   * @copydoc Dali::Window::SetClass()
   */
  virtual void SetClass(const std::string& name, const std::string& className) = 0;

  /**
   * @copydoc Dali::Window::Raise()
   */
  virtual void Raise() = 0;

  /**
   * @copydoc Dali::Window::Lower()
   */
  virtual void Lower() = 0;

  /**
   * @copydoc Dali::Window::Activate()
   */
  virtual void Activate() = 0;

  /**
   * @copydoc Dali::Window::Maximize()
   */
  virtual void Maximize(bool maximize) = 0;

  /**
   * @copydoc Dali::Window::IsMaximized()
   */
  virtual bool IsMaximized() const = 0;

  /**
   * @copydoc Dali::Window::SetMaximumSize()
   */
  virtual void SetMaximumSize(Dali::Window::WindowSize size) = 0;

  /**
   * @copydoc Dali::Window::Minimize()
   */
  virtual void Minimize(bool minimize) = 0;

  /**
   * @copydoc Dali::Window::IsMinimized()
   */
  virtual bool IsMinimized() const = 0;

  /**
   * @copydoc Dali::Window::SetMinimumSize()
   */
  virtual void SetMinimumSize(Dali::Window::WindowSize size) = 0;

  /**
   * @copydoc Dali::DevelWindow::MaximizeWithRestoreSize()
   */
  virtual void MaximizeWithRestoreSize(bool maximize, Dali::Window::WindowSize size) = 0;

  /**
   * @copydoc Dali::Window::SetAvailableOrientations()
   */
  virtual void SetAvailableAnlges(const std::vector<int>& angles) = 0;

  /**
   * @copydoc Dali::Window::SetPreferredOrientation()
   */
  virtual void SetPreferredAngle(int angle) = 0;

  /**
   * @copydoc Dali::Window::SetAcceptFocus()
   */
  virtual void SetAcceptFocus(bool accept) = 0;

  /**
   * @copydoc Dali::Window::Show()
   */
  virtual void Show() = 0;

  /**
   * @copydoc Dali::Window::Hide()
   */
  virtual void Hide() = 0;

  /**
   * @copydoc Dali::Window::GetSupportedAuxiliaryHintCount()
   */
  virtual unsigned int GetSupportedAuxiliaryHintCount() const = 0;

  /**
   * @copydoc Dali::Window::GetSupportedAuxiliaryHint()
   */
  virtual std::string GetSupportedAuxiliaryHint(unsigned int index) const = 0;

  /**
   * @copydoc Dali::Window::AddAuxiliaryHint()
   */
  virtual unsigned int AddAuxiliaryHint(const std::string& hint, const std::string& value) = 0;

  /**
   * @copydoc Dali::Window::RemoveAuxiliaryHint()
   */
  virtual bool RemoveAuxiliaryHint(unsigned int id) = 0;

  /**
   * @copydoc Dali::Window::SetAuxiliaryHintValue()
   */
  virtual bool SetAuxiliaryHintValue(unsigned int id, const std::string& value) = 0;

  /**
   * @copydoc Dali::Window::GetAuxiliaryHintValue()
   */
  virtual std::string GetAuxiliaryHintValue(unsigned int id) const = 0;

  /**
   * @copydoc Dali::Window::GetAuxiliaryHintId()
   */
  virtual unsigned int GetAuxiliaryHintId(const std::string& hint) const = 0;

  /**
   * @copydoc Dali::Window::SetInputRegion()
   */
  virtual void SetInputRegion(const BoundsInteger& inputRegion) = 0;

  /**
   * @copydoc Dali::Window::SetType()
   */
  virtual void SetType(Dali::WindowType type) = 0;

  /**
   * @copydoc Dali::Window::GetType()
   */
  virtual Dali::WindowType GetType() const = 0;

  /**
   * @copydoc Dali::Window::SetNotificationLevel()
   */
  virtual Dali::WindowOperationResult SetNotificationLevel(Dali::WindowNotificationLevel level) = 0;

  /**
   * @copydoc Dali::Window::GetNotificationLevel()
   */
  virtual Dali::WindowNotificationLevel GetNotificationLevel() const = 0;

  /**
   * @copydoc Dali::Window::SetOpaqueState()
   */
  virtual void SetOpaqueState(bool opaque) = 0;

  /**
   * @copydoc Dali::Window::SetScreenOffMode()
   */
  virtual Dali::WindowOperationResult SetScreenOffMode(WindowScreenOffMode screenOffMode) = 0;

  /**
   * @copydoc Dali::Window::GetScreenOffMode()
   */
  virtual WindowScreenOffMode GetScreenOffMode() const = 0;

  /**
   * @copydoc Dali::Window::SetBrightness()
   */
  virtual Dali::WindowOperationResult SetBrightness(int brightness) = 0;

  /**
   * @copydoc Dali::Window::GetBrightness()
   */
  virtual int GetBrightness() const = 0;

  /**
   * @copydoc Dali::KeyGrab::GrabKey()
   */
  virtual bool GrabKey(Dali::Key key, KeyGrab::KeyGrabMode grabMode) = 0;

  /**
   * @copydoc Dali::KeyGrab::UngrabKey()
   */
  virtual bool UngrabKey(Dali::Key key) = 0;

  /**
   * @copydoc Dali::KeyGrab::GrabKeyList()
   */
  virtual bool GrabKeyList(const Dali::Vector<Dali::Key>& key, const Dali::Vector<KeyGrab::KeyGrabMode>& grabMode, Dali::Vector<bool>& result) = 0;

  /**
   * @copydoc Dali::KeyGrab::UngrabKeyList()
   */
  virtual bool UngrabKeyList(const Dali::Vector<Dali::Key>& key, Dali::Vector<bool>& result) = 0;

  /**
   * @brief Get DPI
   * @param[out] dpiHorizontal set to the horizontal dpi
   * @param[out] dpiVertical set to the vertical dpi
   */
  virtual void GetDpi(unsigned int& dpiHorizontal, unsigned int& dpiVertical) = 0;

  /**
   * @brief Return the angle of the window's rotation.
   * @return The window orientation
   */
  virtual int GetWindowRotationAngle() const = 0;

  /**
   * @brief Get the angle of screen rotation for the window
   * @param[in] update The flag is true to get screen rotation angle from system.
   * @return The screen orientation
   */
  virtual int GetScreenRotationAngle(const bool update) = 0;

  /**
   * @brief Set the screen rotation angle of the window
   */
  virtual void SetWindowRotationAngle(int degree) = 0;

  /**
   * @brief Inform the window rotation is completed
   */
  virtual void WindowRotationCompleted(int degree, int width, int height) = 0;

  /**
   * @brief starts the window is moved by display server
   */
  virtual void RequestMoveToServer() = 0;

  /**
   * @brief starts the window is resized by display server
   *
   * @param[in] direction It is direction of the started edge/side.
   */
  virtual void RequestResizeToServer(WindowResizeDirection direction) = 0;

  /**
   * @brief Enables the floating mode of window.
   *
   * The floating mode is to support making partial size window easliy.
   * It is useful to make popup style window
   * and this window is always upper than the other normal window.
   *
   * A special display server(as a Tizen display server) supports this mode.
   *
   * @param[in] enable Enable floating mode or not.
   */
  virtual void EnableFloatingMode(bool enable) = 0;

  /**
   * @brief Gets whether floating mode is enabled or not.
   */
  virtual bool IsFloatingModeEnabled() const = 0;

  /**
   * @copydoc Dali::Window::SetTransparency()
   */
  virtual void SetTransparency(bool transparent) = 0;

  /**
   * @copydoc Dali::Window::SetParent()
   */
  virtual void SetParent(WindowBase* parentWinBase, bool belowParent) = 0;

  /**
   * @brief Create a sync fence that can tell the frame is rendered by the graphics driver.
   * @return The file descriptor that tells when it is rendered.
   */
  virtual int CreateFrameRenderedSyncFence() = 0;

  /**
   * @brief Create a sync fence that can tell the frame is presented by the display server.
   * @return The file descriptor that tells when it is presented.
   */
  virtual int CreateFramePresentedSyncFence() = 0;

  /**
   * @brief Blocks until the sync fence is signaled.
   *
   * The default implementation returns false.
   *
   * @param[in] fence The file descriptor of the sync fence
   * @param[in] timeoutMilliseconds The maximum time to wait in milliseconds
   * @return True if signaled, false if timed out or failed
   * @note May be called on any thread.
   */
  virtual bool WaitForSyncFence(int fence, int32_t timeoutMilliseconds);

  /**
   * @brief Destroys the sync fence.
   *
   * The default implementation does nothing.
   *
   * @param[in] fence The file descriptor of the sync fence
   * @note May be called on any thread.
   */
  virtual void DestroySyncFence(int fence);

  /**
   * @copydoc Dali::Window::SetPositionSizeWithAngle()
   */
  virtual void SetPositionSizeWithAngle(PositionSize positionSize, int angle) = 0;

  /**
   * @brief Initialize for Ime window.
   * It should be called when the window is only used for Ime keyboard window.
   */
  virtual void InitializeIme() = 0;

  /**
   * @brief Send the signal to display server for Ime Window is ready to render.
   * It is used for compositing by display server.
   */
  virtual void ImeWindowReadyToRender() = 0;

  /**
   * @brief Includes input region.
   * @param[in] inputRegion The added region to accept input events.
   */
  virtual void IncludeInputRegion(const BoundsInteger& inputRegion) = 0;

  /**
   * @brief Excludes input region.
   * @param[in] inputRegion The subtracted region to except input events.
   */
  virtual void ExcludeInputRegion(const BoundsInteger& inputRegion) = 0;

  /**
   * @brief Sets the pointer constraints lock.
   * @return Returns true if PointerConstraintsLock succeeds.
   */
  virtual bool PointerConstraintsLock() = 0;

  /**
   * @brief Sets the pointer constraints unlock.
   * @return Returns true if PointerConstraintsUnlock succeeds.
   */
  virtual bool PointerConstraintsUnlock() = 0;

  /**
   * @brief Sets the locked pointer region
   *
   * @param[in] x The x position.
   * @param[in] y The y position.
   * @param[in] width The width.
   * @param[in] height The height
   */
  virtual void LockedPointerRegionSet(int32_t x, int32_t y, int32_t width, int32_t height) = 0;

  /**
   * @brief Sets the locked pointer cursor position hintset
   *
   * @param[in] x The x position.
   * @param[in] y The y position.
   */
  virtual void LockedPointerCursorPositionHintSet(int32_t x, int32_t y) = 0;

  /**
   * @brief Sets the pointer warp. The pointer moves to the set coordinates.
   *
   * @param[in] x The x position.
   * @param[in] y The y position.
   * @return Returns true if PointerWarp succeeds.
   */
  virtual bool PointerWarp(int32_t x, int32_t y) = 0;

  /**
   * @brief Sets visibility on/off of cursor
   *
   * @param[in] visible The visibility of cursor
   */
  virtual void CursorVisibleSet(bool visible) = 0;

  /**
   * @brief Requests grab key events according to the requested device subtype
   *
   * @param[in] deviceSubclass The deviceSubclass type.
   * @return Returns true if KeyboardGrab succeeds.
   */
  virtual bool KeyboardGrab(Device::Subclass::Type deviceSubclass) = 0;

  /**
   * @brief Requests ungrab key events
   *
   * @param[in] window The window instance.
   * @return Returns true if KeyboardUngrab succeeds.
   */
  virtual bool KeyboardUngrab() = 0;

  /**
   * @brief Sets full screen sized window.
   * If full screen size is set for the window,
   * window will be resized with full screen size.
   * In addition, the full screen sized window's z-order is the highest.
   *
   * @param[in] fullscreen true to set fullscreen, false to unset.
   */
  virtual void SetFullScreen(bool fullscreen) = 0;

  /**
   * @brief Gets whether the full screen sized window or not
   *
   * @return Returns true if the full screen sized window is.
   */
  virtual bool GetFullScreen() = 0;

  /**
   * @brief Enables or disables front buffer rendering.
   * @param[in] enable true to enable front buffer rendering, false to disable.
   */
  virtual void SetFrontBufferRenderingEnabled(bool enable) = 0;

  /**
   * @brief Enables or disables front buffer rendering.
   * @return Returns whether front buffer rendering has been enabled or not.
   */
  virtual bool IsFrontBufferRenderingEnabled() const = 0;

  /**
   * @brief Sets front buffer rendering to the window.
   * @param[in] enable True to enable front buffer rendering mode, False to otherwise.
   */
  virtual void SetWindowFrontBufferMode(bool enable) = 0;

  /**
   * @brief Enables or disables the modal of window.
   *
   * @param[in] modal true to enable the modal of window, false to disable.
   */
  virtual void SetModal(bool modal) = 0;

  /**
   * @brief Returns whether the window has a modal or not.
   *
   * @return True if the window is modal, false otherwise.
   */
  virtual bool IsModal() = 0;

  /**
   * @brief Enables or disables the window always is on top.
   *
   * This is valid between windows that have no notification level or a notification level of 'none'.
   * If it has a notification level, this will not do anything.
   *
   * @param[in] alwaysOnTop true to enable the window always is on top, false to disable.
   */
  virtual void SetAlwaysOnTop(bool alwaysOnTop) = 0;

  /**
   * @brief Returns whether the window always is on top.
   *
   * @return True if the window always is on top, false otherwise.
   */
  virtual bool IsAlwaysOnTop() const = 0;

  /**
   * @brief Enables or disables the window's layer is changed to bottom.
   *
   * If the enable flag is true, this window will be placed below other windows.
   * Otherwise, if it's called with a false value, it will be located above other windows.
   *
   * @param[in] window The window instance.
   * @param[in] enable true to change the window layer to the bottom.
   */
  virtual void SetBottom(bool enable) = 0;

  /**
   * @brief Returns whether the window layer is the bottom or not.
   *
   * @return True if the window layer is the bottom, false otherwise.
   */
  virtual bool IsBottom() = 0;

  /**
   * @brief Get native buffer of window.
   * @return The native window buffer handle
   */
  virtual Any GetNativeBuffer() const = 0;

  /**
   * @brief Requests relative motion grab
   * @param[in] boundary The Pointer edge boundary for grab.
   * @return True if the request was successful, false otherwise.
   */
  virtual bool RelativeMotionGrab(uint32_t boundary) = 0;

  /**
   * @brief Requests relative motion ungrab
   *
   * @return True if the request was successful, false otherwise.
   */
  virtual bool RelativeMotionUngrab() = 0;

  /**
   * @brief Set the window's background blur.
   * If this value is 0, the background blur is disabled.
   *
   * @param[in] blurRadius The radius of the blur effect.
   * @param[in] cornerRadius The radius of the corner radius.
   */
  virtual void SetBackgroundBlur(int blurRadius, int cornerRadius) = 0;

  /**
   * @brief Returns current background blur.
   * If this value is 0, background blur is disabled.
   *
   * @return current background blur.
   */
  virtual int GetBackgroundBlur() = 0;

  /**
   * @brief Set the window's behind blur.
   * If this value is 0, the behind blur is disabled.
   *
   * @param[in] blurRadius The radius of the blur effect.
   */
  virtual void SetBehindBlur(int blurRadius) = 0;

  /**
   * @brief Returns current behind blur.
   * If this value is 0, behind blur is disabled.
   *
   * @return current behind blur.
   */
  virtual int GetBehindBlur() = 0;

  /**
   * @brief Sets the behind blur dim effect for the window.
   *
   * This function enables or disables a dimming effect that appears behind the window region.
   * The dim effect uses the specified RGBA color values to create a visual overlay that
   * darkens the background area outside the window boundaries.
   *
   * @param[in] enable True to enable the behind dim effect, false to disable it
   * @param[in] color The RGBA color values for the dim effect. Each component should be in the range [0.0, 255.0]:
   *                  - R: Red component
   *                  - G: Green component
   *                  - B: Blue component
   *                  - A: Alpha component (transparency)
   */
  virtual void SetBehindBlurDim(bool enable, Vector4& color) = 0;

  /**
   * @brief Gets the current behind blur dim effect settings.
   *
   * This function retrieves the current state and color configuration of the behind dim effect.
   * The enable parameter indicates whether the dim effect is currently active, and the returned
   * Vector4 contains the RGBA color values being used for the dim effect.
   *
   * @param[out] enable Returns true if the behind dim effect is currently enabled, false otherwise
   * @return The RGBA color values currently used for the dim effect
   */
  virtual Vector4 GetBehindBlurDim(bool& enable) = 0;

  /**
   * @brief Gets the window insets for all parts of the system UI.
   *
   * @return The window insets from all parts.
   */
  virtual Insets GetInsets() = 0;

  /**
   * @brief Gets the combined window insets for the specified parts of the system UI.
   *
   * @param[in] insetsFlags A bitwise combination of WindowInsetsPartFlags values specifying which window insets parts to include.
   * @return The combined window insets from the specified parts.
   */
  virtual Insets GetInsets(WindowInsetsPartFlags insetsFlags) = 0;

  /**
   * @brief Sets the screen for the window. It means the window is moved to the screen.
   *
   * This method sets the window to the specified screen.
   * The window will be moved to the specified screen.
   *
   * @param[in] screenName The name of the screen to set.
   */
  virtual void SetScreen(const std::string& screenName) = 0;

  /**
   * @brief Gets the screen that the window is included.
   *
   * This method returns the name of the screen where the window is currently displayed.
   *
   * @return The screen name.
   */
  virtual std::string GetScreen() const = 0;

  /**
   * @brief Gets the size of the screen that the window is on.
   *
   * The default implementation returns the main screen size of the window system.
   *
   * @param[out] width The width of the screen in pixels
   * @param[out] height The height of the screen in pixels
   */
  virtual void GetScreenSize(int32_t& width, int32_t& height) const;

  // Signals
  /**
   * @brief This signal is emitted when the window becomes iconified or deiconified.
   */
  IconifySignalType& IconifyChangedSignal();

  /**
   * @brief This signal is emitted when the window becomes maximized or unmaximized.
   */
  MaximizeSignalType& MaximizeChangedSignal();

  /**
   * @brief This signal is emitted when the window focus is changed.
   */
  FocusSignalType& FocusChangedSignal();

  /**
   * @brief This signal is emitted when the output is transformed.
   */
  OutputSignalType& OutputTransformedSignal();

  /**
   * @brief This signal is emitted when the window receives a delete request.
   */
  DeleteSignalType& DeleteRequestSignal();

  /**
   * @brief This signal is emitted when the window is damaged.
   */
  DamageSignalType& WindowDamagedSignal();

  /**
   * @brief This signal is emitted when a rotation event is recevied.
   */
  RotationSignalType& RotationSignal();

  /**
   * @brief This signal is emitted when a touch event is received.
   */
  TouchEventSignalType& TouchEventSignal();

  /**
   * @brief This signal is emitted when a mouse frame event is received.
   */
  MouseFrameEventSignalType& MouseFrameEventSignal();

  /**
   * @brief This signal is emitted when a mouse wheel is received.
   */
  WheelEventSignalType& WheelEventSignal();

  /**
   * @brief This signal is emitted when a key event is received.
   */
  KeyEventSignalType& KeyEventSignal();

  /**
   * @brief This signal is emitted when the source window notifies us the content in clipboard is selected.
   */
  SelectionSignalType& SelectionDataSendSignal();

  /**
   * @brief This signal is emitted when the source window sends us about the selected content.
   */
  SelectionSignalType& SelectionDataReceivedSignal();

  /**
   * @brief This signal is emitted when the style is changed.
   */
  StyleSignalType& StyleChangedSignal();

  /**
   * @brief This signal is emitted when window's transition animation is started or ended.
   */
  TransitionEffectEventSignalType& TransitionEffectEventSignal();

  /**
   * @brief This signal is emitted when the window redraw is requested.
   */
  WindowRedrawRequestSignalType& WindowRedrawRequestSignal();

  /**
   * @brief This signal is emitted when the window's geometry data is changed by display server or client.
   * It is based on configure noification event.
   */
  UpdatePositionSizeType& UpdatePositionSizeSignal();

  /**
   * @brief This signal is emitted when the window is received the auxiliary message from display server.
   */
  AuxiliaryMessageSignalType& AuxiliaryMessageSignal();

  /**
   * @brief This signal is emitted when a mouse in or out event is received.
   */
  MouseInOutEventSignalType& MouseInOutEventSignal();

  /**
   * @brief This signal is emitted when a mouse relative event is recevied.
   */
  MouseRelativeEventSignalType& MouseRelativeEventSignal();

  /**
   * @brief This signal is emitted when the window has been moved by the display server.
   * To move the window by the display server, RequestMoveToServer() should be called.
   * After the move is completed, this signal will be emitted.
   */
  MoveCompletedSignalType& MoveCompletedSignal();

  /**
   * @brief This signal is emitted when the window has been resized by the display server.
   * To resize the window by the display server, RequestResizeToServer() should be called.
   * After the resize is completed, this signal will be emitted.
   */
  ResizeCompletedSignalType& ResizeCompletedSignal();

  /**
   * @brief This signal is emitted when window insets are changed by appearing or disappearing indicator, virtual keyboard, or clipboard.
   */
  InsetsChangedSignalType& InsetsChangedSignal();

  /**
   * @brief This signal is emitted when window pointer is locked/unlocked
   */
  PointerConstraintsSignalType& PointerConstraintsSignal();

protected:
  /**
   * @brief Applies native mouse state changes after the common mode changes.
   * @param[in] enabled Whether native mouse input is enabled
   */
  virtual void OnMouseInputEnabledChanged(bool enabled);

  /**
   * @brief Emits a native point after applying the mouse input policy.
   * @param[in,out] point The native input point
   * @param[in] timeStamp The native event time
   * @param[in] pressedButtons Normalized native buttons, if available
   */
  void EmitTouchEvent(Integration::Point& point, uint32_t timeStamp, uint32_t pressedButtons = MouseInputState::UNKNOWN_BUTTONS);

  /**
   * @brief Emits a wheel event unless native mouse input is disabled.
   * @param[in,out] wheelEvent The native wheel event
   */
  void EmitWheelEvent(Integration::WheelEvent& wheelEvent);

  /**
   * @brief Emits mouse boundary events while native mouse input is enabled.
   * @param[in] event The native boundary event
   */
  void EmitMouseInOutEvent(const Dali::MouseInOutEvent& event);

  /**
   * @brief Emits relative motion while native mouse input is enabled.
   * @param[in] event The native relative motion event
   */
  void EmitMouseRelativeEvent(const Dali::DevelWindow::MouseRelativeEvent& event);

  /**
   * @brief Updates held buttons after a platform takes a native snapshot.
   * @param[in] pressedButtons The normalized native button state
   */
  void SetSuppressedMouseButtons(uint32_t pressedButtons);

  /**
   * @brief Accumulates native wheel deltas into complete steps.
   * @param[in] delta The signed native delta in DALi coordinates
   * @param[in] horizontal Whether this is horizontal scrolling
   * @param[in] deltaPerStep The native delta for one complete wheel step
   * @return The number of wheel steps
   */
  int32_t AccumulateMouseWheel(int32_t delta, bool horizontal, int32_t deltaPerStep);

  // Undefined
  WindowBase(const WindowBase&) = delete;

  // Undefined
  WindowBase& operator=(const WindowBase& rhs) = delete;

protected:
  IconifySignalType               mIconifyChangedSignal;
  MaximizeSignalType              mMaximizeChangedSignal;
  FocusSignalType                 mFocusChangedSignal;
  OutputSignalType                mOutputTransformedSignal;
  DeleteSignalType                mDeleteRequestSignal;
  DamageSignalType                mWindowDamagedSignal;
  RotationSignalType              mRotationSignal;
  TouchEventSignalType            mTouchEventSignal;
  MouseFrameEventSignalType       mMouseFrameEventSignal;
  WheelEventSignalType            mWheelEventSignal;
  KeyEventSignalType              mKeyEventSignal;
  SelectionSignalType             mSelectionDataSendSignal;
  SelectionSignalType             mSelectionDataReceivedSignal;
  StyleSignalType                 mStyleChangedSignal;
  TransitionEffectEventSignalType mTransitionEffectEventSignal;
  WindowRedrawRequestSignalType   mWindowRedrawRequestSignal;
  UpdatePositionSizeType          mUpdatePositionSizeSignal;
  AuxiliaryMessageSignalType      mAuxiliaryMessageSignal;
  MouseInOutEventSignalType       mMouseInOutEventSignal;
  MouseRelativeEventSignalType    mMouseRelativeEventSignal;
  MoveCompletedSignalType         mMoveCompletedSignal;
  ResizeCompletedSignalType       mResizeCompletedSignal;
  InsetsChangedSignalType         mInsetsChangedSignal;
  PointerConstraintsSignalType    mPointerConstraintsSignal;

private:
  MouseInputState mMouseInputState;
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_WINDOWSYSTEM_COMMON_WINDOW_BASE_H
