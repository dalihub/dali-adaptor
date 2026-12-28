#ifndef DALI_INTERNAL_EGL_IMAGE_EXTENSIONS_H
#define DALI_INTERNAL_EGL_IMAGE_EXTENSIONS_H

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
#include <dali/public-api/images/pixel.h>

// INTERNAL INCLUDES
#include <dali/internal/graphics/common/egl-include.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
class EglImplementation;

/**
 * EglImageExtensions class provides EGL image extension support
 */
class EglImageExtensions
{
public:
  /**
   * Constructor
   */
  EglImageExtensions(EglImplementation* impl);

  /**
   * Destructor
   */
  ~EglImageExtensions();

public: // EGLImageKHR extension support
  /**
   * If the EGL Image extension is available this function returns a
   * EGLImageKHR
   * @param clientBuffer Client buffer to use for image creation
   * @return an object that holds a EGLImageKHR
   */
  void* CreateImageKHR(EGLClientBuffer clientBuffer);

  /**
   * If the EGL Image extension is available this function
   * destroys the a EGLImageKHR
   * @param eglImageKHR Object that holds a EGLImageKHR
   */
  void DestroyImageKHR(void* eglImageKHR);

  /**
   * defines a 2D texture
   * @param eglImageKHR Object that holds a EGLImageKHR
   */
  void TargetTextureKHR(void* eglImageKHR);

  /**
   * Get the functions for using ImageKHR
   */
  void InitializeEglImageKHR();

  /**
   * @brief Called once the EGL display is available.
   *
   * The constructor runs before EglImplementation has a display, so anything
   * that has to query EGL about the device waits for this.
   *
   * @note Called on the render thread, from EglGraphics::InitializeGraphicsAPI().
   */
  void OnDisplayInitialized();

private:
  EglImageExtensions(const EglImageExtensions&)            = delete; ///< Deleted copy constructor.
  EglImageExtensions& operator=(const EglImageExtensions&) = delete; ///< Deleted copy assignment operator.

  struct Impl;
  Impl* mImpl{nullptr};

  EglImplementation* mEglImplementation;

  bool mImageKHRInitialized;      ///< Flag for whether extended KHR functions loaded
  bool mImageKHRInitializeFailed; ///< Flag to avoid trying to reload extended KHR functions, if
                                  /// it fails the first time
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_EGL_IMAGE_EXTENSIONS_H
