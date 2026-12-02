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
#include <dali/internal/graphics/common/egl-image-extensions.h>

// EXTERNAL INCLUDES
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <GLES3/gl3.h>

#include <EGL/eglext.h>

#include <cstring>

#include <dali/integration-api/debug.h>

// INTERNAL INCLUDES
#include <dali/internal/graphics/gles/egl-implementation.h>
#include <dali/internal/graphics/linux/egl-image-extensions-linux-dma-buf.h>

namespace
{
// function pointers assigned in InitializeEglImageKHR
PFNEGLCREATEIMAGEKHRPROC            eglCreateImageKHRProc            = 0;
PFNEGLDESTROYIMAGEKHRPROC           eglDestroyImageKHRProc           = 0;
PFNGLEGLIMAGETARGETTEXTURE2DOESPROC glEGLImageTargetTexture2DOESProc = 0;

const char* EGL_KHR_IMAGE_PIXMAP = "EGL_KHR_image_pixmap";

DALI_INIT_TIME_CHECKER_FILTER(gTimeCheckerFilter, DALI_EGL_PERFORMANCE_LOG_THRESHOLD_TIME);
} // unnamed namespace

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
struct EglImageExtensions::Impl
{
  bool mIsPixmapExtensionSupported{false};
};

EglImageExtensions::EglImageExtensions(EglImplementation* eglImpl)
: mImpl(new Impl()),
  mEglImplementation(eglImpl),
  mImageKHRInitialized(false),
  mImageKHRInitializeFailed(false)
{
  DALI_ASSERT_ALWAYS(eglImpl && "EGL Implementation not instantiated");
}

EglImageExtensions::~EglImageExtensions()
{
  delete mImpl;
}

void* EglImageExtensions::CreateImageKHR(EGLClientBuffer clientBuffer)
{
  if(mImageKHRInitialized == false)
  {
    InitializeEglImageKHR();
  }

  if(mImageKHRInitialized == false)
  {
    return NULL;
  }

  if(!mImpl->mIsPixmapExtensionSupported)
  {
    return NULL;
  }

  // Use the EGL image extension
  const EGLint attribs[] =
    {
      EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};

  DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
  EGLImageKHR eglImage = eglCreateImageKHRProc(mEglImplementation->GetDisplay(),
                                               EGL_NO_CONTEXT,
                                               EGL_NATIVE_PIXMAP_KHR,
                                               clientBuffer,
                                               attribs);
  DALI_TIME_CHECKER_END_WITH_MESSAGE(gTimeCheckerFilter, "eglCreateImageKHRProc");

  if(EGL_NO_IMAGE_KHR == eglImage)
  {
    EGLint error = eglGetError();
    switch(error)
    {
      case EGL_SUCCESS:
      {
        break;
      }
      case EGL_BAD_DISPLAY:
      {
        DALI_LOG_ERROR("EGL_BAD_DISPLAY: Invalid EGLDisplay object\n");
        break;
      }
      case EGL_BAD_CONTEXT:
      {
        DALI_LOG_ERROR("EGL_BAD_CONTEXT: Invalid EGLContext object\n");
        break;
      }
      case EGL_BAD_PARAMETER:
      {
        DALI_LOG_ERROR("EGL_BAD_PARAMETER: Invalid target parameter or attribute in attrib_list\n");
        break;
      }
      case EGL_BAD_MATCH:
      {
        DALI_LOG_ERROR("EGL_BAD_MATCH: attrib_list does not match target\n");
        break;
      }
      case EGL_BAD_ACCESS:
      {
        DALI_LOG_ERROR("EGL_BAD_ACCESS: Previously bound off-screen, or EGLImage sibling error\n");
        break;
      }
      case EGL_BAD_ALLOC:
      {
        DALI_LOG_ERROR("EGL_BAD_ALLOC: Insufficient memory is available\n");
        break;
      }
      default:
      {
        DALI_LOG_ERROR("Unknown error. eglGetError return[0x%x]\n", error);
        break;
      }
    }
  }
  DALI_ASSERT_DEBUG(EGL_NO_IMAGE_KHR != eglImage && "X11Image::GlExtensionCreate eglCreateImageKHR failed!\n");

  return eglImage;
}

void EglImageExtensions::DestroyImageKHR(void* eglImageKHR)
{
  DALI_ASSERT_DEBUG(mImageKHRInitialized);

  if(!mImageKHRInitialized)
  {
    return;
  }

  if(eglImageKHR == NULL)
  {
    return;
  }

  EGLImageKHR eglImage = static_cast<EGLImageKHR>(eglImageKHR);

  DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
  EGLBoolean result = eglDestroyImageKHRProc(mEglImplementation->GetDisplay(), eglImage);
  DALI_TIME_CHECKER_END_WITH_MESSAGE(gTimeCheckerFilter, "eglDestroyImageKHRProc");

  if(EGL_FALSE == result)
  {
    EGLint error = eglGetError();
    switch(error)
    {
      case EGL_BAD_DISPLAY:
      {
        DALI_LOG_ERROR("EGL_BAD_DISPLAY: Invalid EGLDisplay object\n");
        break;
      }
      case EGL_BAD_PARAMETER:
      {
        DALI_LOG_ERROR("EGL_BAD_PARAMETER: eglImage is not a valid EGLImageKHR object created with respect to EGLDisplay\n");
        break;
      }
      case EGL_BAD_ACCESS:
      {
        DALI_LOG_ERROR("EGL_BAD_ACCESS: EGLImage sibling error\n");
        break;
      }
      default:
      {
        DALI_LOG_ERROR("Unknown error. eglGetError return[0x%x]\n", error);
        break;
      }
    }
  }
}

void EglImageExtensions::TargetTextureKHR(void* eglImageKHR)
{
  DALI_ASSERT_DEBUG(mImageKHRInitialized);

  if(eglImageKHR != NULL)
  {
    EGLImageKHR eglImage = static_cast<EGLImageKHR>(eglImageKHR);

#ifdef EGL_ERROR_CHECKING
    GLint glError = glGetError();
    if(GL_NO_ERROR != glError)
    {
      DALI_LOG_ERROR(" before glEGLImageTargetTexture2DOES returned error 0x%04x\n", glError);
    }
#endif

    DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
    glEGLImageTargetTexture2DOESProc(GL_TEXTURE_2D, reinterpret_cast<GLeglImageOES>(eglImage));
    DALI_TIME_CHECKER_END_WITH_MESSAGE(gTimeCheckerFilter, "glEGLImageTargetTexture2DOESProc");

#ifdef EGL_ERROR_CHECKING
    glError = glGetError();
    if(GL_NO_ERROR != glError)
    {
      DALI_LOG_ERROR(" glEGLImageTargetTexture2DOES returned error 0x%04x\n", glError);
    }
#endif
  }
}

void EglImageExtensions::OnDisplayInitialized()
{
  DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
  EglImageExtensionsLinuxDmaBuf::OnDisplayInitialized(*mEglImplementation);
  DALI_TIME_CHECKER_END_WITH_MESSAGE(gTimeCheckerFilter, "EglImageExtensionsLinuxDmaBuf::OnDisplayInitialized");
}

void EglImageExtensions::InitializeEglImageKHR()
{
  // avoid trying to reload extended KHR functions, if it fails the first time
  if(!mImageKHRInitializeFailed)
  {
    eglCreateImageKHRProc            = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR"));
    eglDestroyImageKHRProc           = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR"));
    glEGLImageTargetTexture2DOESProc = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
  }

  if(eglCreateImageKHRProc && eglDestroyImageKHRProc && glEGLImageTargetTexture2DOESProc)
  {
    mImageKHRInitialized = true;
  }
  else
  {
    mImageKHRInitializeFailed = true;
  }

  DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
  const char*       extensions = eglQueryString(mEglImplementation->GetDisplay(), EGL_EXTENSIONS);
  const std::string extensionStr(DALI_LIKELY(extensions) ? extensions : "");
  DALI_TIME_CHECKER_END_WITH_MESSAGE(gTimeCheckerFilter, "eglQueryString(EGL_EXTENSIONS)");

  auto found = extensionStr.find(EGL_KHR_IMAGE_PIXMAP);
  if(found != std::string::npos)
  {
    mImpl->mIsPixmapExtensionSupported = true;
  }
  else
  {
    DALI_LOG_ERROR("EGL_KHR_image_pixmap is unavailable; EGL_NATIVE_PIXMAP_KHR images are not supported\n");
  }
}

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE
