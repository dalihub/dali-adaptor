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

#include <dali-test-suite-utils.h>

#include <dali/internal/imaging/common/image-loader.h>
#include <dali/internal/imaging/common/image-operations.h>
#include <dali/internal/imaging/common/loader-png.h>
#include <cstdio>
#include <cstring>
#include <memory>

using namespace Dali;

int UtcDaliPngDesiredSizeMatchesFullDecode(void)
{
  // Odd edges, transparency and a nonuniform pattern expose changes in rounding
  // or accidentally filtering an already scaled bitmap a second time.
  const uint32_t width  = 137u;
  const uint32_t height = 91u;
  for(auto format : {Pixel::RGB888, Pixel::RGBA8888})
  {
    auto original = PixelBuffer::New(width, height, format);
    for(uint32_t i = 0; i < original.GetBufferSize(); ++i)
    {
      original.GetBuffer()[i] = static_cast<uint8_t>(i * 37u + i / 13u);
    }
    Vector<unsigned char> encoded;
    DALI_TEST_CHECK(TizenPlatform::EncodeToPng(original.GetBuffer(), encoded, width, height, format));
    std::unique_ptr<FILE, int (*)(FILE*)> file(std::tmpfile(), &std::fclose);
    DALI_TEST_CHECK(file);
    DALI_TEST_CHECK(std::fwrite(encoded.Begin(), 1, encoded.Count(), file.get()) == encoded.Count());

    // The 120x120 request takes the full-decode path. Applying the crop twice loses another row.
    for(auto size : {ImageDimensions(17, 11), ImageDimensions(51, 33), ImageDimensions(90, 60), ImageDimensions(120, 120), ImageDimensions(0, 13), ImageDimensions(1, 1)})
    {
      const Integration::BitmapResourceType request(size, SamplingMode::BOX_THEN_LINEAR, false);
      // ApplyAttributesToBitmap can filter the reference buffer in place.
      auto reference = PixelBuffer::New(width, height, format);
      std::memcpy(reference.GetBuffer(), original.GetBuffer(), original.GetBufferSize());
      reference = Internal::Platform::ApplyAttributesToBitmap(reference, size, SamplingMode::BOX_THEN_LINEAR);
      DALI_TEST_CHECK(reference);

      std::rewind(file.get());
      PixelBuffer decoded;
      DALI_TEST_CHECK(TizenPlatform::ImageLoader::ConvertStreamToBitmap(request, "test.png", file.get(), decoded));
      std::rewind(file.get());
      std::vector<PixelBuffer> planes;
      DALI_TEST_CHECK(TizenPlatform::ImageLoader::ConvertStreamToPlanes(request, "test.png", file.get(), planes));
      DALI_TEST_EQUALS(planes.size(), 1u, TEST_LOCATION);
      for(const auto& actual : {decoded, planes[0]})
      {
        DALI_TEST_EQUALS(actual.GetWidth(), reference.GetWidth(), TEST_LOCATION);
        DALI_TEST_EQUALS(actual.GetHeight(), reference.GetHeight(), TEST_LOCATION);
        DALI_TEST_EQUALS(actual.GetPixelFormat(), format, TEST_LOCATION);
        DALI_TEST_EQUALS(actual.GetBufferSize(), reference.GetBufferSize(), TEST_LOCATION);
        DALI_TEST_CHECK(std::memcmp(actual.GetBuffer(), reference.GetBuffer(), actual.GetBufferSize()) == 0);
      }
    }
  }
  END_TEST;
}

int UtcDaliPngDownscaleTruncatedImageDataN(void)
{
  std::unique_ptr<FILE, int (*)(FILE*)> source(std::fopen(TEST_IMAGE_DIR "/frac-32x64.png", "rb"), &std::fclose);
  std::unique_ptr<FILE, int (*)(FILE*)> truncated(std::tmpfile(), &std::fclose);
  DALI_TEST_CHECK(source && truncated);

  // The first 512 bytes of this RGB PNG include the header and part of its IDAT payload.
  unsigned char prefix[512];
  DALI_TEST_CHECK(std::fread(prefix, 1, sizeof(prefix), source.get()) == sizeof(prefix));
  DALI_TEST_CHECK(std::fwrite(prefix, 1, sizeof(prefix), truncated.get()) == sizeof(prefix));
  std::rewind(truncated.get());
  unsigned int width = 0, height = 0;
  DALI_TEST_CHECK(TizenPlatform::LoadPngHeader(ImageLoader::Input(truncated.get()), width, height));
  DALI_TEST_EQUALS(width, 32u, TEST_LOCATION);
  DALI_TEST_EQUALS(height, 64u, TEST_LOCATION);

  const Integration::BitmapResourceType request(ImageDimensions(8, 16), SamplingMode::BOX_THEN_LINEAR, false);
  PixelBuffer                           bitmap = PixelBuffer::New(1, 1, Pixel::RGB888);
  std::vector<PixelBuffer>              planes{bitmap};
  std::rewind(truncated.get());
  DALI_TEST_CHECK(!TizenPlatform::ImageLoader::ConvertStreamToBitmap(request, "test.png", truncated.get(), bitmap));
  DALI_TEST_CHECK(!bitmap);
  std::rewind(truncated.get());
  DALI_TEST_CHECK(!TizenPlatform::ImageLoader::ConvertStreamToPlanes(request, "test.png", truncated.get(), planes));
  DALI_TEST_CHECK(planes.empty());
  END_TEST;
}
