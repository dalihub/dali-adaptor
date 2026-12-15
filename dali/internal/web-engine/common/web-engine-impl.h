#ifndef DALI_WEB_ENGINE_IMPL_H
#define DALI_WEB_ENGINE_IMPL_H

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
#include <memory>
#include <dali/public-api/object/base-object.h>

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/web-engine/web-engine-plugin.h>
#include <dali/devel-api/adaptor-framework/web-engine/web-engine.h>
#include <dali/devel-api/adaptor-framework/web-engine/web-engine-profile.h>
#include <dali/integration-api/adaptor-framework/accessibility/accessibility-integ.h>

namespace DALI_NAMESPACE
{
// forward declaration
class WebEngineBackForwardList;
class WebEngineContext;
class WebEngineCookieManager;
class WebEngineSettings;

namespace Internal
{
namespace Adaptor
{
class WebEngine;
class WebEngineDirectRenderingState;

typedef IntrusivePtr<WebEngine> WebEnginePtr;

/**
 * @brief WebEngine class is used for Web.
 */
class WebEngine : public Dali::BaseObject
{
public:
  /**
   * @brief Create a new WebEngine handle with type (0: Chromium, 1: LWE, otherwise: depend on system environment).
   * @param[in] type The WebEngine type (0: Chromium, 1: LWE, otherwise: depend on system environment).
   * @return WebEngine pointer
   */
  static WebEnginePtr New(int32_t type);

  /**
   * @brief Get context of web engine
   *
   */
  static Dali::WebEngineContext* GetContext(bool isIncognito);

  /**
   * @brief Get cookie manager of web engine
   *
   */
  static Dali::WebEngineCookieManager* GetCookieManager(bool isIncognito);

  /**
   * @copydoc Dali::WebEngine::Create()
   */
  void Create(uint32_t width, uint32_t height, const std::string& locale, const std::string& timezoneId);

  /**
   * @copydoc Dali::WebEngine::Create()
   */
  void Create(uint32_t width, uint32_t height, uint32_t argc, char** argv);

  /**
   * @copydoc Dali::WebEngine::Destroy()
   */
  void Destroy();

  /**
   * @copydoc Dali::WebEngine::IsIncognito()
   */
  bool IsIncognito() const;

  /**
   * @copydoc Dali::WebEngine::GetPlugin()
   */
  Dali::WebEnginePlugin* GetPlugin() const;

  /**
   * @copydoc Dali::WebEngine::GetNativeImage()
   */
  Dali::NativeImagePtr GetNativeImage();

  /**
   * @copydoc Dali::WebEngine::GetNativeImageInterface()
   */
  Dali::NativeImageInterfacePtr GetNativeImageInterface();

  /**
   * @copydoc Dali::WebEngine::ChangeOrientation()
   */
  void ChangeOrientation(int orientation);

  /**
   * @copydoc Dali::WebEngine::GetSettings()
   */
  Dali::WebEngineSettings& GetSettings() const;

  /**
   * @copydoc Dali::WebEngine::GetBackForwardList()
   */
  Dali::WebEngineBackForwardList& GetBackForwardList() const;

  /**
   * @copydoc Dali::WebEngine::LoadUrl()
   */
  void LoadUrl(const std::string& url);

  /**
   * @copydoc Dali::WebEngine::GetTitle()
   */
  std::string GetTitle() const;

  /**
   * @copydoc Dali::WebEngine::GetFavicon()
   */
  Dali::PixelData GetFavicon() const;

  /**
   * @copydoc Dali::WebEngine::GetUrl()
   */
  std::string GetUrl() const;

  /**
   * @copydoc Dali::WebEngine::GetUserAgent()
   */
  std::string GetUserAgent() const;

  /**
   * @copydoc Dali::WebEngine::SetUserAgent()
   */
  void SetUserAgent(const std::string& userAgent);

  /**
   * @copydoc Dali::WebEngine::LoadHtmlString()
   */
  void LoadHtmlString(const std::string& htmlString);

  /**
   * @copydoc Dali::WebEngine::LoadHtmlStringOverrideCurrentEntry()
   */
  bool LoadHtmlStringOverrideCurrentEntry(const std::string& html, const std::string& basicUri, const std::string& unreachableUrl);

  /**
   * @copydoc Dali::WebEngine::LoadContents()
   */
  bool LoadContents(const int8_t* contents, uint32_t contentSize, const std::string& mimeType, const std::string& encoding, const std::string& baseUri);

  /**
   * @copydoc Dali::WebEngine::Reload()
   */
  void Reload();

  /**
   * @copydoc Dali::WebEngine::ReloadWithoutCache()
   */
  bool ReloadWithoutCache();

  /**
   * @copydoc Dali::WebEngine::StopLoading()
   */
  void StopLoading();

  /**
   * @copydoc Dali::WebEngine::Suspend()
   */
  void Suspend();

  /**
   * @copydoc Dali::WebEngine::Resume()
   */
  void Resume();

  /**
   * @copydoc Dali::WebEngine::SuspendNetworkLoading()
   */
  void SuspendNetworkLoading();

  /**
   * @copydoc Dali::WebEngine::ResumeNetworkLoading()
   */
  void ResumeNetworkLoading();

  /**
   * @copydoc Dali::WebEngine::AddCustomHeader()
   */
  bool AddCustomHeader(const std::string& name, const std::string& value);

  /**
   * @copydoc Dali::WebEngine::RemoveCustomHeader()
   */
  bool RemoveCustomHeader(const std::string& name);

  /**
   * @copydoc Dali::WebEngine::StartInspectorServer()
   */
  uint32_t StartInspectorServer(uint32_t port);

  /**
   * @copydoc Dali::WebEngine::StopInspectorServer()
   */
  bool StopInspectorServer();

  /**
   * @copydoc Dali::WebEngine::ScrollBy()
   */
  void ScrollBy(int32_t deltaX, int32_t deltaY);

  /**
   * @copydoc Dali::WebEngine::ScrollEdgeBy()
   */
  bool ScrollEdgeBy(int32_t deltaX, int32_t deltaY);

  /**
   * @copydoc Dali::WebEngine::SetScrollPosition()
   */
  void SetScrollPosition(int32_t x, int32_t y);

  /**
   * @copydoc Dali::WebEngine::GetScrollPosition()
   */
  Dali::Vector2 GetScrollPosition() const;

  /**
   * @copydoc Dali::WebEngine::GetScrollSize()
   */
  Dali::Vector2 GetScrollSize() const;

  /**
   * @copydoc Dali::WebEngine::GetContentSize()
   */
  Dali::Vector2 GetContentSize() const;

  /**
   * @copydoc Dali::WebEngine::RegisterJavaScriptAlertCallback()
   */
  void RegisterJavaScriptAlertCallback(Dali::WebEnginePlugin::JavaScriptAlertCallback callback);

  /**
   * @copydoc Dali::WebEngine::JavaScriptAlertReply()
   */
  void JavaScriptAlertReply();

  /**
   * @copydoc Dali::WebEngine::RegisterJavaScriptConfirmCallback()
   */
  void RegisterJavaScriptConfirmCallback(Dali::WebEnginePlugin::JavaScriptConfirmCallback callback);

  /**
   * @copydoc Dali::WebEngine::JavaScriptConfirmReply()
   */
  void JavaScriptConfirmReply(bool confirmed);

  /**
   * @copydoc Dali::WebEngine::RegisterJavaScriptPromptCallback()
   */
  void RegisterJavaScriptPromptCallback(Dali::WebEnginePlugin::JavaScriptPromptCallback callback);

  /**
   * @copydoc Dali::WebEngine::JavaScriptPromptReply()
   */
  void JavaScriptPromptReply(const std::string& result);

  /**
   * @copydoc Dali::WebEngine::CreateHitTest()
   */
  std::unique_ptr<Dali::WebEngineHitTest> CreateHitTest(int32_t x, int32_t y, Dali::WebEngineHitTest::HitTestMode mode);

  /**
   * @copydoc Dali::WebEngine::CreateHitTestAsynchronously()
   */
  bool CreateHitTestAsynchronously(int32_t x, int32_t y, Dali::WebEngineHitTest::HitTestMode mode, Dali::WebEnginePlugin::WebEngineHitTestCreatedCallback callback);

  /**
   * @copydoc Dali::WebEngine::CanGoForward()
   */
  bool CanGoForward();

  /**
   * @copydoc Dali::WebEngine::GoForward()
   */
  void GoForward();

  /**
   * @copydoc Dali::WebEngine::CanGoBack()
   */
  bool CanGoBack();

  /**
   * @copydoc Dali::WebEngine::GoBack()
   */
  void GoBack();

  /**
   * @copydoc Dali::WebEngine::EvaluateJavaScript()
   */
  void EvaluateJavaScript(const std::string& script, Dali::WebEnginePlugin::JavaScriptMessageHandlerCallback resultHandler);

  /**
   * @copydoc Dali::WebEngine::AddJavaScriptMessageHandler()
   */
  void AddJavaScriptMessageHandler(const std::string& exposedObjectName, Dali::WebEnginePlugin::JavaScriptMessageHandlerCallback handler);

  /**
   * @copydoc Dali::WebEngine::AddJavaScriptEntireMessageHandler()
   */
  void AddJavaScriptEntireMessageHandler(const std::string& exposedObjectName, Dali::WebEnginePlugin::JavaScriptEntireMessageHandlerCallback handler);

  /**
   * @copydoc Dali::WebEngine::ClearAllTilesResources()
   */
  void ClearAllTilesResources();

  /**
   * @copydoc Dali::WebEngine::ClearHistory()
   */
  void ClearHistory();

  /**
   * @copydoc Dali::WebEngine::SetSize()
   */
  void SetSize(uint32_t width, uint32_t height);

  /**
   * @copydoc Dali::WebEngine::EnableMouseEvents()
   */
  void EnableMouseEvents(bool enabled);

  /**
   * @copydoc Dali::WebEngine::EnableKeyEvents()
   */
  void EnableKeyEvents(bool enabled);

  /**
   * @copydoc Dali::WebEngine::SetDocumentBackgroundColor()
   */
  void SetDocumentBackgroundColor(Dali::Vector4 color);

  /**
   * @copydoc Dali::WebEngine::ClearTilesWhenHidden()
   */
  void ClearTilesWhenHidden(bool cleared);

  /**
   * @copydoc Dali::WebEngine::SetTileCoverAreaMultiplier()
   */
  void SetTileCoverAreaMultiplier(float multiplier);

  /**
   * @copydoc Dali::WebEngine::EnableCursorByClient()
   */
  void EnableCursorByClient(bool enabled);

  /**
   * @copydoc Dali::WebEngine::GetSelectedText()
   */
  std::string GetSelectedText() const;

  /**
   * @copydoc Dali::WebEngine::SendTouchEvent()
   */
  bool SendTouchEvent(const Dali::TouchEvent& touch);

  /**
   * @copydoc Dali::WebEngine::SendKeyEvent()
   */
  bool SendKeyEvent(const Dali::KeyEvent& event);

  /**
   * @copydoc Dali::WebEngine::SetFocus()
   */
  void SetFocus(bool focused);

  /**
   * @copydoc Dali::WebEngine::SetImePositionAndAlignment()
   */
  bool SetImePositionAndAlignment(Dali::Vector2 position, int alignment);

  /**
   * @copydoc Dali::WebEngine::SetCursorThemeName()
   */
  void SetCursorThemeName(const std::string themeName);

  /**
   * @copydoc Dali::WebEngine::SetPageZoomFactor()
   */
  void SetPageZoomFactor(float zoomFactor);

  /**
   * @copydoc Dali::WebEngine::GetPageZoomFactor()
   */
  float GetPageZoomFactor() const;

  /**
   * @copydoc Dali::WebEngine::SetTextZoomFactor()
   */
  void SetTextZoomFactor(float zoomFactor);

  /**
   * @copydoc Dali::WebEngine::GetTextZoomFactor()
   */
  float GetTextZoomFactor() const;

  /**
   * @copydoc Dali::WebEngine::GetLoadProgressPercentage()
   */
  float GetLoadProgressPercentage() const;

  /**
   * @copydoc Dali::WebEngine::SetScaleFactor()
   */
  void SetScaleFactor(float scaleFactor, Dali::Vector2 point);

  /**
   * @copydoc Dali::WebEngine::GetScaleFactor()
   */
  float GetScaleFactor() const;

  /**
   * @copydoc Dali::WebEngine::ActivateAccessibility()
   */
  void ActivateAccessibility(bool activated);

  /**
   * @copydoc Dali::WebEngine::GetAccessibilityAddress()
   */
  Dali::Devel::Accessibility::Address GetAccessibilityAddress();

  /**
   * @copydoc Dali::WebEngine::SetVisibility()
   */
  bool SetVisibility(bool visible);

  /**
   * @copydoc Dali::WebEngine::HighlightText()
   */
  bool HighlightText(const std::string& text, Dali::WebEnginePlugin::FindOption options, uint32_t maxMatchCount);

  /**
   * @copydoc Dali::WebEngine::AddDynamicCertificatePath()
   */
  void AddDynamicCertificatePath(const std::string& host, const std::string& certPath);

  /**
   * @copydoc Dali::WebEngine::GetScreenshot()
   */
  Dali::PixelData GetScreenshot(Dali::BoundsInteger viewArea, float scaleFactor);

  /**
   * @copydoc Dali::WebEngine::GetScreenshotAsync()
   */
  bool GetScreenshotAsynchronously(Dali::BoundsInteger viewArea, float scaleFactor, Dali::WebEnginePlugin::ScreenshotCapturedCallback callback);

  /**
   * @copydoc Dali::WebEngine::IsVideoPlaying()
   */
  bool CheckVideoPlayingAsynchronously(Dali::WebEnginePlugin::VideoPlayingCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterGeolocationPermissionCallback()
   */
  void RegisterGeolocationPermissionCallback(Dali::WebEnginePlugin::GeolocationPermissionCallback callback);

  /**
   * @copydoc Dali::WebEngine::UpdateDisplayArea()
   */
  void UpdateDisplayArea(Dali::BoundsInteger displayArea);

  /**
   * @copydoc Dali::WebEngine::EnableVideoHole()
   */
  void EnableVideoHole(bool enabled);

  /**
   * @copydoc Dali::WebEngine::SendHoverEvent()
   */
  bool SendHoverEvent(const Dali::HoverEvent& event);

  /**
   * @copydoc Dali::WebEngine::SendWheelEvent()
   */
  bool SendWheelEvent(const Dali::WheelEvent& event);

  /**
   * @copydoc Dali::WebEngine::ExitFullscreen()
   */
  void ExitFullscreen();

  /**
   @copydoc Dali::WebEngine::RegisterFrameRenderedCallback()
   */
  void RegisterFrameRenderedCallback(Dali::WebEnginePlugin::WebEngineFrameRenderedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPageLoadStartedCallback()
   */
  void RegisterPageLoadStartedCallback(Dali::WebEnginePlugin::WebEnginePageLoadCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPageLoadInProgressCallback()
   */
  void RegisterPageLoadInProgressCallback(Dali::WebEnginePlugin::WebEnginePageLoadCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPageLoadFinishedCallback()
   */
  void RegisterPageLoadFinishedCallback(Dali::WebEnginePlugin::WebEnginePageLoadCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPageLoadErrorCallback()
   */
  void RegisterPageLoadErrorCallback(Dali::WebEnginePlugin::WebEnginePageLoadErrorCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterScrollEdgeReachedCallback()
   */
  void RegisterScrollEdgeReachedCallback(Dali::WebEnginePlugin::WebEngineScrollEdgeReachedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterOverScrolledCallback()
   */
  void RegisterOverScrolledCallback(Dali::WebEnginePlugin::WebEngineOverScrolledCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterUrlChangedCallback()
   */
  void RegisterUrlChangedCallback(Dali::WebEnginePlugin::WebEngineUrlChangedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterFormRepostDecidedCallback()
   */
  void RegisterFormRepostDecidedCallback(Dali::WebEnginePlugin::WebEngineFormRepostDecidedCallback callback);

  /**
   @copydoc Dali::WebEngine::RegisterConsoleMessageReceivedCallback()
   */
  void RegisterConsoleMessageReceivedCallback(Dali::WebEnginePlugin::WebEngineConsoleMessageReceivedCallback callback);

  /**
   @copydoc Dali::WebEngine::RegisterResponsePolicyDecidedCallback()
   */
  void RegisterResponsePolicyDecidedCallback(Dali::WebEnginePlugin::WebEngineResponsePolicyDecidedCallback callback);

  /**
   @copydoc Dali::WebEngine::RegisterNavigationPolicyDecidedCallback()
   */
  void RegisterNavigationPolicyDecidedCallback(Dali::WebEnginePlugin::WebEngineNavigationPolicyDecidedCallback callback);

  /**
   @copydoc Dali::WebEngine::RegisterNewWindowPolicyDecidedCallback()
   */
  void RegisterNewWindowPolicyDecidedCallback(Dali::WebEnginePlugin::WebEngineNewWindowPolicyDecidedCallback callback);

  /**
   @copydoc Dali::WebEngine::RegisterNewWindowCreatedCallback()
   */
  void RegisterNewWindowCreatedCallback(Dali::WebEnginePlugin::WebEngineNewWindowCreatedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterCertificateConfirmedCallback()
   */
  void RegisterCertificateConfirmedCallback(Dali::WebEnginePlugin::WebEngineCertificateCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterSslCertificateChangedCallback()
   */
  void RegisterSslCertificateChangedCallback(Dali::WebEnginePlugin::WebEngineCertificateCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterHttpAuthHandlerCallback()
   */
  void RegisterHttpAuthHandlerCallback(Dali::WebEnginePlugin::WebEngineHttpAuthHandlerCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterContextMenuShownCallback()
   */
  void RegisterContextMenuShownCallback(Dali::WebEnginePlugin::WebEngineContextMenuShownCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterContextMenuHiddenCallback()
   */
  void RegisterContextMenuHiddenCallback(Dali::WebEnginePlugin::WebEngineContextMenuHiddenCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterFullscreenEnteredCallback()
   */
  void RegisterFullscreenEnteredCallback(Dali::WebEnginePlugin::WebEngineFullscreenEnteredCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterFullscreenExitedCallback()
   */
  void RegisterFullscreenExitedCallback(Dali::WebEnginePlugin::WebEngineFullscreenExitedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterTextFoundCallback()
   */
  void RegisterTextFoundCallback(Dali::WebEnginePlugin::WebEngineTextFoundCallback callback);

  /**
   * @copydoc Dali::WebEngine::GetPlainTextAsynchronously()
   */
  void GetPlainTextAsynchronously(Dali::WebEnginePlugin::PlainTextReceivedCallback callback);

  /**
   * @copydoc Dali::WebEngine::WebAuthenticationCancel()
   */
  void WebAuthenticationCancel();

  /**
   * @copydoc Dali::WebEngine::RegisterWebAuthDisplayQRCallback()
   */
  void RegisterWebAuthDisplayQRCallback(Dali::WebEnginePlugin::WebEngineWebAuthDisplayQRCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterWebAuthResponseCallback()
   */
  void RegisterWebAuthResponseCallback(Dali::WebEnginePlugin::WebEngineWebAuthResponseCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterFileChooserRequestedCallback()
   */
  void RegisterFileChooserRequestedCallback(Dali::WebEnginePlugin::WebEngineFileChooserRequestedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterWebProcessCrashedCallback()
   */
  void RegisterWebProcessCrashedCallback(Dali::WebEnginePlugin::WebEngineWebProcessCrashedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterUserMediaPermissionRequestCallback()
   */
  void RegisterUserMediaPermissionRequestCallback(Dali::WebEnginePlugin::WebEngineUserMediaPermissionRequestCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterDeviceConnectionChangedCallback()
   */
  void RegisterDeviceConnectionChangedCallback(Dali::WebEnginePlugin::WebEngineDeviceConnectionChangedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterDeviceListGetCallback()
   */
  void RegisterDeviceListGetCallback(Dali::WebEnginePlugin::WebEngineDeviceListGetCallback callback);

  /**
   * @copydoc Dali::WebEngine::FeedMouseWheel()
   */
  void FeedMouseWheel(bool yDirection, int step, int x, int y);

  /**
   * @copydoc Dali::WebEngine::SetVideoHole()
   */
  void SetVideoHole(bool enabled, bool isWaylandWindow);

  /**
   * @copydoc Dali::WebEngine::RemoveJavaScriptMessageHandler()
   */
  void RemoveJavaScriptMessageHandler(const std::string& exposedObjectName);

  /**
   * @copydoc Dali::WebEngine::RegisterPlaybackVideoReadyCallback()
   */
  void RegisterPlaybackVideoReadyCallback(Dali::WebEnginePlugin::WebEnginePlaybackVideoReadyCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPlaybackVideoStartedCallback()
   */
  void RegisterPlaybackVideoStartedCallback(Dali::WebEnginePlugin::WebEnginePlaybackVideoStartedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPlaybackVideoFinishedCallback()
   */
  void RegisterPlaybackVideoFinishedCallback(Dali::WebEnginePlugin::WebEnginePlaybackVideoFinishedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPlaybackVideoStoppedCallback()
   */
  void RegisterPlaybackVideoStoppedCallback(Dali::WebEnginePlugin::WebEnginePlaybackVideoStoppedCallback callback);

  /**
   * @copydoc Dali::WebEngine::RegisterPlaybackVideoPausedCallback()
   */
  void RegisterPlaybackVideoPausedCallback(Dali::WebEnginePlugin::WebEnginePlaybackVideoPausedCallback callback);

  const std::shared_ptr<void>& GetPluginLibrary() const
  {
    return mPluginLibrary;
  }
  /**
   * @copydoc Dali::WebEngine::InitializeNativeImageRendering()
   */
  bool InitializeNativeImageRendering(uint32_t width, uint32_t height, const std::string& locale, const std::string& timezoneId);
  /**
   * @copydoc Dali::WebEngine::InitializeDirectRendering()
   */
  Dali::WebEngineDirectRenderingConnection InitializeDirectRendering(uint32_t width, uint32_t height, const std::string& locale, const std::string& timezoneId);
  bool CreateView(const Dali::WebEngineProfilePtr& profile, const Dali::WebEngineProfileApi& api, void* token, uint32_t width, uint32_t height);
  Dali::WebEngineDirectRenderingConnection CreateDirectRenderingView(const Dali::WebEngineProfilePtr& profile, const Dali::WebEngineProfileApi& api, void* token, uint32_t width, uint32_t height);

  /// Event-thread completion: detach the retired state and destroy its plugin session.
  void DirectRenderingStopped(WebEngineDirectRenderingState& state);

private:
  /**
   * @brief Constructor with WebEngine type (0: Chromium, 1: LWE, otherwise: depend on system environment).
   */
  WebEngine(int32_t type);

  /**
   * @brief Destructor.
   */
  virtual ~WebEngine();

  // Undefined copy constructor
  WebEngine(const WebEngine& WebEngine);

  // Undefined assignment operator
  WebEngine& operator=(const WebEngine& WebEngine);

  /**
   * @brief Initialize member data.
   *
   * @return Whether the initialization succeed or not.
   */
  bool Initialize();

  /**
   * @brief Checks the engine and starts the runtime, applying legacy arguments when eligible.
   * @param[in] legacyArgumentCount Number of startup arguments supplied by the legacy Create() overload
   * @param[in] legacyArguments Legacy startup argument array, or nullptr if no arguments were supplied
   * @return Whether the runtime is ready for view creation
   */
  bool PrepareInitialization(uint32_t legacyArgumentCount = 0, const char* const* legacyArguments = nullptr);

  Dali::WebEngineDirectRenderingConnection ConnectDirectRendering(Dali::WebEngineDirectRenderingSessionPtr session);

private:
  Dali::WebEngineProfilePtr mProfile;
  std::shared_ptr<void> mPluginLibrary;
  void (*mDestroyPlugin)(Dali::WebEnginePlugin*) = nullptr;
  WebEngineDirectRenderingState* mDirectRenderingState{nullptr};
  bool                           mInitialized{false};
  Dali::WebEnginePlugin* mPlugin; ///< WebEnginePlugin instance
};

} // namespace Adaptor
} // namespace Internal

inline static Internal::Adaptor::WebEngine& GetImplementation(Dali::WebEngine& webEngine)
{
  DALI_ASSERT_ALWAYS(webEngine && "WebEngine handle is empty.");

  BaseObject& handle = webEngine.GetBaseObject();

  return static_cast<Internal::Adaptor::WebEngine&>(handle);
}

inline static const Internal::Adaptor::WebEngine& GetImplementation(const Dali::WebEngine& webEngine)
{
  DALI_ASSERT_ALWAYS(webEngine && "WebEngine handle is empty.");

  const BaseObject& handle = webEngine.GetBaseObject();

  return static_cast<const Internal::Adaptor::WebEngine&>(handle);
}

} //namespace DALI_NAMESPACE

#endif
