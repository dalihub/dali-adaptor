#ifndef DALI_INTERNAL_WINDOWSYSTEM_TIZENWAYLAND_WINDOW_BASE_ECORE_WL2_H
#define DALI_INTERNAL_WINDOWSYSTEM_TIZENWAYLAND_WINDOW_BASE_ECORE_WL2_H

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

// INTERNAL INCLUDES
#include <dali/internal/window-system/common/window-base.h>
#include <dali/public-api/object/any.h>

// EXTERNAL HEADERS
#include <Ecore.h>
#include <Ecore_Wl2.h>
#include <input-method-client-protocol.h>
#include <tizen-extension-client-protocol.h>
#include <wayland-egl.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
class WindowRenderSurface;
class WindowRenderSurfaceEcoreWl2;

/**
 * WindowBaseEcoreWl2 class provides an WindowBase Ecore-Wayland2 implementation.
 */
class WindowBaseEcoreWl2 : public WindowBase
{
public:
  /**
   * @brief Constructor
   */
  WindowBaseEcoreWl2(PositionSize positionSize, Any surface, bool isTransparent);

  /**
   * @brief Destructor
   */
  virtual ~WindowBaseEcoreWl2();

public:
  /**
   * @brief Called when the window iconify state is changed.
   */
  Eina_Bool OnIconifyStateChanged(void* data, int type, void* event);

  /**
   * @brief Called when the window gains focus.
   */
  Eina_Bool OnFocusIn(void* data, int type, void* event);

  /**
   * @brief Called when the window loses focus.
   */
  Eina_Bool OnFocusOut(void* data, int type, void* event);

  /**
   * @brief Called when the output is transformed.
   */
  Eina_Bool OnOutputTransform(void* data, int type, void* event);

  /**
   * @brief Called when the output transform should be ignored.
   */
  Eina_Bool OnIgnoreOutputTransform(void* data, int type, void* event);

  /**
   * @brief Called when a rotation event is recevied.
   */
  void OnRotation(void* data, int type, void* event);

  /**
   * @brief Called when a configure event is recevied.
   */
  void OnConfiguration(void* data, int type, void* event);

  /**
   * @brief Called when a touch down is received.
   */
  void OnMouseButtonDown(void* data, int type, void* event);

  /**
   * @brief Called when a touch up is received.
   */
  void OnMouseButtonUp(void* data, int type, void* event);

  /**
   * @brief Called when a touch motion is received.
   */
  void OnMouseButtonMove(void* data, int type, void* event);

  /**
   * @brief Called when a mouse frame is received.
   */
  void OnMouseFrame(void* data, int type, void* event);

  /**
   * @brief Called when a touch motion is received.
   */
  void OnMouseButtonRelativeMove(void* data, int type, void* event);

  /**
   * @brief Called when a touch is canceled.
   */
  void OnMouseButtonCancel(void* data, int type, void* event);

  /**
   * @brief Called when a pointer is locked or unlocked.
   */
  void OnPointerConstraints(void* data, int type, void* event);

  /**
   * @brief Called when a mouse wheel is received.
   */
  void OnMouseWheel(void* data, int type, void* event);

  /**
   * @brief Called when a mouse in or out event is received.
   *
   * @param[in] data The data passed from the callback registration
   * @param[in] type The event type
   * @param[in] event The raw event data
   * @param[in] action Whether the mouse entered (IN) or left (OUT) the window
   */
  void OnMouseInOut(void* data, int type, void* event, Dali::MouseInOutEvent::Type action);

  /**
   * @brief Called when a detent rotation event is recevied.
   */
  void OnDetentRotation(void* data, int type, void* event);

  /**
   * @brief Called when a key down is received.
   */
  void OnKeyDown(void* data, int type, void* event);

  /**
   * @brief Called when a key up is received.
   */
  void OnKeyUp(void* data, int type, void* event);

  /**
   * @brief Called when the source window notifies us the content in clipboard is selected.
   */
  void OnDataSend(void* data, int type, void* event);

  /**
   * @brief Called when the source window sends us about the selected content.
   */
  void OnDataReceive(void* data, int type, void* event);

  /**
   * @brief Called when a font name is changed.
   */
  void OnFontNameChanged();

  /**
   * @brief Called when a font size is changed.
   */
  void OnFontSizeChanged();

  /**
   * @brief Called when a transition effect-start/end event is received.
   */
  void OnTransitionEffectEvent(WindowEffectState state, WindowEffectType type);

  /**
   * @brief Called when a window redraw is requested.
   */
  void OnEcoreEventWindowRedrawRequest();

  /**
   * @brief Called when a conformant is changed.
   */
  void OnEcoreEventConformantChange(void* event);

  /**
   * @brief Called when window's auxiliary is changed then display server send the changed message.
   *
   * @param[in] auxiliary's message data. It has key, value and integer list data.
   */
  void OnEcoreEventWindowAuxiliaryMessage(void* event);

  /**
   * @brief Called when window has been moved by then display server.
   * To move the window by display server, RequestMoveToServer() should be called.
   * After the moving job is completed, this function will be called.
   *
   * @param[in] the completed event's data. It has the latest window geometry data.
   */
  void OnMoveCompleted(void* event);

  /**
   * @brief Called when window has been resized by then display server.
   * To resize the window by display server, RequestResizeToServer() should be called.
   * After the resizing job is completed, this function will be called.
   *
   * @param[in] the completed event's data. It has the latest window geometry data.
   */
  void OnResizeCompleted(void* event);

  /**
   * @brief RegistryGlobalCallback
   */
  void RegistryGlobalCallback(void* data, struct wl_registry* registry, uint32_t name, const char* interface, uint32_t version);

  /**
   * @brief RegistryGlobalCallbackRemove
   */
  void RegistryGlobalCallbackRemove(void* data, struct wl_registry* registry, uint32_t id);

  /**
   * @brief TizenPolicyConformantArea
   */
  void TizenPolicyConformantArea(void* data, struct tizen_policy* tizenPolicy, struct wl_surface* surface, uint32_t conformantPart, uint32_t state, int32_t x, int32_t y, int32_t w, int32_t h);

  /**
   * @brief TizenPolicyNotificationChangeDone
   */
  void TizenPolicyNotificationChangeDone(void* data, struct tizen_policy* tizenPolicy, struct wl_surface* surface, int32_t level, uint32_t state);

  /**
   * @brief TizenPolicyScreenModeChangeDone
   */
  void TizenPolicyScreenModeChangeDone(void* data, struct tizen_policy* tizenPolicy, struct wl_surface* surface, uint32_t mode, uint32_t state);

  /**
   * @brief DisplayPolicyBrightnessChangeDone
   */
  void DisplayPolicyBrightnessChangeDone(void* data, struct tizen_display_policy* displayPolicy, struct wl_surface* surface, int32_t brightness, uint32_t state);

  /**
   * @brief Gets the key code the keymap resolves a key name to.
   *
   * This is the code the window system carries for the key, not the one the dali key look
   * up table holds for it. Leaves keyCode alone if the keymap does not resolve the name.
   */
  void GetKeyCodeFromKeymap(std::string keyName, int32_t& keyCode);

public:
  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetNativeWindow()
   */
  Any GetNativeWindow() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetNativeRawHandle()
   */
  void* GetNativeRawHandle() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetNativeWindowId()
   */
  int GetNativeWindowId() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetNativeWindowResourceId()
   */
  std::string GetNativeWindowResourceId() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::CreateWindow()
   */
  Dali::Any CreateWindow(int width, int height) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::RequiresSurfaceAlpha()
   */
  bool RequiresSurfaceAlpha() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::DestroyWindow()
   */
  void DestroyWindow() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetWindowRotation()
   */
  void SetWindowRotation(int angle) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetWindowBufferTransform()
   */
  void SetWindowBufferTransform(int angle) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetWindowTransform()
   */
  void SetWindowTransform(int angle) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::ResizeWindow()
   */
  void ResizeWindow(PositionSize positionSize) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsWindowRotationSupported()
   */
  bool IsWindowRotationSupported() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Move()
   */
  void Move(PositionSize positionSize) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Resize()
   */
  void Resize(PositionSize positionSize) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::MoveResize()
   */
  void MoveResize(PositionSize positionSize) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetLayout()
   */
  void SetLayout(unsigned int numCols, unsigned int numRows, unsigned int column, unsigned int row, unsigned int colSpan, unsigned int rowSpan) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetClass()
   */
  void SetClass(const std::string& name, const std::string& className) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Raise()
   */
  void Raise() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Lower()
   */
  void Lower() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Activate()
   */
  void Activate() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Maximize()
   */
  void Maximize(bool maximize) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsMaximized()
   */
  bool IsMaximized() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetMaximumSize()
   */
  void SetMaximumSize(Dali::Window::WindowSize size) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Minimize()
   */
  void Minimize(bool minimize) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsMinimized()
   */
  bool IsMinimized() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetMinimumSize()
   */
  void SetMinimumSize(Dali::Window::WindowSize size) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::MaximizeWithRestoreSize()
   */
  void MaximizeWithRestoreSize(bool maximize, Dali::Window::WindowSize size) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetAvailableAnlges()
   */
  void SetAvailableAnlges(const std::vector<int>& angles) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetPreferredAngle()
   */
  void SetPreferredAngle(int angle) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetAcceptFocus()
   */
  void SetAcceptFocus(bool accept) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Show()
   */
  void Show() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::Hide()
   */
  void Hide() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetSupportedAuxiliaryHintCount()
   */
  unsigned int GetSupportedAuxiliaryHintCount() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetSupportedAuxiliaryHint()
   */
  std::string GetSupportedAuxiliaryHint(unsigned int index) const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::AddAuxiliaryHint()
   */
  unsigned int AddAuxiliaryHint(const std::string& hint, const std::string& value) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::RemoveAuxiliaryHint()
   */
  bool RemoveAuxiliaryHint(unsigned int id) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetAuxiliaryHintValue()
   */
  bool SetAuxiliaryHintValue(unsigned int id, const std::string& value) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetAuxiliaryHintValue()
   */
  std::string GetAuxiliaryHintValue(unsigned int id) const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetAuxiliaryHintId()
   */
  unsigned int GetAuxiliaryHintId(const std::string& hint) const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetInputRegion()
   */
  void SetInputRegion(const BoundsInteger& inputRegion) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetType()
   */
  void SetType(Dali::WindowType type) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetType()
   */
  Dali::WindowType GetType() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetNotificationLevel()
   */
  Dali::WindowOperationResult SetNotificationLevel(Dali::WindowNotificationLevel level) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetNotificationLevel()
   */
  Dali::WindowNotificationLevel GetNotificationLevel() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetOpaqueState()
   */
  void SetOpaqueState(bool opaque) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetScreenOffMode()
   */
  Dali::WindowOperationResult SetScreenOffMode(WindowScreenOffMode screenOffMode) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetScreenOffMode()
   */
  WindowScreenOffMode GetScreenOffMode() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetBrightness()
   */
  Dali::WindowOperationResult SetBrightness(int brightness) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetBrightness()
   */
  int GetBrightness() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GrabKey()
   */
  bool GrabKey(Dali::Key key, KeyGrab::KeyGrabMode grabMode) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::UngrabKey()
   */
  bool UngrabKey(Dali::Key key) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GrabKeyList()
   */
  bool GrabKeyList(const Dali::Vector<Dali::Key>& key, const Dali::Vector<KeyGrab::KeyGrabMode>& grabMode, Dali::Vector<bool>& result) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::UngrabKeyList()
   */
  bool UngrabKeyList(const Dali::Vector<Dali::Key>& key, Dali::Vector<bool>& result) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetDpi()
   */
  void GetDpi(unsigned int& dpiHorizontal, unsigned int& dpiVertical) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetWindowRotationAngle()
   */
  int GetWindowRotationAngle() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetScreenRotationAngle()
   */
  int GetScreenRotationAngle(const bool update) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetWindowRotationAngle()
   */
  void SetWindowRotationAngle(int degree) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::WindowRotationCompleted()
   */
  void WindowRotationCompleted(int degree, int width, int height) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetTransparency()
   */
  void SetTransparency(bool transparent) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetParent()
   */
  void SetParent(WindowBase* parentWinBase, bool belowParent) override;

  /**
   * @copydoc  Dali::Internal::Adaptor::WindowBase::CreateFrameRenderedSyncFence()
   */
  int CreateFrameRenderedSyncFence() override;

  /**
   * @copydoc  Dali::Internal::Adaptor::WindowBase::CreateFramePresentedSyncFence()
   */
  int CreateFramePresentedSyncFence() override;

  /**
   * @copydoc  Dali::Internal::Adaptor::WindowBase::WaitForSyncFence()
   */
  bool WaitForSyncFence(int fence, int32_t timeoutMilliseconds) override;

  /**
   * @copydoc  Dali::Internal::Adaptor::WindowBase::DestroySyncFence()
   */
  void DestroySyncFence(int fence) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetPositionSizeWithAngle()
   */
  void SetPositionSizeWithAngle(PositionSize positionSize, int angle) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::InitializeIme()
   */
  void InitializeIme() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::ImeWindowReadyToRender()
   */
  void ImeWindowReadyToRender() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::RequestMoveToServer()
   */
  void RequestMoveToServer() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::RequestResizeToServer()
   */
  void RequestResizeToServer(WindowResizeDirection direction) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::EnableFloatingMode()
   */
  void EnableFloatingMode(bool enable) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsFloatingModeEnabled()
   */
  bool IsFloatingModeEnabled() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IncludeInputRegion()
   */
  void IncludeInputRegion(const BoundsInteger& inputRegion) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::ExcludeInputRegion()
   */
  void ExcludeInputRegion(const BoundsInteger& inputRegion) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::PointerConstraintsLock()
   */
  bool PointerConstraintsLock() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::PointerConstraintsUnlock()
   */
  bool PointerConstraintsUnlock() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::LockedPointerRegionSet()
   */
  void LockedPointerRegionSet(int32_t x, int32_t y, int32_t width, int32_t height) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::LockedPointerCursorPositionHintSet()
   */
  void LockedPointerCursorPositionHintSet(int32_t x, int32_t y) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::PointerWarp()
   */
  bool PointerWarp(int32_t x, int32_t y) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::CursorVisibleSet()
   */
  void CursorVisibleSet(bool visible) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::KeyboardGrab()
   */
  bool KeyboardGrab(Device::Subclass::Type deviceSubclass) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::KeyboardUngrab()
   */
  bool KeyboardUngrab() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetFullScreen()
   */
  void SetFullScreen(bool fullscreen) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetFullScreen()
   */
  bool GetFullScreen() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetFrontBufferRenderingEnabled()
   */
  void SetFrontBufferRenderingEnabled(bool enable) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsFrontBufferRenderingEnabled()
   */
  bool IsFrontBufferRenderingEnabled() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetWindowFrontBufferMode()
   */
  void SetWindowFrontBufferMode(bool enable) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetModal()
   */
  void SetModal(bool modal) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsModal()
   */
  bool IsModal() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetAlwaysOnTop()
   */
  void SetAlwaysOnTop(bool alwaysOnTop) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsAlwaysOnTop()
   */
  bool IsAlwaysOnTop() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetBottom()
   */
  void SetBottom(bool enable) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::IsBottom()
   */
  bool IsBottom() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetNativeBuffer()
   */
  Any GetNativeBuffer() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::RelativeMotionGrab()
   */
  bool RelativeMotionGrab(uint32_t boundary) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::RelativeMotionUngrab()
   */
  bool RelativeMotionUngrab() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetBackgroundBlur()
   */
  void SetBackgroundBlur(int blurRadius, int cornerRadius) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetBackgroundBlur()
   */
  int GetBackgroundBlur() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetBehindBlur()
   */
  void SetBehindBlur(int blurRadius) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetBehindBlur()
   */
  int GetBehindBlur() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetBehindBlurDim()
   */
  void SetBehindBlurDim(bool enable, Vector4& color) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetBehindBlurDim()
   */
  Vector4 GetBehindBlurDim(bool& enable) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetInsets()
   */
  Insets GetInsets() override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetInsets(WindowInsetsPartFlags)
   */
  Insets GetInsets(WindowInsetsPartFlags insetsFlags) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::SetScreen()
   */
  void SetScreen(const std::string& screenName) override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetScreen()
   */
  std::string GetScreen() const override;

  /**
   * @copydoc Dali::Internal::Adaptor::WindowBase::GetScreenSize()
   */
  void GetScreenSize(int32_t& width, int32_t& height) const override;

public:
  /**
   * @brief Update the screen rotation angle.
   *
   * This function checks if the output transform should be ignored.
   * If not, it gets the output transform and calculates the new screen rotation angle.
   * If the new angle is different from the current screen rotation angle, it updates the angle and returns true.
   * Otherwise, it returns false.
   *
   * @return True if the screen rotation angle is changed, false otherwise.
   */
  bool UpdateScreenRotationAngle();

private:
  /**
   * Second stage initialization
   */
  void Initialize(PositionSize positionSize, Any surface, bool isTransparent);

  /**
   * @brief Create window
   */
  void CreateInternalWindow(PositionSize positionSize);

  /**
   * @brief Return the window's position and size to recalulate with the default system coordinates.
   * It is used when window is moved or resized for native ecore wayland window system.
   *
   * @param[in] positionSize the window's current position and size with current oriented window's coordinates.
   * @return the re-calculated window's position and size on the default system coordinates.
   */
  PositionSize RecalculatePositionSizeToSystem(PositionSize positionSize);

  /**
   * @brief Return the window's position and size to recalulate with current oriented window's coordinates.
   * It is used when window is moved or resized for dali and uppler layer framework.
   *
   * @param[in] positionSize the window's current position and size with the default system coordinates.
   * @return the re-calculated window's position and size on current oriented window's coordinates.
   */
  PositionSize RecalculatePositionSizeToCurrentOrientation(PositionSize positionSize);

  /**
   * @brief Transforms input region coordinates according to window rotation angle for Wayland window system.
   *
   * This function is essential for proper input event handling when the window is rotated.
   * It converts input region coordinates from the application's current orientation to
   * the native Wayland system coordinates, ensuring that touch and mouse events are
   * correctly mapped to the intended input areas regardless of window rotation.
   *
   * The coordinate transformation accounts for the current window rotation angle.
   *
   * This transformation is crucial for:
   * - Input region setting (SetInputRegion)
   * - Input region inclusion (IncludeInputRegion)
   * - Input region exclusion (ExcludeInputRegion)
   *
   * @param[in] rect The input region rectangle in current window orientation coordinates.
   * @param[in] surfaceSize The surface dimensions containing width and height for transformation calculations.
   * @return BoundsInteger The transformed input region rectangle in system coordinates.
   */
  BoundsInteger RecalculateInputRect(const BoundsInteger& rect, const BoundsInteger& surfaceSize);

protected:
  // Undefined
  WindowBaseEcoreWl2(const WindowBaseEcoreWl2&) = delete;

  // Undefined
  WindowBaseEcoreWl2& operator=(const WindowBaseEcoreWl2& rhs) = delete;

private:
  typedef std::vector<std::pair<std::string, std::string> > AuxiliaryHints;
  Dali::Vector<Ecore_Event_Handler*>                        mEcoreEventHandler;
  Ecore_Wl2_Window*                                         mEcoreWindow;
#ifdef OVER_TIZEN_VERSION_10
  Ecore_Wl2_Screen* mScreen;
#endif

  wl_surface* mWlSurface;
#ifdef OVER_TIZEN_VERSION_7
  zwp_input_panel_v1* mWlInputPanel;
#else
  wl_input_panel* mWlInputPanel;
#endif
  wl_output* mWlOutput;
#ifdef OVER_TIZEN_VERSION_7
  zwp_input_panel_surface_v1* mWlInputPanelSurface;
#else
  wl_input_panel_surface* mWlInputPanelSurface;
#endif

  wl_egl_window*        mEglWindow;
  wl_display*           mDisplay;
  wl_event_queue*       mEventQueue;
  wl_registry*          mDisplayRegistry;
  tizen_policy*         mTizenPolicy;
  tizen_display_policy* mTizenDisplayPolicy;

  std::vector<std::string> mSupportedAuxiliaryHints;

  // It is based on the default system coordinates.
  Dali::PositionSize mWindowPositionSize;

  AuxiliaryHints mAuxiliaryHints;

  WindowType mType;
  int        mNotificationLevel;
  int        mScreenOffMode;
  int        mBrightness;
  int        mWindowRotationAngle;
  int        mScreenRotationAngle;
  int        mSupportedPreProtation;

  uint32_t          mNotificationChangeState;
  uint32_t          mScreenOffModeChangeState;
  uint32_t          mBrightnessChangeState;
  uint32_t          mLastSubmittedMoveResizeSerial;
  volatile uint32_t mMoveResizeSerial;

  bool mNotificationLevelChangeDone;
  bool mScreenOffModeChangeDone;
  bool mVisible : 1;
  bool mOwnSurface;
  bool mBrightnessChangeDone;
  bool mIsFrontBufferRendering;
  bool mIsIMEWindowInitialized;
  bool mBottom;
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_WINDOWSYSTEM_TIZENWAYLAND_WINDOW_BASE_ECORE_WL2_H
