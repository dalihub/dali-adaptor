#pragma once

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

#include <dali/devel-api/adaptor-framework/web-engine/web-engine-context.h>
#include <cstdint>
#include <functional>

namespace DALI_NAMESPACE
{
/** Optional process controls exported by the browser plugin. */
struct WebEngineBrowserRuntimeApi
{
  bool (*isReady)();
  bool (*waitForReady)(uint32_t timeoutMs);
  void (*setWebSdiEnabled)(bool enabled);
};

/** Optional browser controls for a profile's native context. */
class WebEngineBrowserContext
{
public:
  virtual ~WebEngineBrowserContext() = default;

  virtual uint32_t StartInspectorServer(uint32_t port) = 0;
  virtual bool StopInspectorServer() = 0;
};

/**
 * Optional browser controls and notifications for a native view.
 * Before the native view is created or after WebEnginePlugin::Destroy(), controls have no effect and
 * RequestPageVisibility() returns false. Callback setters still store the callback.
 */
class WebEngineBrowserView
{
public:
  enum class PageVisibilityState
  {
    VISIBLE,
    HIDDEN,
    PRERENDER
  };

  virtual ~WebEngineBrowserView() = default;

  virtual bool RequestPageVisibility(PageVisibilityState state) = 0;
  virtual void SetAtkUsageAllowed(bool allowed) = 0;
  virtual void SetCloseRequestedCallback(std::function<void()> callback) = 0;
  virtual void SetImeOpenedCallback(std::function<void()> callback) = 0;
  virtual void SetImeClosedCallback(std::function<void()> callback) = 0;

  virtual void SetSoftwareAudioDecodingEnabled(bool enabled) = 0;
  virtual void SetMousePointerSupportEnabled(bool enabled) = 0;
};

/** Optional browser settings, implemented by the object returned from WebEnginePlugin::GetSettings(). */
class WebEngineBrowserSettings
{
public:
  virtual ~WebEngineBrowserSettings() = default;

  virtual void SetSubtitleNotificationsEnabled(bool enabled) = 0;
  virtual void SetMediaPlaybackNotificationsEnabled(bool enabled) = 0;
};
} // namespace DALI_NAMESPACE
