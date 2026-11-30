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
#include <dali/devel-api/adaptor-framework/vector-image-renderer.h>
#include <cstdlib>
#include <cstring>

using namespace Dali;

void utc_dali_vector_image_renderer_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_vector_image_renderer_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliVectorImageRendererRasterizePreMultipliedP(void)
{
  tet_infoline("A rasterized SVG holds pre-multiplied colors, and its pixel buffer declares it");

  // A half transparent red square that covers the whole image.
  const char* svg =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"8\" height=\"8\" viewBox=\"0 0 8 8\">"
    "<rect x=\"0\" y=\"0\" width=\"8\" height=\"8\" fill=\"#ff0000\" fill-opacity=\"0.5\"/>"
    "</svg>";

  Dali::Vector<uint8_t> data;
  data.ResizeUninitialized(strlen(svg) + 1u); // The parser expects a terminated string.
  memcpy(data.Begin(), svg, strlen(svg) + 1u);

  VectorImageRenderer renderer = VectorImageRenderer::New();
  DALI_TEST_CHECK(renderer.Load(data));

  Dali::PixelBuffer pixelBuffer = renderer.Rasterize(8u, 8u);
  DALI_TEST_CHECK(pixelBuffer);
  DALI_TEST_EQUALS(pixelBuffer.GetPixelFormat(), Pixel::RGBA8888, TEST_LOCATION);
  DALI_TEST_CHECK(pixelBuffer.IsAlphaPreMultiplied());

  // The declaration matches the pixels: red is scaled down by the alpha, not left at full intensity.
  const uint8_t* pixel = pixelBuffer.GetBuffer() + (4u * pixelBuffer.GetStrideBytes()) + (4u * 4u);
  const int      red   = pixel[0];
  const int      alpha = pixel[3];
  tet_printf("center pixel r:%d g:%d b:%d a:%d\n", pixel[0], pixel[1], pixel[2], pixel[3]);
  DALI_TEST_CHECK(alpha > 100 && alpha < 155);
  DALI_TEST_CHECK(abs(red - alpha) <= 2);

  END_TEST;
}
