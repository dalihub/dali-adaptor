#ifndef DALI_INTERNAL_WEBP_LOADING_H
#define DALI_INTERNAL_WEBP_LOADING_H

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
#include <dali/devel-api/common/vector-wrapper.h>
#include <dali/public-api/math/int-pair.h>
#include <dali/public-api/math/rect.h>
#include <cstdint>
#include <memory>

// INTERNAL INCLUDES
#include <dali/internal/imaging/common/animated-image-loading-impl.h>
#include <dali/public-api/dali-adaptor-common.h>

namespace DALI_NAMESPACE
{
class PixelData;
typedef Dali::Uint16Pair ImageDimensions;

namespace Internal
{
namespace Adaptor
{
/**
 * Class to manage loading frames of an animated webp in small chunks. Lazy initializes only when
 * data is actually needed.
 * Note, once the WEBP has loaded, the undecoded data will reside in memory until this object
 * is released. (This is to speed up frame loads, which would otherwise have to re-acquire the
 * data from disk)
 * If the file of the url is not a WEBP, it is loaded as a single non-animated image by the general image loaders.
 */
class WebPLoading : public Internal::Adaptor::AnimatedImageLoading
{
public:
  /**
   * Create a WebPLoading with the given url and resourceType.
   * @param[in] url The url of the webp image to load
   * @param[in] isLocalResource The true or false whether this is a local resource.
   * @return A newly created WebPLoading.
   */
  static AnimatedImageLoadingPtr New(const std::string& url, bool isLocalResource);

  /**
   * Create a WebPLoading with the given url and resourceType.
   * @param[in] fp The file pointer to be load.
   * @return A newly created WebPLoading.
   */
  static AnimatedImageLoadingPtr New(FILE* const fp);

  /**
   * @brief Creates an unreferenced implementation only for BaseHandle construction.
   * @warning Pass the result directly to a BaseHandle-derived handle constructor.
   * The returned reference count is zero; the constructor must acquire its first reference.
   * Use New() when an IntrusivePtr owner is required.
   */
  static DALI_INTERNAL WebPLoading* NewForBaseHandle(FILE* const fp);

  /**
   * @brief Load the next Frame of the animated image.
   *
   * @note This function will load the entire animated image into memory if not already loaded.
   * @param[in] frameIndex The frame counter to load. Will usually be the next frame.
   * @return Dali::PixelBuffer The loaded Dali::PixelBuffer. If loading is fail, return empty handle.
   */
  Dali::PixelBuffer LoadFrame(uint32_t frameIndex, ImageDimensions size) override;

  /**
   * @brief Load frame planes the image.
   *
   * @note This function will load the entire image into memory if not already loaded.
   * @param[in] frameIndex The frame index to load.
   * @param[out] pixelBuffers The loaded PixelBuffer list. If loading is fail, return empty list.
   * @param[in] size The width and height to fit the loaded image to.
   * @note This method is for static image. If the image is animated image, return empty pixelBuffers.
   * @return true if loading succeeded, false otherwise.
   */
  bool LoadFramePlanes(uint32_t frameIndex, std::vector<Dali::PixelBuffer>& pixelBuffers, ImageDimensions size) override;

  /**
   * @brief Get the size of a webp image.
   *
   * @return The width and height in pixels of the webp image.
   */
  ImageDimensions GetImageSize() const override;

  /**
   * @brief Get the number of frames in this webp.
   */
  uint32_t GetImageCount() const override;

  /**
   * @brief Get the frame interval of the frame index
   *
   * @note The frame is needed to be loaded before this function is called.
   *
   * @return The time interval between frameIndex and frameIndex + 1(microsecond).
   */
  uint32_t GetFrameInterval(uint32_t frameIndex) const override;

  /**
   * @brief Get the animated image file URL
   *
   * @return The URL string of the animated image file
   */
  std::string GetUrl() const override;

  /**
   * @brief Return whether the animated image loading is succeeded or not.
   *
   * @return True when the animated image loading is succeeded.
   */
  bool HasLoadingSucceeded() const override;

protected:
  /**
   * @brief Constructor
   *
   * Construct a Loader with the given URL
   * @param[in] url The url of the webp image to load
   * @param[in] isLocalResource The true or false whether this is a local resource.
   */
  WebPLoading(const std::string& url, bool isLocalResource);

  /**
   * @brief Constructor
   *
   * Construct a Loader with the given URL
   * @param[in] fp The file pointer to be load.
   */
  WebPLoading(FILE* const fp);

  /**
   * @brief Destructor
   */
  ~WebPLoading() override;

private:
  /**
   * @brief Decode Frame of the animated image.
   *
   * @param[in] frameIndex The frame counter to load. Will usually be the next frame.
   * @return Dali::PixelBuffer The loaded Dali::PixelBuffer. If loading is fail, return empty handle.
   */
  Dali::PixelBuffer DecodeFrame(uint32_t frameIndex);

private:
  struct Impl;
  Impl* mImpl;
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_WEBP_LOADING_H
