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

#include <dali/internal/imaging/common/loader-png.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <new>

#include <png.h>
#include <zlib.h>

#include <dali/integration-api/debug.h>
#include <dali/internal/imaging/common/image-operations.h>
#include <dali/internal/legacy/tizen/platform-capabilities.h>
#include <dali/internal/system/common/system-error-print.h>
#include <dali/public-api/images/pixel-buffer.h>

namespace DALI_NAMESPACE
{
namespace TizenPlatform
{
namespace
{
// simple class to enforce clean-up of PNG structures
struct auto_png
{
  auto_png(png_structp& _png, png_infop& _info)
  : png(_png),
    info(_info)
  {
  }

  ~auto_png()
  {
    if(NULL != png)
    {
      png_destroy_read_struct(&png, &info, NULL);
    }
  }

  png_structp& png;
  png_infop&   info;
}; // struct auto_png;

bool LoadPngHeader(FILE* fp, unsigned int& width, unsigned int& height, png_structp& png, png_infop& info)
{
  png_byte header[8] = {0};

  // Check header to see if it is a PNG file
  size_t size = fread(header, 1, 8, fp);
  if(DALI_UNLIKELY(size != 8))
  {
    DALI_LOG_ERROR("fread failed\n");
    DALI_PRINT_SYSTEM_ERROR_LOG();
    return false;
  }

  if(DALI_UNLIKELY(png_sig_cmp(header, 0, 8)))
  {
    DALI_LOG_ERROR("png_sig_cmp failed\n");
    return false;
  }

  png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);

  if(DALI_UNLIKELY(!png))
  {
    DALI_LOG_ERROR("Can't create PNG read structure\n");
    return false;
  }

  info = png_create_info_struct(png);
  if(DALI_UNLIKELY(!info))
  {
    DALI_LOG_ERROR("png_create_info_struct failed\n");
    return false;
  }

  png_set_expand(png);

  if(DALI_UNLIKELY(setjmp(png_jmpbuf(png))))
  {
    DALI_LOG_ERROR("error during png_init_io\n");
    return false;
  }

  png_init_io(png, fp);
  png_set_sig_bytes(png, 8);

  // read image info
  png_read_info(png, info);

  // dimensions
  width  = png_get_image_width(png, info);
  height = png_get_image_height(png, info);

  return true;
}

// Recursively read a power-of-two group of rows. Each level preserves the
// horizontal-then-vertical rounding and drops the odd edge just like DownscaleBitmap.
struct BoxRowReader
{
  png_structp                                               png;
  uint32_t                                                  width;
  uint32_t                                                  bytesPerPixel;
  decltype(&Internal::Platform::HalveScanlineInPlaceRGB888) halve;
  decltype(&Internal::Platform::AverageScanlines3)          average;

  void Read(uint32_t factor, uint8_t* output, uint8_t* scratch) const
  {
    if(factor == 1u)
    {
      png_read_row(png, output, nullptr);
      return;
    }

    const uint32_t childFactor = factor / 2u;
    const uint32_t childWidth  = width / childFactor;
    const size_t   childBytes  = childWidth * bytesPerPixel;
    uint8_t*       second      = scratch + childBytes;
    uint8_t*       nextLevel   = second + childBytes;
    Read(childFactor, scratch, nextLevel);
    Read(childFactor, second, nextLevel);
    halve(scratch, childWidth);
    halve(second, childWidth);
    average(scratch, second, output, childWidth / 2u);
  }
};

bool ReadScaledPng(png_structp png, const ImageDimensions& source, const ImageDimensions& desired, const Pixel::Format format, Dali::PixelBuffer& bitmap)
{
  using namespace Internal::Platform;
  const uint32_t bpp          = Pixel::GetBytesPerPixel(format);
  const uint32_t width        = source.GetWidth();
  const uint32_t height       = source.GetHeight();
  uint32_t       factor       = 1u;
  size_t         scratchBytes = 0u;
  while(width / (factor * 2u) >= desired.GetWidth() && height / (factor * 2u) >= desired.GetHeight())
  {
    scratchBytes += 2u * (width / factor) * bpp;
    factor *= 2u;
  }

  const ImageDimensions box(width / factor, height / factor);
  const ImageDimensions filtered  = FitToTargetRectangle(desired, box);
  const uint32_t        boxStride = box.GetWidth() * bpp;
  const size_t          workBytes = std::max<size_t>(scratchBytes, width * bpp);
  // Two rows suffice for bilinear interpolation. The BOX scratch levels in
  // total need less than four source rows, irrespective of the reduction.
  const bool                 linear = box != filtered;
  std::unique_ptr<uint8_t[]> work(new(std::nothrow) uint8_t[workBytes + (linear ? 2u * boxStride : 0u)]);
  auto                       output = Dali::PixelBuffer::New(filtered.GetWidth(), filtered.GetHeight(), format);
  if(!work || !output || !output.GetBuffer())
  {
    DALI_LOG_ERROR("Could not allocate scaled PNG buffers\n");
    return false;
  }

  // All owners are alive before setjmp. libpng errors can jump out of any row read.
  if(setjmp(png_jmpbuf(png)))
  {
    DALI_LOG_ERROR("Error reading scaled PNG rows\n");
    return false;
  }

  const bool         rgb = format == Pixel::RGB888;
  const BoxRowReader reader{png, width, bpp, rgb ? HalveScanlineInPlaceRGB888 : HalveScanlineInPlaceRGBA8888,
                            rgb ? AverageScanlines3 : AverageScanlinesRGBA8888};
  uint32_t           rowsRead = 0u;
  uint8_t*           dest     = output.GetBuffer();
  if(linear)
  {
    uint8_t*       previous = work.get() + workBytes;
    uint8_t*       current  = previous + boxStride;
    const uint32_t deltaY   = (static_cast<uint32_t>(box.GetHeight()) << 16u) / filtered.GetHeight();
    uint32_t       inY      = 0u;
    for(uint32_t y = 0; y < filtered.GetHeight(); ++y, inY += deltaY)
    {
      const uint32_t top    = inY >> 16u;
      const uint32_t bottom = std::min<uint32_t>(top + 1u, box.GetHeight() - 1u);
      while(rowsRead <= bottom)
      {
        std::swap(previous, current);
        reader.Read(factor, current, work.get());
        ++rowsRead;
      }
      LinearSampleRgbRow(top == bottom ? current : previous, current, box.GetWidth(), format, dest, filtered.GetWidth(), inY & 0xffffu);
      dest += output.GetStrideBytes();
    }
  }
  else
  {
    for(; rowsRead < box.GetHeight(); ++rowsRead)
    {
      reader.Read(factor, dest, work.get());
      dest += output.GetStrideBytes();
    }
  }

  // Finish decoding rows discarded by the filter, including an odd bottom edge.
  for(uint32_t y = rowsRead * factor; y < height; ++y)
  {
    png_read_row(png, work.get(), nullptr);
  }
  bitmap = CropAndPadBitmap(output, desired);
  return static_cast<bool>(bitmap);
}

bool ReadFullPng(png_structp png, uint8_t* pixels, unsigned int height, unsigned int stride)
{
  std::unique_ptr<png_bytep[]> rows(new(std::nothrow) png_bytep[height]);
  if(!rows)
  {
    DALI_LOG_ERROR("Could not allocate PNG row pointers\n");
    return false;
  }
  for(unsigned int y = 0; y < height; ++y)
  {
    rows[y] = pixels + static_cast<size_t>(y) * stride;
  }
  if(setjmp(png_jmpbuf(png)))
  {
    DALI_LOG_ERROR("Error reading PNG image\n");
    return false;
  }
  png_read_image(png, rows.get());
  return true;
}

} // namespace

bool LoadPngHeader(const Dali::ImageLoader::Input& input, unsigned int& width, unsigned int& height)
{
  png_structp png  = NULL;
  png_infop   info = NULL;
  auto_png    autoPng(png, info);

  bool success = LoadPngHeader(input.file, width, height, png, info);

  return success;
}

bool LoadBitmapFromPng(const Dali::ImageLoader::Input& input, Dali::PixelBuffer& bitmap)
{
  png_structp png  = NULL;
  png_infop   info = NULL;
  auto_png    autoPng(png, info);

  unsigned int width, height;
  unsigned int bpp   = 0; // bytes per pixel
  bool         valid = false;

  // Load info from the header
  if(DALI_UNLIKELY(!LoadPngHeader(input.file, width, height, png, info)))
  {
    return false;
  }

  if(DALI_UNLIKELY(setjmp(png_jmpbuf(png))))
  {
    DALI_LOG_ERROR("error while preparing PNG imag\n");
    return false;
  }

  Pixel::Format pixelFormat = Pixel::RGBA8888;

  // decide pixel format
  unsigned int colordepth = png_get_bit_depth(png, info);

  // Ask PNGLib to convert high precision images into something we can use:
  if(colordepth == 16)
  {
    png_set_strip_16(png);
    colordepth = 8;
  }

  png_byte colortype = png_get_color_type(png, info);

  if(colortype == PNG_COLOR_TYPE_GRAY ||
     colortype == PNG_COLOR_TYPE_GRAY_ALPHA)
  {
    if(colortype == PNG_COLOR_TYPE_GRAY)
    {
      pixelFormat = Pixel::L8;
      if(png_get_valid(png, info, PNG_INFO_tRNS))
      {
        colortype = PNG_COLOR_TYPE_GRAY_ALPHA;
        /* expand transparency entry -> alpha channel if present */
        png_set_tRNS_to_alpha(png);
        pixelFormat = Pixel::LA88;
      }
    }
    else
    {
      pixelFormat = Pixel::LA88;
    }

    if(colordepth < 8)
    {
      /* expand gray (w/reduced bits) -> 8-bit RGB if necessary */
      png_set_expand_gray_1_2_4_to_8(png);
      /* pack all pixels to byte boundaries */
      png_set_packing(png);
    }
    valid = true;
  }
  else if(colortype == PNG_COLOR_TYPE_RGB)
  {
    switch(colordepth)
    {
      case 8:
      {
        pixelFormat = Pixel::RGB888;
        valid       = true;
        break;
      }
      case 5: /// @todo is this correct for RGB16 5-6-5 ?
      {
        pixelFormat = Pixel::RGB565;
        valid       = true;
        break;
      }
      default:
      {
        break;
      }
    }
  }
  else if(colortype == PNG_COLOR_TYPE_RGBA)
  {
    switch(colordepth)
    {
      case 8:
      {
        pixelFormat = Pixel::RGBA8888;
        valid       = true;
        break;
      }
      default:
      {
        break;
      }
    }
  }
  else if(colortype == PNG_COLOR_TYPE_PALETTE)
  {
    switch(colordepth)
    {
      case 1:
      {
        pixelFormat = Pixel::LA88;
        valid       = true;
        break;
      }

      case 2:
      case 4:
      case 8:
      {
        /* Expand paletted or RGB images with transparency to full alpha channels
         * so the data will be available as RGBA quartets. PNG_INFO_tRNS = 0x10
         */
        if(png_get_valid(png, info, PNG_INFO_tRNS) == 0x10)
        {
          pixelFormat = Pixel::RGBA8888;
          valid       = true;
        }
        else
        {
          pixelFormat = Pixel::RGB888;
          png_set_packing(png);
          png_set_packswap(png);
          png_set_palette_to_rgb(png);
          valid = true;
        }
        break;
      }
      default:
      {
        break;
      }
    }
  }

  if(DALI_UNLIKELY(!valid))
  {
    DALI_LOG_ERROR("Unsupported png format\n");
    return false;
  }

  // bytes per pixel
  bpp = Pixel::GetBytesPerPixel(pixelFormat);

  png_read_update_info(png, info);

  uint32_t rowBytes = static_cast<uint32_t>(png_get_rowbytes(png, info));

  unsigned int bufferWidth  = GetTextureDimension(width);
  unsigned int bufferHeight = GetTextureDimension(height);
  unsigned int stride       = bufferWidth * bpp;

  // not sure if this ever happens
  if(rowBytes > stride)
  {
    stride = GetTextureDimension(rowBytes);

    bpp = stride / bufferWidth;
    switch(bpp)
    {
      case 3:
        pixelFormat = Pixel::RGB888;
        break;
      case 4:
        pixelFormat = Pixel::RGBA8888;
        break;
      default:
        break;
    }
  }

  const auto& scaling = input.scalingParameters;
  if(scaling.samplingMode == SamplingMode::BOX_THEN_LINEAR &&
     png_get_interlace_type(png, info) == PNG_INTERLACE_NONE &&
     (pixelFormat == Pixel::RGB888 || pixelFormat == Pixel::RGBA8888) &&
     width <= std::numeric_limits<uint16_t>::max() && height <= std::numeric_limits<uint16_t>::max() &&
     rowBytes == width * Pixel::GetBytesPerPixel(pixelFormat))
  {
    const ImageDimensions source(width, height);
    const ImageDimensions desired = Internal::Platform::CalculateDesiredDimensions(source, scaling.dimensions);
    if(desired.GetWidth() && desired.GetHeight() && (desired.GetWidth() < width || desired.GetHeight() < height))
    {
      return ReadScaledPng(png, source, desired, pixelFormat, bitmap);
    }
  }

  // decode the whole image into bitmap buffer
  auto pixels = (bitmap = Dali::PixelBuffer::New(bufferWidth, bufferHeight, pixelFormat)).GetBuffer();

  if(!pixels)
  {
    DALI_LOG_ERROR("PixelBuffer couldn't be created\n");
    return false;
  }

  return ReadFullPng(png, pixels, height, stride);
}

// simple class to enforce clean-up of PNG structures
struct AutoPngWrite
{
  AutoPngWrite(png_structp& _png, png_infop& _info)
  : png(_png),
    info(_info)
  {
  }

  ~AutoPngWrite()
  {
    if(NULL != png)
    {
      png_destroy_write_struct(&png, &info);
    }
  }

  png_structp& png;
  png_infop&   info;
}; // struct AutoPngWrite;

namespace
{
// Custom libpng write callbacks that buffer to a vector instead of a file:

/**
 * extern "C" linkage is used because this is a callback that we pass to a C
 * library which is part of the underlying platform and so potentially compiled
 * as C rather than C++.
 * @see http://stackoverflow.com/a/2594222
 * */
extern "C" void WriteData(png_structp png_ptr, png_bytep data, png_size_t length)
{
  DALI_ASSERT_DEBUG(png_ptr && data);
  if(!png_ptr || !data)
  {
    return;
  }
  // Make sure we don't try to propagate a C++ exception up the call stack of a pure C library:
  try
  {
    // Recover our buffer for writing into:
    Vector<unsigned char>* const encoded_img = static_cast<Vector<unsigned char>*>(png_get_io_ptr(png_ptr));
    if(encoded_img)
    {
      const Vector<unsigned char>::SizeType bufferSize = encoded_img->Count();
      encoded_img->ResizeUninitialized(bufferSize + length); //< Can throw OOM.
      unsigned char* const bufferBack = encoded_img->Begin() + bufferSize;
      memcpy(bufferBack, data, length);
    }
    else
    {
      DALI_LOG_ERROR("PNG buffer for write to memory was passed from libpng as null.\n");
    }
  }
  catch(...)
  {
    DALI_LOG_ERROR("C++ Exception caught\n");
  }
}

/** Override the flush with a NOP to prevent libpng trying cstdlib file io. */
extern "C" void FlushData(png_structp png_ptr)
{
#ifdef DEBUG_ENABLED
  Debug::LogMessageWithFunctionLine(Debug::INFO, "PNG Flush");
#endif // DEBUG_ENABLED
}

struct PngPixelFormat
{
  int      colorType;
  unsigned pixelBytes;
  bool     rgbaOrder;
};

PngPixelFormat GetPngPixelFormat(Pixel::Format pixelFormat)
{
  switch(pixelFormat)
  {
    case Pixel::L8:
      return {PNG_COLOR_TYPE_GRAY, 1, true};
    case Pixel::LA88:
      return {PNG_COLOR_TYPE_GRAY_ALPHA, 2, true};
    case Pixel::RGB888:
      return {PNG_COLOR_TYPE_RGB, 3, true};
    case Pixel::BGRA8888:
      return {PNG_COLOR_TYPE_RGB_ALPHA, 4, false};
    case Pixel::RGBA8888:
      return {PNG_COLOR_TYPE_RGB_ALPHA, 4, true};
    default:
      return {-1, 0, true};
  }
}
} // namespace

/**
 * Potential improvements:
 * 1. Detect <= 256 colours and write in palette mode.
 * 2. Detect grayscale (will early-out quickly for colour images).
 * 3. Store colour space / gamma correction info related to the device screen?
 *    http://www.libpng.org/pub/png/book/chapter10.html
 * 4. Refactor with callers to write straight through to disk and save keeping a big buffer around.
 * 5. Prealloc buffer (reserve) to input size / <A number greater than 2 (expexcted few realloc but without using lots of memory) | 1 (expected zero reallocs but using a lot of memory)>.
 * 6. Set the modification time with png_set_tIME(png_ptr, info_ptr, mod_time);
 * 7. If caller asks for no compression, bypass libpng and blat raw data to
 *    disk, topped and tailed with header/tail blocks.
 */
bool EncodeToPng(const unsigned char* const pixelBuffer, Vector<unsigned char>& encodedPixels, std::size_t width, std::size_t height, Pixel::Format pixelFormat)
{
  // Account for RGB versus BGR and presence of alpha in input pixels.
  const PngPixelFormat pngPixelFormat = GetPngPixelFormat(pixelFormat);
  if(pngPixelFormat.colorType < 0)
  {
    DALI_LOG_ERROR("Unsupported pixel format for encoding to PNG. Format enum : [%d]\n", pixelFormat);
    return false;
  }

  png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  if(DALI_UNLIKELY(!png_ptr))
  {
    DALI_LOG_ERROR("Fail to create png_structp for png version" PNG_LIBPNG_VER_STRING "\n");
    return false;
  }

  // Establish an error handler before calling libpng again.
  if(DALI_UNLIKELY(setjmp(png_jmpbuf(png_ptr))))
  {
    DALI_LOG_ERROR("Fail to png_create_info_struct\n");
    png_destroy_write_struct(&png_ptr, NULL);
    return false;
  }

  /* Allocate/initialize the image information data.  REQUIRED */
  png_infop info_ptr = png_create_info_struct(png_ptr);
  if(DALI_UNLIKELY(!info_ptr))
  {
    DALI_LOG_ERROR("Fail to create png_infop\n");
    png_destroy_write_struct(&png_ptr, NULL);
    return false;
  }

  /* Set error handling.  REQUIRED if you aren't supplying your own
   * error handling functions in the png_create_write_struct() call.
   */
  if(DALI_UNLIKELY(setjmp(png_jmpbuf(png_ptr))))
  {
    DALI_LOG_ERROR("Fail to png_jmpbuf\n");
    png_destroy_write_struct(&png_ptr, &info_ptr);
    return false;
  }

  // Since we are going to write to memory instead of a file, lets provide
  // libpng with a custom write function and ask it to pass back our
  // Vector buffer each time it calls back to flush data to "file":
  png_set_write_fn(png_ptr, &encodedPixels, WriteData, FlushData);

  // png_set_compression_level( png_ptr, Z_BEST_COMPRESSION);
  png_set_compression_level(png_ptr, Z_BEST_SPEED);
  // png_set_compression_level( png_ptr, Z_NO_COMPRESSION); //! We could just generate png directly without libpng in this case.

  // Explicitly limit the number of filters used per scanline to speed us up:
  // png_set_filter(png_ptr, 0, PNG_FILTER_NONE); ///!ToDo: Try this once baseline profile is in place.
  // PNG_FILTER_SUB   |
  // PNG_FILTER_UP    |
  // PNG_FILTER_AVE   |
  // PNG_FILTER_PAETH |
  // PNG_ALL_FILTERS);
  // Play with Zlib parameters in optimisation phase:
  // png_set_compression_mem_level(png_ptr, 8);
  // png_set_compression_strategy(png_ptr,
  // Z_DEFAULT_STRATEGY);
  // png_set_compression_window_bits(png_ptr, 15);
  // png_set_compression_method(png_ptr, 8);
  // png_set_compression_buffer_size(png_ptr, 8192)

  // Let lib_png know if the pixel bytes are in BGR(A) order:
  if(!pngPixelFormat.rgbaOrder)
  {
    png_set_bgr(png_ptr);
  }

  // Set the image information:
  const int interlace = PNG_INTERLACE_NONE;

  png_set_IHDR(png_ptr, info_ptr, static_cast<png_uint_32>(width), static_cast<png_uint_32>(height), 8, pngPixelFormat.colorType, interlace, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);

  // Start to output the PNG data to our buffer:
  png_write_info(png_ptr, info_ptr);

  // Walk the rows:
  const uint32_t  row_step = static_cast<uint32_t>(width * pngPixelFormat.pixelBytes);
  png_bytep       row_ptr  = const_cast<png_bytep>(pixelBuffer);
  const png_bytep row_end  = row_ptr + height * row_step;
  for(; row_ptr < row_end; row_ptr += row_step)
  {
    png_write_row(png_ptr, row_ptr);
  }

  /* It is REQUIRED to call this to finish writing the rest of the file */
  png_write_end(png_ptr, info_ptr);
  /* Clean up after the write, and free any memory allocated */
  png_destroy_write_struct(&png_ptr, &info_ptr);
  return true;
}

} // namespace TizenPlatform

} //namespace DALI_NAMESPACE
