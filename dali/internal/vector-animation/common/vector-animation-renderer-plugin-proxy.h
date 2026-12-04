#ifndef DALI_INTERNAL_VECTOR_ANIMATION_RENDERER_PLUGIN_PROXY_H
#define DALI_INTERNAL_VECTOR_ANIMATION_RENDERER_PLUGIN_PROXY_H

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

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/vector-animation-renderer-plugin.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
/**
 * Proxy class to dynamically load, use and unload vector animation renderer plugin.
 */
class VectorAnimationRendererPluginProxy
{
public:
  /**
   * @brief Constructor
   */
  VectorAnimationRendererPluginProxy(const std::string& sharedObjectName);

  /**
   * @brief Destructor
   */
  ~VectorAnimationRendererPluginProxy();

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::Finalize()
   */
  void Finalize();

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::Load()
   */
  bool Load(const std::string& url);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::Load()
   */
  bool Load(const Vector<uint8_t>& data);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::SetRenderer()
   */
  void SetRenderer(Dali::Renderer renderer);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::SetSize()
   */
  void SetSize(uint32_t width, uint32_t height);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::Render()
   */
  bool Render(uint32_t frameNumber);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::RenderStopped()
   */
  void RenderStopped();

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::GetTotalFrameNumber()
   */
  uint32_t GetTotalFrameNumber() const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::GetFrameRate()
   */
  float GetFrameRate() const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::GetDefaultSize()
   */
  void GetDefaultSize(uint32_t& width, uint32_t& height) const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::GetLayerInfo()
   */
  void GetLayerInfo(Property::Map& map) const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::GetMarkerInfo()
   */
  bool GetMarkerInfo(const std::string& marker, uint32_t& startFrame, uint32_t& endFrame) const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::GetMarkerInfo()
   */
  void GetMarkerInfo(Property::Map& map) const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::InvalidateBuffer()
   */
  void InvalidateBuffer();

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::AddPropertyValueCallback()
   */
  void AddPropertyValueCallback(const std::string& keyPath, Dali::VectorAnimationRenderer::VectorProperty property, CallbackBase* callback, int32_t id);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::RefreshDynamicProperty()
   */
  void RefreshDynamicProperty();

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::KeepRasterizedBuffer()
   */
  void KeepRasterizedBuffer();

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::SetEnableAspectFit()
   */
  void SetEnableAspectFit(bool enable);

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::IsEnableAspectFit()
   */
  bool IsEnableAspectFit() const;

  /**
   * @copydoc Dali::VectorAnimationRendererPlugin::UploadCompletedSignal()
   */
  VectorAnimationRendererPlugin::UploadCompletedSignalType& UploadCompletedSignal();

  // Not copyable or movable
  VectorAnimationRendererPluginProxy(const VectorAnimationRendererPluginProxy&)            = delete; ///< Deleted copy constructor
  VectorAnimationRendererPluginProxy(VectorAnimationRendererPluginProxy&&)                 = delete; ///< Deleted move constructor
  VectorAnimationRendererPluginProxy& operator=(const VectorAnimationRendererPluginProxy&) = delete; ///< Deleted copy assignment operator
  VectorAnimationRendererPluginProxy& operator=(VectorAnimationRendererPluginProxy&&)      = delete; ///< Deleted move assignment operator

private:
  /**
   * Dynamically loads the plugin.
   */
  void Initialize();

private:
#ifndef THORVG_VERSION_1
  using CreateVectorAnimationRendererFunction = Dali::VectorAnimationRendererPlugin* (*)();
#endif

  std::string                          mSharedObjectName; ///< Shared object name
  Dali::VectorAnimationRendererPlugin* mPlugin;           ///< Plugin handle

#ifndef THORVG_VERSION_1
  void*                                 mLibHandle;                        ///< Handle for the loaded library
  CreateVectorAnimationRendererFunction mCreateVectorAnimationRendererPtr; ///< Function pointer called in adaptor to create a plugin instance
#endif
  VectorAnimationRendererPlugin::UploadCompletedSignalType mDefaultSignal;
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_VECTOR_ANIMATION_RENDERER_PLUGIN_PROXY_H
