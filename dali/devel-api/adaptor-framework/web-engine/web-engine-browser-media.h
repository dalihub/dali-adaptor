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

#include <dali/public-api/common/dali-namespace.h>
#include <dali/public-api/math/rect.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace DALI_NAMESPACE
{
class WebEngineMediaPlaybackInfo;
class WebEngineDrmInitCompletionInfo;
struct WebEngineAudioTracksInfo;
struct WebEngineDrmInitData;
struct WebEngineDrmError;
struct WebEngineSubtitleData;
struct WebEngineSubtitleTrackInfo;
struct WebEngineDownloadableFontDescriptor;
struct WebEngineParentalRatingInfo;

/**
 * Optional media, DRM and subtitle controls and notifications for a native view.
 * Engines that do not support these features do not implement this interface.
 * Before the native view is created or after WebEnginePlugin::Destroy(), controls have no effect.
 * Callback setters still store the callback. Callbacks are invoked on the event thread.
 */
class WebEngineBrowserMediaView
{
public:
  /** Hardware decoder reported by the engine. */
  enum class HardwareDecoder
  {
    NONE,
    MAIN,
    SUB,
    BOTH
  };

  /** Hardware video decoder configuration of the device. */
  enum class HardwareDecoderCapability
  {
    UNKNOWN,
    SINGLE,
    DOUBLE_FHD,
    FHD_AND_UHD
  };

  virtual ~WebEngineBrowserMediaView() = default;

  /**
   * Sets the callback called when a media resource starts to load. The callback can set the outputs of the playback information.
   * @note New path for DALi UI. WebEnginePlugin has no legacy equivalent.
   */
  virtual void SetMediaPlaybackLoadStartedCallback(std::function<void(WebEngineMediaPlaybackInfo&)> callback) = 0;

  /**
   * Sets the callback called when the video of a media resource is ready.
   * @note New path for DALi UI. WebEnginePlugin has no legacy equivalent.
   */
  virtual void SetMediaPlaybackVideoReadyCallback(std::function<void(WebEngineMediaPlaybackInfo&)> callback) = 0;

  /**
   * Sets the callback called when a media resource is ready to play.
   * @note New path for DALi UI. It replaces WebEnginePlugin::RegisterPlaybackVideoReadyCallback(), which is kept for DALi Toolkit (NUI).
   */
  virtual void SetMediaPlaybackReadyCallback(std::function<void(WebEngineMediaPlaybackInfo&)> callback) = 0;

  /**
   * Sets the callback called when playback starts.
   * @note New path for DALi UI. It replaces WebEnginePlugin::RegisterPlaybackVideoStartedCallback(), which is kept for DALi Toolkit (NUI).
   */
  virtual void SetMediaPlaybackStartedCallback(std::function<void(WebEngineMediaPlaybackInfo&)> callback) = 0;

  /**
   * Sets the callback called when playback finishes.
   * @note New path for DALi UI. It replaces WebEnginePlugin::RegisterPlaybackVideoFinishedCallback(), which is kept for DALi Toolkit (NUI).
   */
  virtual void SetMediaPlaybackFinishedCallback(std::function<void(WebEngineMediaPlaybackInfo&)> callback) = 0;

  /**
   * Sets the callback called when playback stops.
   * @note New path for DALi UI. It replaces WebEnginePlugin::RegisterPlaybackVideoStoppedCallback(), which is kept for DALi Toolkit (NUI).
   */
  virtual void SetMediaPlaybackStoppedCallback(std::function<void(WebEngineMediaPlaybackInfo&)> callback) = 0;

  virtual void SetAudioTracksChangedCallback(std::function<void(const WebEngineAudioTracksInfo&)> callback) = 0;

  virtual void SetDrmInitDataReceivedCallback(std::function<void(const WebEngineDrmInitData&)> callback) = 0;
  virtual void SetDrmInitCompletedCallback(std::function<void(WebEngineDrmInitCompletionInfo&)> callback) = 0;
  virtual void SetDrmErrorCallback(std::function<void(const WebEngineDrmError&)> callback) = 0;

  virtual void SetMediaPlayerMessageReceivedCallback(std::function<void(const std::string& message)> callback) = 0;

  virtual void SetSubtitlePlaybackStartedCallback(std::function<void(const WebEngineSubtitleTrackInfo&)> callback) = 0;
  virtual void SetSubtitlePlaybackPausedCallback(std::function<void()> callback) = 0;
  virtual void SetSubtitlePlaybackResumedCallback(std::function<void()> callback) = 0;
  virtual void SetSubtitlePlaybackStoppedCallback(std::function<void()> callback) = 0;
  virtual void SetSubtitleVisibilityChangedCallback(std::function<void(bool visible)> callback) = 0;
  virtual void SetSubtitleSeekStartedCallback(std::function<void(double seconds)> callback) = 0;
  virtual void SetSubtitleSeekCompletedCallback(std::function<void()> callback) = 0;
  virtual void SetSubtitleDataReceivedCallback(std::function<void(const WebEngineSubtitleData&)> callback) = 0;
  virtual void SetSubtitleLanguages(const std::string& languages) = 0;

  virtual void SetDownloadableFontDescriptorReceivedCallback(std::function<void(const WebEngineDownloadableFontDescriptor&)> callback) = 0;

  /**
   * Sets the callback called when a media player requests a parental rating check.
   * The media player waits until SetParentalRatingCheckResult() is called with the media URL of the request.
   */
  virtual void SetParentalRatingCheckRequestedCallback(std::function<void(const WebEngineParentalRatingInfo&)> callback) = 0;
  virtual void SetParentalRatingCheckResult(const std::string& mediaUrl, bool passed) = 0;

  virtual void SetBroadcastDecoder(HardwareDecoder decoder) = 0;

  /** Returns UNKNOWN before the native view is created or after WebEnginePlugin::Destroy(). */
  virtual HardwareDecoderCapability GetHardwareDecoderCapability() = 0;

  virtual void ReleaseMediaPlayers() = 0;
  virtual void SetNextMediaForMediaSwitch(int32_t mediaId) = 0;
  virtual void PlayMedia(int32_t mediaId) = 0;
  virtual void PauseMedia(int32_t mediaId) = 0;
  virtual void SetMediaVisibility(int32_t mediaId, bool visible) = 0;
  virtual void SetMediaGeometry(const Dali::Rect<int32_t>& geometry) = 0;

  /** Returns the current media time in seconds, or 0 before the native view is created or after WebEnginePlugin::Destroy(). */
  virtual double GetMediaCurrentTime() = 0;

  /** Returns false on failure, before the native view is created or after WebEnginePlugin::Destroy(). */
  virtual bool SetActiveDrmSystem(const std::string& drmSystemId) = 0;

  /** Returns false on failure, before the native view is created or after WebEnginePlugin::Destroy(). */
  virtual bool SetMediaTranslatedUrl(const std::string& url) = 0;
};

/**
 * Media playback information delivered to a playback callback.
 * The object is valid only during the callback. Setters write the engine's synchronous outputs.
 */
class WebEngineMediaPlaybackInfo
{
public:
  virtual ~WebEngineMediaPlaybackInfo() = default;

  virtual std::string GetUrl() const = 0;
  virtual std::string GetMimeType() const = 0;
  virtual int32_t GetMediaId() const = 0;
  virtual WebEngineBrowserMediaView::HardwareDecoder GetDecoder() const = 0;
  virtual void SetTranslatedUrl(const std::string& url) = 0;
  virtual void SetDrmInfo(const std::string& drmInfo) = 0;
  virtual void SetMediaResourceAcquired(bool acquired) = 0;
};

/**
 * DRM initialization completion request delivered to a callback.
 * The object and the PSSH data are valid only during the callback.
 */
class WebEngineDrmInitCompletionInfo
{
public:
  virtual ~WebEngineDrmInitCompletionInfo() = default;

  virtual const uint8_t* GetPsshData() const = 0;
  virtual uint32_t GetPsshDataSize() const = 0;
  virtual void SetDecryptor(uint64_t decryptor) = 0;
};

/** Audio track count of a media. */
struct WebEngineAudioTracksInfo
{
  int32_t mediaId{0};
  uint32_t trackCount{0};
};

/** DRM initialization data copied from the engine. */
struct WebEngineDrmInitData
{
  int32_t dataType{0};
  std::vector<uint8_t> data;
};

/** DRM error copied from the engine. */
struct WebEngineDrmError
{
  int32_t code{0};
  std::string description;
};

/** Subtitle data copied from the engine, including any terminating null byte supplied by the engine. */
struct WebEngineSubtitleData
{
  int32_t trackId{0};
  double timestamp{0.0};
  std::vector<uint8_t> data;
};

/** Subtitle track whose playback started. */
struct WebEngineSubtitleTrackInfo
{
  int32_t id{0};
  std::string url;
  std::string language;
};

/** DASH font download descriptor copied from the engine. The fields are passed without interpretation. */
struct WebEngineDownloadableFontDescriptor
{
  std::string schemeIdUri;
  std::string value;
  std::string data;
  int32_t propertyType{0};
};

/** Parental rating check request copied from the engine. */
struct WebEngineParentalRatingInfo
{
  std::string rating;
  std::string mediaUrl;
};
} // namespace DALI_NAMESPACE
