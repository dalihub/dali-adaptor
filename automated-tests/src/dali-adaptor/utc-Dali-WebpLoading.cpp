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
 */

#include <dali-test-suite-utils.h>
#include <dali/dali.h>
#include <dali/devel-api/adaptor-framework/animated-image-loading.h>

using namespace Dali;

namespace
{
// Static lossy WebP image, resolution: 200x100.
const char* gWebp_200_100 = TEST_RESOURCE_DIR "/webp-200x100.webp";

// Not a WebP image. PNG image, resolution: 34x34.
const char* gWebpPngImage = TEST_RESOURCE_DIR "/png-image.webp";

// Not an image file.
const char* gWebpNotImage = TEST_RESOURCE_DIR "/not-an-image.webp";
} // namespace

void utc_dali_webp_loading_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_webp_loading_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliWebpLoadingVisualFittingP(void)
{
  Dali::AnimatedImageLoading animatedImageLoading = Dali::AnimatedImageLoading::New(gWebp_200_100, true);

  Dali::PixelBuffer pixelBuffer = animatedImageLoading.LoadFrame(0u,
                                                                 ImageDimensions(50u, 50u),
                                                                 SamplingMode::BOX_THEN_LINEAR);

  DALI_TEST_CHECK(pixelBuffer);
  DALI_TEST_EQUALS(pixelBuffer.GetWidth(), 100u, TEST_LOCATION);
  DALI_TEST_EQUALS(pixelBuffer.GetHeight(), 50u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliWebpLoadingPlanesKeepAspectRatioP(void)
{
  Dali::AnimatedImageLoading     animatedImageLoading = Dali::AnimatedImageLoading::New(gWebp_200_100, true);
  std::vector<Dali::PixelBuffer> pixelBuffers;

  const bool loaded = animatedImageLoading.LoadFramePlanes(0u, pixelBuffers, ImageDimensions(50u, 50u));

  DALI_TEST_CHECK(loaded);
  DALI_TEST_CHECK(!pixelBuffers.empty());
  DALI_TEST_EQUALS(pixelBuffers[0].GetWidth(), 100u, TEST_LOCATION);
  DALI_TEST_EQUALS(pixelBuffers[0].GetHeight(), 50u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliWebpLoadingNonWebpImageP(void)
{
  tet_infoline("Test that the image which is not a webp is loaded as a single image");

  Dali::AnimatedImageLoading animatedImageLoading = Dali::AnimatedImageLoading::New(gWebpPngImage, true);

  ImageDimensions imageSize = animatedImageLoading.GetImageSize();
  DALI_TEST_EQUALS(imageSize.GetWidth(), 34u, TEST_LOCATION);
  DALI_TEST_EQUALS(imageSize.GetHeight(), 34u, TEST_LOCATION);
  DALI_TEST_EQUALS(animatedImageLoading.GetImageCount(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(animatedImageLoading.GetFrameInterval(0u), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(animatedImageLoading.HasLoadingSucceeded(), true, TEST_LOCATION);

  std::vector<Dali::PixelBuffer> pixelBuffers;
  DALI_TEST_EQUALS(animatedImageLoading.LoadFramePlanes(0u, pixelBuffers, ImageDimensions()), false, TEST_LOCATION);

  Dali::PixelBuffer pixelBuffer = animatedImageLoading.LoadFrame(0u);
  DALI_TEST_CHECK(pixelBuffer);
  DALI_TEST_EQUALS(pixelBuffer.GetWidth(), 34u, TEST_LOCATION);
  DALI_TEST_EQUALS(pixelBuffer.GetHeight(), 34u, TEST_LOCATION);

  // Load again with the desired size, after the resource is released.
  pixelBuffer = animatedImageLoading.LoadFrame(0u, ImageDimensions(17u, 17u), SamplingMode::BOX_THEN_LINEAR);
  DALI_TEST_CHECK(pixelBuffer);
  DALI_TEST_EQUALS(pixelBuffer.GetWidth(), 17u, TEST_LOCATION);
  DALI_TEST_EQUALS(pixelBuffer.GetHeight(), 17u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliWebpLoadingNotImageN(void)
{
  tet_infoline("Test that the file which is neither a webp nor an image is failed to load");

  Dali::AnimatedImageLoading animatedImageLoading = Dali::AnimatedImageLoading::New(gWebpNotImage, true);
  Dali::PixelBuffer          pixelBuffer          = animatedImageLoading.LoadFrame(0u);

  DALI_TEST_CHECK(!pixelBuffer);
  DALI_TEST_EQUALS(animatedImageLoading.HasLoadingSucceeded(), false, TEST_LOCATION);

  ImageDimensions imageSize = animatedImageLoading.GetImageSize();
  DALI_TEST_EQUALS(imageSize.GetWidth(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(imageSize.GetHeight(), 0u, TEST_LOCATION);

  END_TEST;
}
