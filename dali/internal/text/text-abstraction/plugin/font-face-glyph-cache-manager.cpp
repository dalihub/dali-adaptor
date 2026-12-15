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

// CLASS HEADER
#include <dali/internal/text/text-abstraction/plugin/font-face-glyph-cache-manager.h>

// INTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <dali/internal/imaging/common/image-operations.h>
#include <dali/internal/text/text-abstraction/plugin/font-client-utils.h>
#include <dali/internal/text/text-abstraction/plugin/font-face-manager.h>

// EXTERNAL INCLUDES
#include FT_BITMAP_H

#if defined(DEBUG_ENABLED)
extern Dali::Integration::Log::Filter* gFontClientLogFilter;
#endif

namespace DALI_NAMESPACE::TextAbstraction::Internal
{
namespace
{
constexpr uint32_t THRESHOLD_WIDTH_FOR_RLE4_COMPRESSION = 8; // The smallest width of glyph that we use RLE4 method.
} // namespace

GlyphCacheManager::GlyphCacheManager(std::size_t maxNumberOfGlyphCache)
: mGlyphCacheMaxSize(maxNumberOfGlyphCache),
  mLRUGlyphCache(mGlyphCacheMaxSize)
{
  DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "FontClient::Plugin::GlyphCacheManager Create with maximum size : %d\n", static_cast<int>(mGlyphCacheMaxSize));
}

GlyphCacheManager::~GlyphCacheManager()
{
  ClearCache();
}

bool GlyphCacheManager::GetGlyphCacheDataFromIndex(
  const FT_Face         freeTypeFace,
  const PointSize26Dot6 requestedPointSize,
  const GlyphIndex      index,
  const FT_Int32        flag,
  const bool            isBoldRequired,
  const std::size_t     variationsHash,
  GlyphCacheDataPtr&    glyphDataPtr,
  FT_Error&             error,
  bool                  allowLoad)
{
  // Append some error value here instead of FT_Err_Ok.
  error = static_cast<FT_Error>(-1);

  const GlyphCacheKey key  = GlyphCacheKey(freeTypeFace, requestedPointSize, index, flag, isBoldRequired, variationsHash);
  auto                iter = mLRUGlyphCache.Find(key);

  if(iter == mLRUGlyphCache.End())
  {
    // A failed size/strike activation cannot supply a new glyph for this key.
    // Do not evict a valid entry or cache a failure; a later request can load it.
    if(!allowLoad)
    {
      glyphDataPtr.reset();
      return false;
    }

    // If cache size is full, remove oldest glyph.
    if(mLRUGlyphCache.IsFull())
    {
      auto removedData = mLRUGlyphCache.Pop();

      DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "FontClient::Plugin::GlyphCacheManager::GetGlyphCacheDataFromIndex. Remove oldest cache for glyph : %p\n", removedData->mGlyph);
    }

    // Create new GlyphCacheData.
    glyphDataPtr = std::make_shared<GlyphCacheData>();

    GlyphCacheData& glyphData = *glyphDataPtr.get();

    const bool loadSuccess = LoadGlyphDataFromIndex(freeTypeFace, index, flag, isBoldRequired, glyphData, error);
    if(loadSuccess)
    {
      // Copy and cached data.
      mLRUGlyphCache.Push(key, glyphDataPtr);

      DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "FontClient::Plugin::GlyphCacheManager::GetGlyphCacheDataFromIndex. Create cache for face : %p, index : %u flag : %d isBold : %d isBitmap : %d, glyph : %p\n", freeTypeFace, index, static_cast<int>(flag), isBoldRequired, glyphData.mIsBitmap, glyphData.mGlyph);
    }

    return loadSuccess;
  }
  else
  {
    error = FT_Err_Ok;

    // We already notify that we use this glyph. And now, copy cached data.
    glyphDataPtr = mLRUGlyphCache.GetElement(iter);

    DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "FontClient::Plugin::GlyphCacheManager::GetGlyphCacheDataFromIndex. Find cache for face : %p, index : %u flag : %d isBold : %d isBitmap : %d, glyph : %p\n", freeTypeFace, index, static_cast<int>(flag), isBoldRequired, glyphDataPtr->mIsBitmap, glyphDataPtr->mGlyph);
    return true;
  }
}

void GlyphCacheManager::ResizeBitmapGlyph(
  const FT_Face         freeTypeFace,
  const PointSize26Dot6 requestedPointSize,
  const GlyphIndex      index,
  const FT_Int32        flag,
  const bool            isBoldRequired,
  const std::size_t     variationsHash,
  const uint32_t        desiredWidth,
  const uint32_t        desiredHeight)
{
  if(desiredWidth * desiredHeight <= 0)
  {
    // Skip this API if desired size is zero
    return;
  }
  FT_Error          error;
  GlyphCacheDataPtr glyphDataPtr;
  if(GetGlyphCacheDataFromIndex(freeTypeFace, requestedPointSize, index, flag, isBoldRequired, variationsHash, glyphDataPtr, error))
  {
    GlyphCacheData& glyphData = *glyphDataPtr.get();
    if(DALI_LIKELY(glyphData.mIsBitmap && glyphData.mBitmap))
    {
      const bool requiredResize = (glyphData.mBitmap->rows != desiredHeight) || (glyphData.mBitmap->width != desiredWidth);
      if(requiredResize)
      {
        const ImageDimensions inputDimensions(glyphData.mBitmap->width, glyphData.mBitmap->rows);
        const ImageDimensions desiredDimensions(desiredWidth, desiredHeight);

        uint8_t* desiredBuffer = nullptr;

        switch(glyphData.mBitmap->pixel_mode)
        {
          case FT_PIXEL_MODE_GRAY:
          {
            if(glyphData.mBitmap->pitch == static_cast<int>(glyphData.mBitmap->width))
            {
              desiredBuffer = (uint8_t*)malloc(desiredWidth * desiredHeight * sizeof(uint8_t)); // @note The caller is responsible for deallocating the bitmap data using free.

              if(DALI_UNLIKELY(!desiredBuffer))
              {
                DALI_LOG_ERROR("malloc is failed. request malloc size : %u x %u x 1\n", desiredWidth, desiredHeight);
              }
              else
              {
                // Resize bitmap here.
                const uint32_t inputStrideBytes = glyphData.mBitmap->width;
                Dali::Internal::Platform::LanczosSample1BPP(glyphData.mBitmap->buffer,
                                                            inputDimensions,
                                                            inputStrideBytes,
                                                            desiredBuffer,
                                                            desiredDimensions);
              }
            }
            break;
          }
#ifdef FREETYPE_BITMAP_SUPPORT
          case FT_PIXEL_MODE_BGRA:
          {
            if(glyphData.mBitmap->pitch == static_cast<int>(glyphData.mBitmap->width << 2u))
            {
              desiredBuffer = (uint8_t*)malloc((desiredWidth * desiredHeight * sizeof(uint8_t)) << 2u); // @note The caller is responsible for deallocating the bitmap data using free.

              if(DALI_UNLIKELY(!desiredBuffer))
              {
                DALI_LOG_ERROR("malloc is failed. request malloc size : %u x %u x 4\n", desiredWidth, desiredHeight);
              }
              else
              {
                // Resize bitmap here.
                const uint32_t inputStrideBytes = glyphData.mBitmap->width << 2u;
                Dali::Internal::Platform::LanczosSample4BPP(glyphData.mBitmap->buffer,
                                                            inputDimensions,
                                                            inputStrideBytes,
                                                            desiredBuffer,
                                                            desiredDimensions);
              }
            }
            break;
          }
#endif
          default:
          {
            DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GlyphCacheManager::ResizeBitmapGlyph. FontClient Unable to create Bitmap of this PixelType\n");
            break;
          }
        }

        if(desiredBuffer)
        {
          // Success to resize bitmap glyph.
          // Release origin bitmap buffer.
          free(glyphData.mBitmap->buffer);

          // Replace as desired buffer and size.
          glyphData.mBitmap->buffer = desiredBuffer;
          glyphData.mBitmap->width  = desiredWidth;
          glyphData.mBitmap->rows   = desiredHeight;
          switch(glyphData.mBitmap->pixel_mode)
          {
            case FT_PIXEL_MODE_GRAY:
            {
              glyphData.mBitmap->pitch = desiredWidth;
              break;
            }
#ifdef FREETYPE_BITMAP_SUPPORT
            case FT_PIXEL_MODE_BGRA:
            {
              glyphData.mBitmap->pitch = desiredWidth << 2u;
              break;
            }
#endif
          }
        }
      }
    }
  }
}

void GlyphCacheManager::CacheRenderedGlyphBuffer(
  const FT_Face               freeTypeFace,
  const PointSize26Dot6       requestedPointSize,
  const GlyphIndex            index,
  const FT_Int32              flag,
  const bool                  isBoldRequired,
  const std::size_t           variationsHash,
  const FT_Bitmap&            srcBitmap,
  const CompressionPolicyType policy)
{
  if(srcBitmap.width * srcBitmap.rows <= 0)
  {
    // Skip this API if rendered bitmap size is zero
    return;
  }
  FT_Error          error;
  GlyphCacheDataPtr glyphDataPtr;
  if(GetGlyphCacheDataFromIndex(freeTypeFace, requestedPointSize, index, flag, isBoldRequired, variationsHash, glyphDataPtr, error))
  {
    GlyphCacheData& glyphData = *glyphDataPtr.get();
    if(DALI_LIKELY(!glyphData.mIsBitmap && glyphData.mRenderedBuffer == nullptr))
    {
      glyphData.mRenderedBuffer = new TextAbstraction::GlyphBufferData();
      if(DALI_UNLIKELY(!glyphData.mRenderedBuffer))
      {
        DALI_LOG_ERROR("Allocate GlyphBufferData failed\n");
        return;
      }

      TextAbstraction::GlyphBufferData& renderBuffer = *glyphData.mRenderedBuffer;

      // Set basic informations.
      renderBuffer.width  = srcBitmap.width;
      renderBuffer.height = srcBitmap.rows;

      switch(srcBitmap.pixel_mode)
      {
        case FT_PIXEL_MODE_GRAY:
        {
          renderBuffer.format = Pixel::L8;

          if(policy == CompressionPolicyType::SPEED)
          {
            // If policy is SPEED, we will not compress bitmap.
            renderBuffer.compressionType = TextAbstraction::GlyphBufferData::CompressionType::NO_COMPRESSION;
          }
          else
          {
            // If small enough glyph, compress as BPP4 method.
            if(srcBitmap.width < THRESHOLD_WIDTH_FOR_RLE4_COMPRESSION)
            {
              renderBuffer.compressionType = TextAbstraction::GlyphBufferData::CompressionType::BPP_4;
            }
            else
            {
              renderBuffer.compressionType = TextAbstraction::GlyphBufferData::CompressionType::RLE_4;
            }
          }

          const auto compressedBufferSize = TextAbstraction::GlyphBufferData::Compress(srcBitmap.buffer, renderBuffer);
          if(DALI_UNLIKELY(compressedBufferSize == 0u))
          {
            DALI_ASSERT_DEBUG(0 == "Compress failed at FT_PIXEL_MODE_GRAY");
            DALI_LOG_ERROR("Compress failed. Ignore cache\n");
            delete glyphData.mRenderedBuffer;
            glyphData.mRenderedBuffer = nullptr;
            return;
          }
          break;
        }
#ifdef FREETYPE_BITMAP_SUPPORT
        case FT_PIXEL_MODE_BGRA:
        {
          // Copy buffer without compress
          renderBuffer.compressionType = TextAbstraction::GlyphBufferData::CompressionType::NO_COMPRESSION;
          renderBuffer.format          = Pixel::BGRA8888;

          const auto compressedBufferSize = TextAbstraction::GlyphBufferData::Compress(srcBitmap.buffer, renderBuffer);
          if(DALI_UNLIKELY(compressedBufferSize == 0u))
          {
            DALI_ASSERT_DEBUG(0 == "Compress failed at FT_PIXEL_MODE_BGRA");
            DALI_LOG_ERROR("Compress failed. Ignore cache\n");
            delete glyphData.mRenderedBuffer;
            glyphData.mRenderedBuffer = nullptr;
            return;
          }
          break;
        }
#endif
        default:
        {
          DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GlyphCacheManager::CacheRenderedGlyphBuffer. FontClient Unable to create Bitmap of this PixelType\n");
          delete glyphData.mRenderedBuffer;
          glyphData.mRenderedBuffer = nullptr;
          break;
        }
      }
    }
  }
}

bool GlyphCacheManager::CacheExternalGlyphBuffer(
  const FT_Face         freeTypeFace,
  const PointSize26Dot6 requestedPointSize,
  const GlyphIndex      index,
  const FT_Int32        flag,
  const bool            isBoldRequired,
  const std::size_t     variationsHash,
  uint8_t*              buffer,
  const uint32_t        width,
  const uint32_t        height,
  const uint32_t        stride,
  const Pixel::Format   format,
  const bool            overwrite)
{
  if(!buffer || width == 0 || height == 0)
  {
    DALI_LOG_ERROR("CacheExternalGlyphBuffer invalid params\n");
    free(buffer); // Take ownership even on failure
    return false;
  }

  if(format != Pixel::BGRA8888)
  {
    DALI_LOG_ERROR("CacheExternalGlyphBuffer unsupported format (only BGRA8888)\n");
    free(buffer);
    return false;
  }

  if(stride != width * 4u)
  {
    DALI_LOG_ERROR("CacheExternalGlyphBuffer unsupported stride (must be width*4)\n");
    free(buffer);
    return false;
  }

  FT_Error          error;
  GlyphCacheDataPtr glyphDataPtr;
  if(GetGlyphCacheDataFromIndex(freeTypeFace, requestedPointSize, index, flag, isBoldRequired, variationsHash, glyphDataPtr, error))
  {
    GlyphCacheData& glyphData = *glyphDataPtr.get();
    if(glyphData.mRenderedBuffer != nullptr)
    {
      if(!overwrite)
      {
        DALI_LOG_ERROR("CacheExternalGlyphBuffer existing buffer skip idx:%u\n", index);
        free(buffer);
        return false;
      }
      // Overwrite: delete existing rendered buffer
      delete glyphData.mRenderedBuffer;
      glyphData.mRenderedBuffer = nullptr;
    }

    glyphData.mRenderedBuffer = new TextAbstraction::GlyphBufferData();
    if(DALI_UNLIKELY(!glyphData.mRenderedBuffer))
    {
      DALI_LOG_ERROR("CacheExternalGlyphBuffer allocate failed\n");
      free(buffer);
      return false;
    }

    TextAbstraction::GlyphBufferData& renderBuffer = *glyphData.mRenderedBuffer;
    renderBuffer.width                             = width;
    renderBuffer.height                            = height;
    renderBuffer.format                            = format;
    renderBuffer.compressionType                   = TextAbstraction::GlyphBufferData::CompressionType::NO_COMPRESSION;

    // Use Compress() consistent with existing CacheRenderedGlyphBuffer()
    const auto compressedBufferSize = TextAbstraction::GlyphBufferData::Compress(buffer, renderBuffer);
    free(buffer); // Free original external buffer after Compress copies it

    if(DALI_UNLIKELY(compressedBufferSize == 0u))
    {
      DALI_LOG_ERROR("CacheExternalGlyphBuffer Compress failed idx:%u\n", index);
      delete glyphData.mRenderedBuffer;
      glyphData.mRenderedBuffer = nullptr;
      return false;
    }

    return true;
  }
  else
  {
    DALI_LOG_ERROR("CacheExternalGlyphBuffer GetGlyphCacheData failed\n");
    free(buffer);
    return false;
  }
}

void GlyphCacheManager::RemoveGlyphFromFace(const FT_Face freeTypeFace)
{
#if defined(DEBUG_ENABLED)
  uint32_t removedItemCount = 0;
#endif

  auto endIter = mLRUGlyphCache.End();
  for(auto iter = mLRUGlyphCache.Begin(); iter != endIter;)
  {
    // Check whether this cached item has inputed freeTypeFace as key.
    auto keyFace = mLRUGlyphCache.GetKey(iter).mFreeTypeFace;
    if(keyFace == freeTypeFace)
    {
#if defined(DEBUG_ENABLED)
      ++removedItemCount;
#endif
      iter = mLRUGlyphCache.Erase(iter);
    }
    else
    {
      ++iter;
    }
  }

  DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "FontClient::Plugin::GlyphCacheManager::RemoveGlyphFromFace. Remove all cached glyph with face : %p, removed glyph count : %u\n", freeTypeFace, removedItemCount);
}

void GlyphCacheManager::ClearCache(const std::size_t remainCount)
{
  if(remainCount == 0u)
  {
    // Clear all cache.
    mLRUGlyphCache.Clear();
  }
  else
  {
    // While the cache count is bigger than remainCount, remove oldest glyph.
    while(mLRUGlyphCache.Count() > remainCount)
    {
      auto removedData = mLRUGlyphCache.Pop();

      DALI_LOG_INFO(gFontClientLogFilter, Debug::Verbose, "FontClient::Plugin::GlyphCacheManager::ClearCache[%zu / %zu]. Remove oldest cache for glyph : %p\n", mLRUGlyphCache.Count(), remainCount, removedData->mGlyph);
    }
  }
}

bool GlyphCacheManager::LoadGlyphDataFromIndex(
  const FT_Face    freeTypeFace,
  const GlyphIndex index,
  const FT_Int32   flag,
  const bool       isBoldRequired,
  GlyphCacheData&  glyphData,
  FT_Error&        error)
{
  error = FT_Load_Glyph(freeTypeFace, index, flag);
  if(FT_Err_Ok == error)
  {
    // TODO: Add environment-variable based verbose glyph load logging if needed.

    glyphData.mStyleFlags = freeTypeFace->style_flags;

    const bool isEmboldeningRequired = isBoldRequired && !(glyphData.mStyleFlags & FT_STYLE_FLAG_BOLD);
    if(isEmboldeningRequired)
    {
      // Does the software bold.
      FT_GlyphSlot_Embolden(freeTypeFace->glyph);
    }

    glyphData.mGlyphMetrics = freeTypeFace->glyph->metrics;
    glyphData.mIsBitmap     = false;
    // Load glyph
    error = FT_Get_Glyph(freeTypeFace->glyph, &glyphData.mGlyph);

    if(FT_Err_Ok == error && glyphData.mGlyph->format == FT_GLYPH_FORMAT_BITMAP)
    {
      // Copy original glyph infomation. Due to we use union, we should keep original handle.
      FT_Glyph bitmapGlyph = glyphData.mGlyph;

      // Copy rendered bitmap
      // TODO : Is there any way to keep bitmap buffer without copy?
      glyphData.mBitmap  = new FT_Bitmap();
      *glyphData.mBitmap = freeTypeFace->glyph->bitmap;

      // New allocate buffer
      size_t bufferSize = 0;
      switch(glyphData.mBitmap->pixel_mode)
      {
        case FT_PIXEL_MODE_GRAY:
        {
          if(glyphData.mBitmap->pitch == static_cast<int>(glyphData.mBitmap->width))
          {
            bufferSize = static_cast<size_t>(glyphData.mBitmap->width) * static_cast<size_t>(glyphData.mBitmap->rows);
          }
          break;
        }
#ifdef FREETYPE_BITMAP_SUPPORT
        case FT_PIXEL_MODE_BGRA:
        {
          if(glyphData.mBitmap->pitch == static_cast<int>(glyphData.mBitmap->width << 2u))
          {
            bufferSize = (static_cast<size_t>(glyphData.mBitmap->width) * static_cast<size_t>(glyphData.mBitmap->rows)) << 2u;
          }
          break;
        }
#endif
        default:
        {
          DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GlyphCacheManager::LoadGlyphDataFromIndex. FontClient Unable to create Bitmap of this PixelType\n");
          break;
        }
      }

      if(bufferSize > 0)
      {
        glyphData.mIsBitmap       = true;
        glyphData.mBitmap->buffer = (uint8_t*)malloc(bufferSize * sizeof(uint8_t)); // @note The caller is responsible for deallocating the bitmap data using free.
        if(DALI_UNLIKELY(!glyphData.mBitmap->buffer))
        {
          DALI_LOG_ERROR("malloc is failed. request malloc size : %zu\n", bufferSize * sizeof(uint8_t));
          delete glyphData.mBitmap;
          glyphData.mIsBitmap = false;
          glyphData.mBitmap   = nullptr;
          error               = static_cast<FT_Error>(-1);
        }
        else
        {
          memcpy(glyphData.mBitmap->buffer, freeTypeFace->glyph->bitmap.buffer, bufferSize);
        }
      }
      else
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GlyphCacheManager::LoadGlyphDataFromIndex. Bitmap glyph buffer size is zero\n");
        delete glyphData.mBitmap;
        glyphData.mIsBitmap = false;
        glyphData.mBitmap   = nullptr;
        error               = static_cast<FT_Error>(-1);
      }

      // Release glyph data.
      FT_Done_Glyph(bitmapGlyph);
    }

    if(DALI_LIKELY(FT_Err_Ok == error))
    {
      return true;
    }
    else
    {
      if(glyphData.mIsBitmap && glyphData.mBitmap)
      {
        DALI_LOG_INFO(gFontClientLogFilter, Debug::General, "FontClient::Plugin::GlyphCacheManager::LoadGlyphDataFromIndex. Some logic miss to release bitmap error case. Release bitmap memory here.\n");
        delete glyphData.mBitmap;
        glyphData.mIsBitmap = false;
        glyphData.mBitmap   = nullptr;
      }
      glyphData.mIsBitmap = false;
      glyphData.mGlyph    = nullptr;
    }
  }
  return false;
}

// GlyphCacheManager::GlyphCacheData

void GlyphCacheManager::GlyphCacheData::ReleaseGlyphData()
{
  if(mIsBitmap && mBitmap)
  {
    // Created FT_Bitmap object must be released with FT_Bitmap_Done
    // But, this class's mBitmap it not an actual FT_Bitmap object. So free buffer is enough.
    free(mBitmap->buffer); // This buffer created by malloc

    delete mBitmap;

    mIsBitmap = false;
    mBitmap   = nullptr;
  }
  else if(!mIsBitmap && mGlyph)
  {
    // Created FT_Glyph object must be released with FT_Done_Glyph
    FT_Done_Glyph(mGlyph);
    mGlyph = nullptr;
  }

  if(mRenderedBuffer)
  {
    delete mRenderedBuffer;
    mRenderedBuffer = nullptr;
  }

  mStyleFlags = 0;
}

GlyphCacheManager::GlyphCacheData::GlyphCacheData()
: mGlyph{nullptr},
  mGlyphMetrics{},
  mStyleFlags{0},
  mIsBitmap{false},
  mRenderedBuffer{nullptr}
{
}

GlyphCacheManager::GlyphCacheData::~GlyphCacheData()
{
  ReleaseGlyphData();
}

GlyphCacheManager::GlyphCacheData::GlyphCacheData(GlyphCacheData&& rhs) noexcept
: mGlyph{nullptr},
  mGlyphMetrics{},
  mStyleFlags{0},
  mIsBitmap{false},
  mRenderedBuffer{nullptr}
{
  *this = std::move(rhs);
}

GlyphCacheManager::GlyphCacheData& GlyphCacheManager::GlyphCacheData::operator=(GlyphCacheData&& rhs) noexcept
{
  // Self-assignment detection
  if(this == &rhs)
  {
    return *this;
  }

  // Delete self data first.
  ReleaseGlyphData();

  mIsBitmap = false;

  if(rhs.mIsBitmap && rhs.mBitmap)
  {
    mIsBitmap = true;
    mBitmap   = rhs.mBitmap;

    rhs.mIsBitmap = false;
    rhs.mBitmap   = nullptr;
  }
  else if(!rhs.mIsBitmap && rhs.mGlyph)
  {
    mIsBitmap = false;
    mGlyph    = rhs.mGlyph;

    rhs.mGlyph = nullptr;
  }
  else
  {
    mIsBitmap = false;
    mGlyph    = nullptr;
  }

  if(rhs.mRenderedBuffer)
  {
    mRenderedBuffer     = rhs.mRenderedBuffer;
    rhs.mRenderedBuffer = nullptr;
  }
  else
  {
    mRenderedBuffer = nullptr;
  }

  mStyleFlags = rhs.mStyleFlags;
  return *this;
}

} //namespace DALI_NAMESPACE::TextAbstraction::Internal
