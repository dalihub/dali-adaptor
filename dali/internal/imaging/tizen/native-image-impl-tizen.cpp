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

// CLASS HEADER
#include <dali/internal/imaging/tizen/native-image-impl-tizen.h>

// EXTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <dali/integration-api/gl-defines.h>
#include <tbm_surface_internal.h>
#include <cstring>

// INTERNAL INCLUDES
#include <dali/integration-api/adaptor-framework/render-surface-interface.h>
#include <dali/internal/adaptor/common/adaptor-impl.h>
#include <dali/internal/graphics/common/egl-image-extensions.h>
#include <dali/internal/graphics/gles-impl/egl-graphics-controller.h>
#include <dali/internal/graphics/gles/egl-graphics.h>
#include <dali/internal/imaging/tizen/tbm-surface-counter.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace
{
const char* SAMPLER_TYPE = "samplerExternalOES";

struct DeferredNativeImageResource
{
  DeferredNativeImageResource(EglImageExtensions*                                           inputImageExtensions,
                              void*                                                         inputEglImage,
                              tbm_surface_h                                                 inputResourceSurface,
                              std::shared_ptr<NativeImageResourceDestructionResultCallback> inputResultCallback)
  : imageExtensions(inputImageExtensions),
    eglImage(inputEglImage),
    resourceSurface(inputResourceSurface),
    resultCallback(std::move(inputResultCallback))
  {
    if(inputResourceSurface)
    {
      tbm_surface_internal_ref(inputResourceSurface);
    }
  }

  ~DeferredNativeImageResource()
  {
    if(resourceSurface)
    {
      tbm_surface_internal_unref(resourceSurface);
    }
  }

  void Discard()
  {
    if(eglImage)
    {
      imageExtensions->DestroyImageKHR(eglImage);
      eglImage = nullptr;
    }
  }

  void Release()
  {
    DALI_LOG_RELEASE_INFO("Deferred native image release completed. eglImage=%p resourceSurface=%p\n", eglImage, resourceSurface);
    Discard();
    resultCallback->Notify(DevelNativeImage::ResourceDestructionResult::SUCCESS);
  }

  EglImageExtensions*                                           imageExtensions{nullptr};
  void*                                                         eglImage{nullptr};
  tbm_surface_h                                                 resourceSurface{nullptr};
  std::shared_ptr<NativeImageResourceDestructionResultCallback> resultCallback;
};

// clang-format off
tbm_format FORMATS_BLENDING_REQUIRED[] = {
  TBM_FORMAT_ARGB4444, TBM_FORMAT_ABGR4444,
  TBM_FORMAT_RGBA4444, TBM_FORMAT_BGRA4444,
  TBM_FORMAT_RGBX5551, TBM_FORMAT_BGRX5551,
  TBM_FORMAT_ARGB1555, TBM_FORMAT_ABGR1555,
  TBM_FORMAT_RGBA5551, TBM_FORMAT_BGRA5551,
  TBM_FORMAT_ARGB8888, TBM_FORMAT_ABGR8888,
  TBM_FORMAT_RGBA8888, TBM_FORMAT_BGRA8888,
  TBM_FORMAT_ARGB2101010, TBM_FORMAT_ABGR2101010,
  TBM_FORMAT_RGBA1010102, TBM_FORMAT_BGRA1010102
};
// clang-format on

const int NUM_FORMATS_BLENDING_REQUIRED = 18;

} // namespace

NativeImageTizen* NativeImageTizen::New(uint32_t width, uint32_t height, Dali::NativeImage::ColorDepth depth, Any nativeImage)
{
  NativeImageTizen* image = new NativeImageTizen(width, height, depth, nativeImage);
  DALI_ASSERT_DEBUG(image && "NativeImage allocation failed.");

  if(image)
  {
    image->Initialize();
  }

  return image;
}

NativeImageTizen::NativeImageTizen(uint32_t width, uint32_t height, Dali::NativeImage::ColorDepth depth, Any nativeImage)
: mWidth(width),
  mHeight(height),
  mTbmSurface(NULL),
  mTbmBackSurface(NULL),
  mTbmFormat(0),
  mColorDepth(depth),
  mMutex(),
  mEglImageKHR(NULL),
  mEglGraphics(NULL),
  mEglImageExtensions(NULL),
  mResourceDestructionCallback(nullptr),
  mDeferredResultCallback(),
  mOwnTbmSurface(false),
  mBlendingRequired(false),
  mEglImageChanged(false),
  mSetSource(false),
  mIsBufferAcquired(false),
  mBackBufferEnabled(false),
  mOwnResourceDestructionCallback(false)
{
  DALI_ASSERT_ALWAYS(Dali::Adaptor::IsEventThread() && "Must be called from the event thread!");

  auto graphics = &(Adaptor::GetImplementation(Adaptor::Get()).GetGraphicsInterface());
  mEglGraphics  = static_cast<EglGraphics*>(graphics);

  mTbmSurface = GetSurfaceFromAny(nativeImage);

  if(mTbmSurface != NULL)
  {
    tbm_surface_internal_ref(mTbmSurface);
    mBlendingRequired = CheckBlending(tbm_surface_get_format(mTbmSurface));
    mWidth            = tbm_surface_get_width(mTbmSurface);
    mHeight           = tbm_surface_get_height(mTbmSurface);
  }
}

void NativeImageTizen::Initialize()
{
  if(mWidth == 0 || mHeight == 0)
  {
    return;
  }

  // Add to counter for external tbm_surface
  TbmSurfaceCounter::GetInstance().AddNativeImage();

  if(mTbmSurface != NULL)
  {
    return;
  }

  tbm_format format = TBM_FORMAT_RGB888;
  int        depth  = 0;

  switch(mColorDepth)
  {
    case Dali::NativeImage::COLOR_DEPTH_DEFAULT:
    {
      format = TBM_FORMAT_ARGB8888;
      depth  = 32;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_8:
    {
      format = TBM_FORMAT_C8;
      depth  = 8;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_16:
    {
      format = TBM_FORMAT_RGB565;
      depth  = 16;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_24:
    {
      format = TBM_FORMAT_RGB888;
      depth  = 24;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_32:
    {
      format = TBM_FORMAT_ARGB8888;
      depth  = 32;
      break;
    }
    default:
    {
      DALI_LOG_ERROR("Wrong color depth.\n");
      return;
    }
  }

  // set whether blending is required according to pixel format based on the depth
  /* default pixel format is RGB888
     If depth = 8, Pixel::A8;
     If depth = 16, Pixel::RGB565;
     If depth = 32, Pixel::RGBA8888 */
  mBlendingRequired = (depth == 32 || depth == 8);

  mTbmSurface    = tbm_surface_create(mWidth, mHeight, format);
  mOwnTbmSurface = true;
}

tbm_surface_h NativeImageTizen::GetSurfaceFromAny(Any source) const
{
  if(source.Empty())
  {
    return NULL;
  }

  if(source.IsType<tbm_surface_h>())
  {
    return AnyCast<tbm_surface_h>(source);
  }
  else
  {
    return NULL;
  }
}

void NativeImageTizen::DestroySurface()
{
  if(mTbmSurface)
  {
    if(mIsBufferAcquired)
    {
      Rect<uint32_t> emptyRect{};
      ReleaseBuffer(emptyRect);
    }
    if(mOwnTbmSurface)
    {
      if(tbm_surface_destroy(mTbmSurface) != TBM_SURFACE_ERROR_NONE)
      {
        DALI_LOG_ERROR("Failed to destroy tbm_surface\n");
      }
    }
    else
    {
      tbm_surface_internal_unref(mTbmSurface);
    }
    mTbmSurface = NULL;

    DestroyBackBuffer();

    TbmSurfaceCounter::GetInstance().RemoveNativeImage();
  }
}

NativeImageTizen::~NativeImageTizen()
{
  {
    std::scoped_lock lock(mMutex);
    ResetResourceDestructionCallback();
  }
  DestroySurface();
}

Any NativeImageTizen::GetNativeImage() const
{
  return Any(mTbmSurface);
}

bool NativeImageTizen::GetPixels(Dali::Vector<uint8_t>& pixbuf, uint32_t& width, uint32_t& height, Pixel::Format& pixelFormat) const
{
  std::scoped_lock lock(mMutex);
  if(mTbmSurface != NULL)
  {
    tbm_surface_info_s surface_info;

    if(tbm_surface_map(mTbmSurface, TBM_SURF_OPTION_READ, &surface_info) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to map tbm_surface\n");

      width  = 0;
      height = 0;

      return false;
    }

    tbm_format format = surface_info.format;
    uint32_t   stride = surface_info.planes[0].stride;
    uint8_t*   ptr    = surface_info.planes[0].ptr;

    width  = mWidth;
    height = mHeight;
    size_t lineSize;
    size_t offset;
    size_t cOffset;

    switch(format)
    {
      case TBM_FORMAT_RGB888:
      {
        lineSize    = width * 3;
        pixelFormat = Pixel::RGB888;
        pixbuf.ResizeUninitialized(lineSize * height);
        uint8_t* bufptr = &pixbuf[0];

        for(uint32_t r = 0; r < height; ++r, bufptr += lineSize)
        {
          for(uint32_t c = 0; c < width; ++c)
          {
            cOffset                 = c * 3;
            offset                  = cOffset + r * stride;
            *(bufptr + cOffset)     = ptr[offset + 2];
            *(bufptr + cOffset + 1) = ptr[offset + 1];
            *(bufptr + cOffset + 2) = ptr[offset];
          }
        }
        break;
      }
      case TBM_FORMAT_RGBA8888:
      {
        lineSize    = width * 4;
        pixelFormat = Pixel::RGBA8888;
        pixbuf.ResizeUninitialized(lineSize * height);
        uint8_t* bufptr = &pixbuf[0];

        for(uint32_t r = 0; r < height; ++r, bufptr += lineSize)
        {
          for(uint32_t c = 0; c < width; ++c)
          {
            cOffset                 = c * 4;
            offset                  = cOffset + r * stride;
            *(bufptr + cOffset)     = ptr[offset + 3];
            *(bufptr + cOffset + 1) = ptr[offset + 2];
            *(bufptr + cOffset + 2) = ptr[offset + 1];
            *(bufptr + cOffset + 3) = ptr[offset];
          }
        }
        break;
      }
      case TBM_FORMAT_ARGB8888:
      {
        lineSize    = width * 4;
        pixelFormat = Pixel::RGBA8888;
        pixbuf.ResizeUninitialized(lineSize * height);
        uint8_t* bufptr = &pixbuf[0];

        for(uint32_t r = 0; r < height; ++r, bufptr += lineSize)
        {
          for(uint32_t c = 0; c < width; ++c)
          {
            cOffset                 = c * 4;
            offset                  = cOffset + r * stride;
            *(bufptr + cOffset)     = ptr[offset + 2];
            *(bufptr + cOffset + 1) = ptr[offset + 1];
            *(bufptr + cOffset + 2) = ptr[offset];
            *(bufptr + cOffset + 3) = ptr[offset + 3];
          }
        }
        break;
      }
      default:
      {
        DALI_ASSERT_ALWAYS(0 && "Tbm surface has unsupported pixel format.\n");

        return false;
      }
    }

    if(tbm_surface_unmap(mTbmSurface) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to unmap tbm_surface\n");
    }

    return true;
  }

  DALI_LOG_ERROR("TBM surface does not exist.\n");

  width  = 0;
  height = 0;

  return false;
}

bool NativeImageTizen::SetPixels(uint8_t* pixbuf, const Pixel::Format& pixelFormat)
{
  std::scoped_lock lock(mMutex);
  if(mTbmSurface != NULL)
  {
    tbm_surface_info_s surface_info;

    if(tbm_surface_map(mTbmSurface, TBM_SURF_OPTION_READ | TBM_SURF_OPTION_WRITE, &surface_info) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to map tbm_surface\n");
      return false;
    }
    tbm_surface_internal_ref(mTbmSurface);

    if(pixelFormat != Pixel::Format::RGBA8888 && pixelFormat != Pixel::Format::RGB888)
    {
      DALI_LOG_ERROR("Not Supported PixelFormat\n");
      return false;
    }

    tbm_format format = surface_info.format;
    uint32_t   stride = surface_info.planes[0].stride;
    uint8_t*   ptr    = surface_info.planes[0].ptr;

    size_t lineSize;
    size_t inputBufferLinePixelSize = Dali::Pixel::GetBytesPerPixel(pixelFormat);

    switch(format)
    {
      case TBM_FORMAT_RGB888:
      {
        lineSize        = mWidth * inputBufferLinePixelSize;
        uint8_t* bufptr = &pixbuf[0];

        for(uint32_t r = 0; r < mHeight; ++r, bufptr += lineSize)
        {
          for(uint32_t c = 0; c < mWidth; ++c)
          {
            size_t sOffset  = c * inputBufferLinePixelSize;
            size_t dOffset  = c * 3;
            size_t offset   = dOffset + r * stride;
            ptr[offset + 2] = *(bufptr + sOffset);
            ptr[offset + 1] = *(bufptr + sOffset + 1);
            ptr[offset]     = *(bufptr + sOffset + 2);
          }
        }
        break;
      }
      case TBM_FORMAT_RGBA8888:
      {
        lineSize        = mWidth * inputBufferLinePixelSize;
        uint8_t* bufptr = &pixbuf[0];

        for(uint32_t r = 0; r < mHeight; ++r, bufptr += lineSize)
        {
          for(uint32_t c = 0; c < mWidth; ++c)
          {
            size_t sOffset  = c * inputBufferLinePixelSize;
            size_t dOffset  = c * 4;
            size_t offset   = dOffset + r * stride;
            ptr[offset + 3] = *(bufptr + sOffset);
            ptr[offset + 2] = *(bufptr + sOffset + 1);
            ptr[offset + 1] = *(bufptr + sOffset + 2);
            ptr[offset]     = (inputBufferLinePixelSize == 4) ? *(bufptr + sOffset + 3) : 0xFF;
          }
        }
        break;
      }
      case TBM_FORMAT_ARGB8888:
      {
        lineSize        = mWidth * inputBufferLinePixelSize;
        uint8_t* bufptr = &pixbuf[0];

        for(uint32_t r = 0; r < mHeight; ++r, bufptr += lineSize)
        {
          for(uint32_t c = 0; c < mWidth; ++c)
          {
            size_t sOffset  = c * inputBufferLinePixelSize;
            size_t dOffset  = c * 4;
            size_t offset   = dOffset + r * stride;
            ptr[offset + 2] = *(bufptr + sOffset);
            ptr[offset + 1] = *(bufptr + sOffset + 1);
            ptr[offset]     = *(bufptr + sOffset + 2);
            ptr[offset + 3] = (inputBufferLinePixelSize == 4) ? *(bufptr + sOffset + 3) : 0xFF;
          }
        }
        break;
      }
      default:
      {
        DALI_ASSERT_ALWAYS(0 && "Tbm surface has unsupported pixel format.\n");

        return false;
      }
    }

    if(tbm_surface_unmap(mTbmSurface) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to unmap tbm_surface\n");
    }
    tbm_surface_internal_unref(mTbmSurface);

    return true;
  }

  DALI_LOG_ERROR("TBM surface does not exist.\n");

  return false;
}

void NativeImageTizen::SetSource(Any source)
{
  std::scoped_lock lock(mMutex);

  DestroySurface();

  mOwnTbmSurface = false;
  mTbmSurface    = GetSurfaceFromAny(source);

  if(mTbmSurface != NULL)
  {
    TbmSurfaceCounter::GetInstance().AddNativeImage();

    mSetSource = true;
    tbm_surface_internal_ref(mTbmSurface);
    mBlendingRequired = CheckBlending(tbm_surface_get_format(mTbmSurface));
    mWidth            = tbm_surface_get_width(mTbmSurface);
    mHeight           = tbm_surface_get_height(mTbmSurface);

    if(mBackBufferEnabled)
    {
      DestroyBackBuffer();
      CreateBackBuffer();
    }
  }
}

bool NativeImageTizen::IsColorDepthSupported(Dali::NativeImage::ColorDepth colorDepth)
{
  uint32_t*  formats;
  uint32_t   formatNum;
  tbm_format format = TBM_FORMAT_RGB888;

  switch(colorDepth)
  {
    case Dali::NativeImage::COLOR_DEPTH_DEFAULT:
    {
      format = TBM_FORMAT_ARGB8888;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_8:
    {
      format = TBM_FORMAT_C8;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_16:
    {
      format = TBM_FORMAT_RGB565;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_24:
    {
      format = TBM_FORMAT_RGB888;
      break;
    }
    case Dali::NativeImage::COLOR_DEPTH_32:
    {
      format = TBM_FORMAT_ARGB8888;
      break;
    }
  }

  if(tbm_surface_query_formats(&formats, &formatNum))
  {
    for(uint32_t i = 0; i < formatNum; i++)
    {
      if(formats[i] == format)
      {
        free(formats);
        return true;
      }
    }
  }

  free(formats);
  return false;
}

bool NativeImageTizen::CreateResource()
{
  // If an EGL image exists, use it as it is without creating it.
  if(mEglImageKHR != NULL)
  {
    return true;
  }

  // casting from an unsigned int to a void *, which should then be cast back
  // to an unsigned int in the driver.
  EGLClientBuffer eglBuffer = mTbmBackSurface ? reinterpret_cast<EGLClientBuffer>(mTbmBackSurface) : reinterpret_cast<EGLClientBuffer>(mTbmSurface);
  if(!eglBuffer || !tbm_surface_internal_is_valid(mTbmSurface))
  {
    DALI_LOG_ERROR("Invalid surface\n");
    return false;
  }

  mEglImageExtensions = mEglGraphics->GetImageExtensions();
  DALI_ASSERT_DEBUG(mEglImageExtensions);

  mEglImageKHR = mEglImageExtensions->CreateImageKHR(eglBuffer);
  if(!mEglImageKHR)
  {
    DALI_LOG_ERROR("Fail to CreateImageKHR\n");
  }
  else
  {
    mEglImageChanged = true;
  }

  return mEglImageKHR != NULL;
}

void NativeImageTizen::DestroyResource()
{
  std::scoped_lock lock(mMutex);
  if(mResourceDestructionResultCallback && mEglImageKHR)
  {
    DALI_ASSERT_DEBUG(mEglImageExtensions);

    if(mDeferredResultCallback)
    {
      DALI_LOG_ERROR("Replacing a pending native image destruction callback. image=%p surface=%p\n", this, mTbmSurface);
      mDeferredResultCallback->Cancel();
    }

    // Move the active registration to the pending release. Keep a reference
    // so replacing the callback or destroying the image can cancel notification.
    mDeferredResultCallback        = std::move(mResourceDestructionResultCallback);
    tbm_surface_h resourceSurface  = mTbmBackSurface ? mTbmBackSurface : mTbmSurface;
    auto          deferredResource = std::make_shared<DeferredNativeImageResource>(mEglImageExtensions,
                                                                                   mEglImageKHR,
                                                                                   resourceSurface,
                                                                                   mDeferredResultCallback);
    if(DALI_LIKELY(!Graphics::EglGraphicsController::IsShuttingDown()))
    {
      auto& controller = static_cast<Graphics::EglGraphicsController&>(mEglGraphics->GetController());
      controller.ReleaseNativeImageResource(this,
                                            [deferredResource]()
      { deferredResource->Release(); },
                                            mTbmSurface,
                                            [callback = mDeferredResultCallback]()
      {
        if(callback)
        {
          callback->Notify(DevelNativeImage::ResourceDestructionResult::ERROR);
        }
      },
                                            [deferredResource]()
      { deferredResource->Discard(); });
      DALI_LOG_RELEASE_INFO("Deferred native image release registered. image=%p surface=%p resourceSurface=%p eglImage=%p\n", this, mTbmSurface, resourceSurface, mEglImageKHR);
    }
    else
    {
      // Shutdown discards imports without reporting GPU completion.
      deferredResource->Discard();
    }
    mEglImageKHR     = NULL;
    mEglImageChanged = true;
    return;
  }

  if(DALI_LIKELY(!Graphics::EglGraphicsController::IsShuttingDown()))
  {
    auto& controller = static_cast<Graphics::EglGraphicsController&>(mEglGraphics->GetController());
    controller.DiscardNativeImageResourceSync(this);
  }

  if(mEglImageKHR)
  {
    DALI_ASSERT_DEBUG(mEglImageExtensions);
    mEglImageExtensions->DestroyImageKHR(mEglImageKHR);
    mEglImageKHR     = NULL;
    mEglImageChanged = true;
  }

  if(mResourceDestructionResultCallback)
  {
    mResourceDestructionResultCallback->Notify(DevelNativeImage::ResourceDestructionResult::SUCCESS);
  }
  else if(mResourceDestructionCallback)
  {
    mResourceDestructionCallback->Trigger();
  }
}

uint32_t NativeImageTizen::TargetTexture()
{
  std::scoped_lock lock(mMutex);

  if(DALI_LIKELY(mEglImageExtensions && mEglImageKHR) && mEglImageChanged)
  {
    mEglImageExtensions->TargetTextureKHR(mEglImageKHR);
  }

  return 0;
}

Dali::NativeImageInterface::PrepareTextureResult NativeImageTizen::PrepareTexture()
{
  std::scoped_lock lock(mMutex);
  if(mSetSource)
  {
    // Destroy previous eglImage because use for new one.
    // if mEglImageKHR is not to be NULL here, it will not be updated with a new eglImage.
    if(mEglImageKHR)
    {
      DALI_ASSERT_DEBUG(mEglImageExtensions);
      mEglImageExtensions->DestroyImageKHR(mEglImageKHR);
      mEglImageKHR = NULL;
    }

    CreateResource();
  }

  Dali::NativeImageInterface::PrepareTextureResult result = Dali::NativeImageInterface::PrepareTextureResult::UNKNOWN_ERROR;
  if(DALI_LIKELY(mEglImageKHR))
  {
    result     = mSetSource ? Dali::NativeImageInterface::PrepareTextureResult::IMAGE_CHANGED : Dali::NativeImageInterface::PrepareTextureResult::NO_ERROR;
    mSetSource = false;
  }
  else
  {
    result = mEglImageExtensions ? Dali::NativeImageInterface::PrepareTextureResult::NOT_INITIALIZED_IMAGE : Dali::NativeImageInterface::PrepareTextureResult::NOT_INITIALIZED_GRAPHICS;
  }

  return result;
}

bool NativeImageTizen::ApplyNativeFragmentShader(std::string& shader, int mask)
{
  return mEglGraphics->ApplyNativeFragmentShader(shader, SAMPLER_TYPE, mask);
}

const char* NativeImageTizen::GetCustomSamplerTypename() const
{
  return SAMPLER_TYPE;
}

int NativeImageTizen::GetTextureTarget() const
{
  return GL_TEXTURE_EXTERNAL_OES;
}

Any NativeImageTizen::GetNativeImageHandle() const
{
  return GetNativeImage();
}

bool NativeImageTizen::SourceChanged() const
{
  std::scoped_lock lock(mMutex);
  if(mTbmBackSurface)
  {
    return mUpdatedArea.IsEmpty() ? false : true;
  }
  return true;
}

Rect<uint32_t> NativeImageTizen::GetUpdatedArea()
{
  std::scoped_lock lock(mMutex);
  Rect<uint32_t>   updatedArea{0, 0, mWidth, mHeight};
  if(!mUpdatedArea.IsEmpty() && mTbmSurface != NULL && mTbmBackSurface != NULL)
  {
    updatedArea = mUpdatedArea;

    tbm_surface_info_s info;
    if(tbm_surface_map(mTbmSurface, TBM_SURF_OPTION_READ | TBM_SURF_OPTION_WRITE, &info) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to map tbm_surface\n");
      return updatedArea;
    }

    tbm_surface_info_s backBufferInfo;
    if(tbm_surface_map(mTbmBackSurface, TBM_SURF_OPTION_READ | TBM_SURF_OPTION_WRITE, &backBufferInfo) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to map tbm_surface - backbuffer\n");
      tbm_surface_unmap(mTbmSurface);
      return updatedArea;
    }

    uint8_t* srcBuffer = info.planes[0].ptr;
    uint8_t* dstBuffer = backBufferInfo.planes[0].ptr;

    uint32_t stride        = info.planes[0].stride;
    uint32_t bytesPerPixel = info.bpp >> 3;

    srcBuffer += updatedArea.y * stride + updatedArea.x * bytesPerPixel;
    dstBuffer += updatedArea.y * stride + updatedArea.x * bytesPerPixel;

    // Copy to back buffer
    for(uint32_t y = 0; y < updatedArea.height; y++)
    {
      memcpy(dstBuffer, srcBuffer, updatedArea.width * bytesPerPixel);
      srcBuffer += stride;
      dstBuffer += stride;
    }

    tbm_surface_unmap(mTbmSurface);
    tbm_surface_unmap(mTbmBackSurface);

    // Reset the updated area
    mUpdatedArea.Set(0u, 0u, 0u, 0u);
  }
  return updatedArea;
}

bool NativeImageTizen::CheckBlending(tbm_format format)
{
  if(mTbmFormat != format)
  {
    for(int i = 0; i < NUM_FORMATS_BLENDING_REQUIRED; ++i)
    {
      if(format == FORMATS_BLENDING_REQUIRED[i])
      {
        mBlendingRequired = true;
        break;
      }
    }
    mTbmFormat = format;
  }

  return mBlendingRequired;
}

uint8_t* NativeImageTizen::AcquireBuffer(uint32_t& width, uint32_t& height, uint32_t& stride)
{
  mMutex.lock(); // We don't use std::scoped_lock here
  if(mTbmSurface != NULL)
  {
    tbm_surface_info_s info;

    if(tbm_surface_map(mTbmSurface, TBM_SURF_OPTION_READ | TBM_SURF_OPTION_WRITE, &info) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Fail to map tbm_surface\n");

      width  = 0;
      height = 0;

      mMutex.unlock();
      return NULL;
    }
    tbm_surface_internal_ref(mTbmSurface);
    mIsBufferAcquired = true;

    stride = info.planes[0].stride;
    width  = mWidth;
    height = mHeight;

    // The lock is held until ReleaseBuffer is called
    return info.planes[0].ptr;
  }
  mMutex.unlock();
  return NULL;
}

bool NativeImageTizen::ReleaseBuffer(const Rect<uint32_t>& updatedArea)
{
  bool ret = false;
  if(mTbmSurface != NULL)
  {
    if(mTbmBackSurface)
    {
      if(updatedArea.IsEmpty())
      {
        mUpdatedArea.Set(0, 0, mWidth, mHeight);
      }
      else
      {
        if(mUpdatedArea.IsEmpty())
        {
          mUpdatedArea = updatedArea;
        }
        else
        {
          mUpdatedArea.Merge(updatedArea);
        }
      }
    }

    ret = (tbm_surface_unmap(mTbmSurface) == TBM_SURFACE_ERROR_NONE);
    if(!ret)
    {
      DALI_LOG_ERROR("Fail to unmap tbm_surface\n");
    }
    tbm_surface_internal_unref(mTbmSurface);
    mIsBufferAcquired = false;
  }
  // Unlock the mutex locked by AcquireBuffer.
  mMutex.unlock();
  return ret;
}

void NativeImageTizen::SetResourceDestructionCallback(Dali::Extension::EventThreadCallback* callback, bool ownedCallback)
{
  std::scoped_lock lock(mMutex);
  ResetResourceDestructionCallback();
  mResourceDestructionCallback    = callback;
  mOwnResourceDestructionCallback = ownedCallback;
}

void NativeImageTizen::SetDeferredResourceDestruction(DevelNativeImage::ResourceDestructionCallback resultCallback)
{
  auto             notification = resultCallback ? std::make_shared<NativeImageResourceDestructionResultCallback>(std::move(resultCallback)) : nullptr;
  std::scoped_lock lock(mMutex);
  ResetResourceDestructionCallback();
  mResourceDestructionResultCallback = std::move(notification);
}

void NativeImageTizen::ResetResourceDestructionCallback()
{
  if(mDeferredResultCallback)
  {
    mDeferredResultCallback->Cancel();
    mDeferredResultCallback.reset();
  }
  if(mOwnResourceDestructionCallback)
  {
    delete mResourceDestructionCallback;
  }
  mResourceDestructionCallback    = nullptr;
  mOwnResourceDestructionCallback = false;
  ClearResourceDestructionResultCallback();
}

bool NativeImageTizen::CanReleaseSource()
{
  std::scoped_lock lock(mMutex);
  // A deferred fence holds the TBM surface, not a NativeImage reference. A
  // reference-count check alone therefore cannot establish GPU completion.
  return !mEglImageKHR && !mDeferredResultCallback;
}

const void* NativeImageTizen::GetResourceDestructionKey() const
{
  std::scoped_lock lock(mMutex);
  return mResourceDestructionResultCallback ? this : nullptr;
}

void NativeImageTizen::EnableBackBuffer(bool enable)
{
  std::scoped_lock lock(mMutex);
  if(enable != mBackBufferEnabled)
  {
    mBackBufferEnabled = enable;

    if(mBackBufferEnabled)
    {
      CreateBackBuffer();
    }
    else
    {
      DestroyBackBuffer();
    }
  }
}

void NativeImageTizen::CreateBackBuffer()
{
  if(!mTbmBackSurface && mTbmSurface)
  {
    mTbmBackSurface = tbm_surface_create(mWidth, mHeight, tbm_surface_get_format(mTbmSurface));
    TbmSurfaceCounter::GetInstance().AddBackBufferSurface();
  }
}

void NativeImageTizen::DestroyBackBuffer()
{
  if(mTbmBackSurface)
  {
    if(tbm_surface_destroy(mTbmBackSurface) != TBM_SURFACE_ERROR_NONE)
    {
      DALI_LOG_ERROR("Failed to destroy tbm_surface\n");
    }
    mTbmBackSurface = NULL;

    TbmSurfaceCounter::GetInstance().RemoveBackBufferSurface();
  }
}

void NativeImageTizen::PostRender()
{
  std::scoped_lock lock(mMutex);
  mEglImageChanged = false;
}

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE
