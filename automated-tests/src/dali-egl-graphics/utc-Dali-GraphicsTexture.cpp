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

#include <dali/internal/graphics/gles-impl/egl-graphics-controller.h>
#include <test-actor-utils.h>
#include <test-graphics-egl-application.h>
#include <test-graphics-framebuffer.h>
#include <test-render-surface.h>

using namespace Dali;

namespace
{
Graphics::TextureCreateInfo CreateTextureInfo()
{
  Graphics::TextureCreateInfo info;
  info.SetTextureType(Graphics::TextureType::TEXTURE_2D)
    .SetFormat(Graphics::Format::R8G8B8A8_UNORM)
    .SetSize({16u, 16u})
    .SetUsageFlags(0u | Graphics::TextureUsageFlagBits::SAMPLE);
  return info;
}

void* AllocateGraphicsObject(size_t size, size_t alignment, void* userData)
{
  return malloc(size);
}

void FreeGraphicsObject(void* memory, void* userData)
{
  ++(*static_cast<uint32_t*>(userData));
  free(memory);
}
} // namespace

void utc_dali_graphics_draw_startup(void)
{
  test_return_value = TET_UNDEF;
}
void utc_dali_graphics_draw_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliTextureConvertUpload(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliGraphicsConvertUpload - Test that an RGB image is converted to RGBA after upload");

  auto& gl = app.GetGlAbstraction();
  gl.EnableTextureCallTrace(true);
  gl.EnableTexParameterCallTrace(true);

  int     size    = 200;
  Texture texture = Texture::New(TextureType::TEXTURE_2D, Pixel::RGBA8888, size, size);

  int       bufferSize = size * size * 3;
  uint8_t*  buffer     = reinterpret_cast<uint8_t*>(malloc(bufferSize));
  PixelData pixelData  = PixelData::New(buffer, bufferSize, size, size, Pixel::RGB888, PixelData::FREE);
  texture.Upload(pixelData, 0u, 0u, 0u, 0u, size, size);

  Sampler sampler = Sampler::New();
  sampler.SetFilterMode(FilterMode::LINEAR, FilterMode::LINEAR);

  TextureSet textureSet = TextureSet::New();
  textureSet.SetTexture(0u, texture);
  textureSet.SetSampler(0u, sampler);

  Actor dummyActor = CreateRenderableActor2(textureSet, "", "");
  app.GetScene().Add(dummyActor);

  app.SendNotification();
  app.Render(16);

  // Check that TexImage2D was called with right format
  auto&                       textureTrace      = gl.GetTextureTrace();
  auto&                       texParameterTrace = gl.GetTexParameterTrace();
  TraceCallStack::NamedParams namedParams;
  DALI_TEST_CHECK(textureTrace.FindMethodAndGetParameters("TexImage2D", namedParams));
  std::stringstream s;
  s << std::hex << GL_RGBA;

  DALI_TEST_EQUALS(texParameterTrace.CountMethod("TexParameteri"), 4, TEST_LOCATION);
  std::stringstream out;
  out << std::hex << GL_TEXTURE_2D << ", " << GL_TEXTURE_MIN_FILTER << ", " << GL_LINEAR;
  DALI_TEST_EQUALS(texParameterTrace.TestMethodAndParams(0, "TexParameteri", out.str()), true, TEST_LOCATION);

  DALI_TEST_EQUALS(namedParams["format"].str(), s.str(), TEST_LOCATION);
  END_TEST;
}

int UtcDaliGraphicsTextureDiscardWaitsForResourceContext(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliGraphicsTextureDiscardWaitsForResourceContext - Test that a texture is destroyed only while the resource context is current");

  auto& controller = static_cast<Graphics::EglGraphicsController&>(app.GetGraphicsController());
  auto& gl         = app.GetGlAbstraction();

  TestRenderSurface surface(PositionSize(0, 0, 64, 64));
  controller.CreateSurfaceContext(&surface);

  const auto info    = CreateTextureInfo();
  auto       texture = controller.CreateTexture(info, nullptr);
  controller.WaitIdle();

  auto& textureTrace = gl.GetTextureTrace();
  textureTrace.Enable(true);
  textureTrace.Reset();

  tet_infoline("The surface context is current. The texture stays queued, whatever the number of flushes");
  controller.ActivateSurfaceContext(&surface);
  texture.reset();
  controller.WaitIdle();
  controller.WaitIdle();
  DALI_TEST_EQUALS(textureTrace.CountMethod("DeleteTextures"), 0, TEST_LOCATION);

  tet_infoline("The resource context is current. PostRender destroys the queued texture");
  controller.ActivateResourceContext();
  controller.PostRender();
  DALI_TEST_EQUALS(textureTrace.CountMethod("DeleteTextures"), 1, TEST_LOCATION);

  tet_infoline("A flush in the resource context destroys the queued texture as well");
  texture = controller.CreateTexture(info, nullptr);
  controller.WaitIdle();
  controller.ActivateSurfaceContext(&surface);
  texture.reset();
  controller.WaitIdle();
  DALI_TEST_EQUALS(textureTrace.CountMethod("DeleteTextures"), 1, TEST_LOCATION);
  controller.ActivateResourceContext();
  controller.WaitIdle();
  DALI_TEST_EQUALS(textureTrace.CountMethod("DeleteTextures"), 2, TEST_LOCATION);

  controller.DeleteSurfaceContext(&surface);
  END_TEST;
}

int UtcDaliGraphicsTextureDiscardAfterPresent(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliGraphicsTextureDiscardAfterPresent - Test that presenting makes the surface context current, so the texture waits for the resource context");

  auto& controller = static_cast<Graphics::EglGraphicsController&>(app.GetGraphicsController());
  auto& gl         = app.GetGlAbstraction();

  TestRenderSurface                surface(PositionSize(0, 0, 64, 64));
  Graphics::RenderTargetCreateInfo renderTargetInfo;
  renderTargetInfo.SetSurface(&surface).SetExtent({64u, 64u});
  auto renderTarget = controller.CreateRenderTarget(renderTargetInfo, nullptr);

  auto* resourceContext = controller.GetCurrentContext();
  controller.ActivateSurfaceContext(&surface);
  auto* surfaceContext = controller.GetCurrentContext();
  DALI_TEST_CHECK(resourceContext != surfaceContext);
  controller.ActivateResourceContext();

  auto texture = controller.CreateTexture(CreateTextureInfo(), nullptr);
  controller.WaitIdle();

  auto& textureTrace = gl.GetTextureTrace();
  textureTrace.Enable(true);
  textureTrace.Reset();

  // The texture is discarded in the resource context, but the present comes before the discard queue.
  texture.reset();
  controller.PresentRenderTarget(renderTarget.get());
  DALI_TEST_CHECK(controller.GetCurrentContext() == surfaceContext);
  DALI_TEST_EQUALS(textureTrace.CountMethod("DeleteTextures"), 0, TEST_LOCATION);

  // Leave the surface context before the render target deletes it.
  controller.ActivateResourceContext();

  END_TEST;
}

int UtcDaliGraphicsTextureDiscardBeforeCreation(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliGraphicsTextureDiscardBeforeCreation - Test that PostRender creates a queued texture before it destroys the texture, so the create queue never keeps a destroyed texture");

  auto& controller = static_cast<Graphics::EglGraphicsController&>(app.GetGraphicsController());
  auto& gl         = app.GetGlAbstraction();

  auto& textureTrace = gl.GetTextureTrace();
  textureTrace.Enable(true);
  textureTrace.Reset();

  // The texture is discarded while it is still in the create queue.
  auto texture = controller.CreateTexture(CreateTextureInfo(), nullptr);
  texture.reset();

  controller.PostRender();
  DALI_TEST_EQUALS(textureTrace.CountMethod("GenTextures"), 1, TEST_LOCATION);
  DALI_TEST_EQUALS(textureTrace.CountMethod("DeleteTextures"), 1, TEST_LOCATION);

  END_TEST;
}

int UtcDaliGraphicsTextureDiscardAtShutdown(void)
{
  tet_infoline("UtcDaliGraphicsTextureDiscardAtShutdown - Test that the shutdown releases a queued texture, whichever context is current");

  uint32_t                      freeCount = 0u;
  Graphics::AllocationCallbacks allocationCallbacks;
  allocationCallbacks.userData      = &freeCount;
  allocationCallbacks.allocCallback = AllocateGraphicsObject;
  allocationCallbacks.freeCallback  = FreeGraphicsObject;

  TestRenderSurface surface(PositionSize(0, 0, 64, 64));
  {
    TestGraphicsApplication app;
    auto&                   controller = static_cast<Graphics::EglGraphicsController&>(app.GetGraphicsController());
    controller.CreateSurfaceContext(&surface);

    auto info = CreateTextureInfo();
    info.SetAllocationCallbacks(allocationCallbacks);
    auto texture = controller.CreateTexture(info, nullptr);
    controller.WaitIdle();

    controller.ActivateSurfaceContext(&surface);
    texture.reset();
    controller.WaitIdle();
    DALI_TEST_EQUALS(freeCount, 0u, TEST_LOCATION);
  }
  DALI_TEST_EQUALS(freeCount, 1u, TEST_LOCATION);

  END_TEST;
}
