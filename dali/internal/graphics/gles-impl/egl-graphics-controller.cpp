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
#include <dali/internal/graphics/gles-impl/egl-graphics-controller.h>

// EXTERNAL INCLUDES
#include <dali/graphics-api/graphics-types.h>
#include <dali/integration-api/trace.h>
#include <dali/public-api/common/dali-common.h>
#include <dali/public-api/common/dali-utility.h>
#include <algorithm>
#include <cstdlib>

// INTERNAL INCLUDES
#include <dali/integration-api/adaptor-framework/render-surface-interface.h>
#include <dali/integration-api/debug.h>
#include <dali/integration-api/gl-abstraction.h>
#include <dali/integration-api/gl-defines.h>
#include <dali/integration-api/graphics-sync-abstraction.h>
#include <dali/integration-api/pixel-data-integ.h>
#include <dali/internal/graphics/gles-impl/egl-sync-object.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-command-buffer.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-pipeline.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-program.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-render-pass.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-render-target.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-shader.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-texture.h>
#include <dali/internal/graphics/gles-impl/gles-graphics-types.h>
#include <dali/internal/graphics/gles-impl/gles-sync-object.h>
#include <dali/internal/graphics/gles-impl/gles3-graphics-memory.h>
#include <dali/internal/graphics/gles/egl-graphics.h>
#include <dali/internal/graphics/gles/egl-sync-implementation.h>
#include <dali/internal/system/common/environment-variables.h>
#include <any>

// Uncomment the following define to turn on frame dumping
// #define ENABLE_COMMAND_BUFFER_FRAME_DUMP 1
#include <dali/internal/graphics/gles-impl/egl-graphics-controller-debug.h>
DUMP_FRAME_INIT();

namespace DALI_NAMESPACE::Graphics
{
namespace
{
/**
 * @brief Custom deleter for all Graphics objects created
 * with use of the Controller.
 *
 * When Graphics object dies the unique pointer (Graphics::UniquePtr)
 * doesn't destroy it directly but passes the ownership back
 * to the Controller. The GLESDeleter is responsible for passing
 * the object to the discard queue (by calling Resource::DiscardResource()).
 */
template<typename T>
struct GLESDeleter
{
  GLESDeleter() = default;

  void operator()(T* object)
  {
    // GLES object deleter should skip discard queue if controller shutting down
    if(DALI_LIKELY(!EglGraphicsController::IsShuttingDown()))
    {
      // Discard resource (add it to discard queue)
      object->DiscardResource();
    }
    else
    {
      // Destroy and delete object otherwise
      if(DALI_LIKELY(object))
      {
        object->DestroyResource();
      }
      delete object;
    }
  }
};

template<>
struct GLESDeleter<GLES::SyncObject>
{
  GLESDeleter() = default;

  void operator()(GLES::SyncObject* object)
  {
    // Destroy and delete object otherwise
    if(DALI_LIKELY(object))
    {
      object->DestroyResource();
    }
    delete object;
  }
};

template<>
struct GLESDeleter<EGL::SyncObject>
{
  GLESDeleter() = default;

  void operator()(EGL::SyncObject* object)
  {
    // Destroy and delete object otherwise
    if(DALI_LIKELY(object))
    {
      object->DestroyResource();
    }
    delete object;
  }
};

/**
 * @brief Helper function allocating graphics object
 *
 * @param[in] info Create info structure
 * @param[in] controller Controller object
 * @param[out] out Unique pointer to the return object
 */
template<class GLESType, class GfxCreateInfo, class T>
auto NewObject(const GfxCreateInfo& info, EglGraphicsController& controller, T&& oldObject)
{
  // Use allocator
  using Type = typename T::element_type;
  using UPtr = Graphics::UniquePtr<Type>;
  if(info.allocationCallbacks)
  {
    auto* memory = info.allocationCallbacks->allocCallback(
      sizeof(GLESType),
      0,
      info.allocationCallbacks->userData);
    return UPtr(new(memory) GLESType(info, controller), GLESDeleter<GLESType>());
  }
  else // Use standard allocator
  {
    // We are given all object for recycling
    if(oldObject)
    {
      auto reusedObject = oldObject.release();
      // If succeeded, attach the object to the unique_ptr and return it back
      if(static_cast<GLESType*>(reusedObject)->TryRecycle(info, controller))
      {
        return UPtr(reusedObject, GLESDeleter<GLESType>());
      }
      else
      {
        // can't reuse so kill object by giving it back to original
        // unique pointer.
        oldObject.reset(reusedObject);
      }
    }

    // Create brand new object
    return UPtr(new GLESType(info, controller), GLESDeleter<GLESType>());
  }
}

template<class T0, class T1>
T0* CastObject(T1* apiObject)
{
  return static_cast<T0*>(apiObject);
}

// Maximum size of texture upload buffer.
const uint32_t TEXTURE_UPLOAD_MAX_BUFER_SIZE_MB = 1;

constexpr Dali::Graphics::GraphicsFeatureFlags DEFAULT_GRAPHICS_FEATURE_FLAGS = 0 | Dali::Graphics::GraphicsFeatureFlagBits::RUNTIME_RENDERBUFFER_ATTACHMENT_CHANGE_BIT;

DALI_INIT_TRACE_FILTER(gTraceFilter, DALI_TRACE_EGL, false);

// Soak-test default: report PostRender steps slower than 48ms without environment setup.
DALI_INIT_TIME_CHECKER_FILTER_WITH_DEFAULT_THRESHOLD(gTimeCheckerFilter, DALI_EGL_CONTROLLER_PERFORMANCE_LOG_THRESHOLD_TIME, 48);

bool gIsShuttingDown = true; ///< Global static flag to ensure that we have single graphics controller instance per each UpdateRender thread loop.
} // namespace

bool EglGraphicsController::IsShuttingDown()
{
  return gIsShuttingDown;
}

EglGraphicsController::EglGraphicsController()
: mTextureDependencyChecker(*this),
  mSyncPool(*this),
  mCommandBufferDepth(0u),
  mResourceInitializeFailed(false),
  mUseProgramBinary(false),
  mDidPresent(false)
{
}

EglGraphicsController::~EglGraphicsController()
{
  // Shutdown must discard pending imports before EglGraphics destroys EGL.
  if(!mDeferredNativeImageReleases.empty())
  {
    DALI_LOG_ERROR("Native image releases remain after graphics shutdown.\n");
  }

  while(!mPresentationCommandBuffers.empty())
  {
    auto presentCommandBuffer = const_cast<GLES::CommandBuffer*>(mPresentationCommandBuffers.front());
    delete presentCommandBuffer;
    mPresentationCommandBuffers.pop();
  }
}

void EglGraphicsController::InitializeGLES(Integration::GlAbstraction& glAbstraction)
{
  DALI_LOG_RELEASE_INFO("Initializing Graphics Controller Phase 1\n");

  mGlAbstraction  = &glAbstraction;
  mContext        = std::make_unique<GLES::Context>(*this, mGlAbstraction);
  mCurrentContext = mContext.get();

  // Register shared context for framebuffers
  GLES::Framebuffer::SetSharedContext(mCurrentContext);

  static auto enableShaderUseProgramBinaryString = Dali::EnvironmentVariable::GetEnvironmentVariable(DALI_ENV_SHADER_USE_PROGRAM_BINARY);
  mUseProgramBinary                              = enableShaderUseProgramBinaryString ? std::atoi(enableShaderUseProgramBinaryString) : true; // change default
}

void EglGraphicsController::Initialize(Integration::GraphicsSyncAbstraction& syncImplementation,
                                       Graphics::GraphicsInterface&          graphicsInterface)
{
  DALI_LOG_RELEASE_INFO("Initializing Graphics Controller Phase 2\n");
  auto* syncImplPtr = static_cast<Internal::Adaptor::EglSyncImplementation*>(&syncImplementation);

  DALI_ASSERT_ALWAYS(gIsShuttingDown && "Don't initialize Phase 2 EglGraphicsController twice");
  gIsShuttingDown = false;

  mEglSyncImplementation = syncImplPtr;
  mGraphics              = &graphicsInterface;
}

void EglGraphicsController::FrameStart()
{
  mCapacity = 0; // Reset the command buffer capacity at the start of the frame.
}

void EglGraphicsController::SetResourceBindingHints(const std::vector<SceneResourceBinding>& resourceBindings)
{
  // Do nothing.
}

void EglGraphicsController::SubmitCommandBuffers(const SubmitInfo& submitInfo)
{
  for(auto& cmdbuf : submitInfo.cmdBuffer)
  {
    // Push command buffers
    auto* commandBuffer = static_cast<GLES::CommandBuffer*>(cmdbuf);
    mCapacity += commandBuffer->GetCapacity();
    uint32_t              numCmds = 0;
    [[maybe_unused]] auto cmdPtr  = commandBuffer->GetCommands(numCmds);
    mCommandQueue.push(commandBuffer);
  }

  // If flush bit set, flush all pending tasks
  if(submitInfo.flags & (0 | SubmitFlagBits::FLUSH))
  {
    Flush();
  }
}

void EglGraphicsController::WaitIdle()
{
  Flush();
}

void EglGraphicsController::Shutdown()
{
  DALI_ASSERT_ALWAYS(!gIsShuttingDown && "Don't call EglGraphicsController::Shutdown twice");
  gIsShuttingDown = true;

  // Final flush
  Flush();

  // Destroy pending imports without waiting for fences or notifying completion.
  DiscardNativeImageReleases();

  // Invalidate shared context for framebuffers
  GLES::Framebuffer::SetSharedContext(nullptr);

  if(mContext)
  {
    mContext->GlContextDestroyed();
  }

  for(auto&& context : mSurfaceContexts)
  {
    if(context.second)
    {
      context.second->GlContextDestroyed();
    }
  }
}

void EglGraphicsController::PresentRenderTarget(RenderTarget* renderTarget)
{
  GLES::CommandBuffer* presentCommandBuffer{nullptr};
  if(mPresentationCommandBuffers.empty())
  {
    CommandBufferCreateInfo info;
    info.SetLevel(CommandBufferLevel::PRIMARY);
    info.fixedCapacity   = 1; // only one command
    presentCommandBuffer = new GLES::CommandBuffer(info, *this);
  }
  else
  {
    presentCommandBuffer = const_cast<GLES::CommandBuffer*>(mPresentationCommandBuffers.front());
    presentCommandBuffer->Reset();
    mPresentationCommandBuffers.pop();
  }
  presentCommandBuffer->PresentRenderTarget(static_cast<GLES::RenderTarget*>(renderTarget));
  SubmitInfo submitInfo;
  submitInfo.cmdBuffer = {presentCommandBuffer};
  submitInfo.flags     = 0 | SubmitFlagBits::FLUSH;
  SubmitCommandBuffers(submitInfo);
}

void EglGraphicsController::ResolvePresentRenderTarget(GLES::RenderTarget* renderTarget)
{
  if(DALI_LIKELY(renderTarget) && renderTarget->GetCreateInfo().surface)
  {
    auto* surfaceInterface = reinterpret_cast<Dali::Integration::RenderSurfaceInterface*>(renderTarget->GetCreateInfo().surface);
    surfaceInterface->MakeContextCurrent();

    // Keep the current context in step with EGL.
    // The resource context could have been activated to destroy resources after the render pass.
    ActivateSurfaceContext(surfaceInterface);

    surfaceInterface->PostRender();

    // EGL always presents at eglSwapBuffer(), called at PostRender()
    mDidPresent = true;

    // Delete discarded surface context sync objects, and create new syncfence for NativeImage texture.
    // NOTE : We can assume that surface context is become current now.
    //        And also can asusme that ResolvePresentRenderTarget() will be called at most 1 times per each frame.
    const auto* currentSurfaceContext = GetSurfaceContext(surfaceInterface);
    mSyncPool.ProcessDiscardSyncObjects(currentSurfaceContext);

    // Create sync for next frame FBO target.
    bool syncCreated = mTextureDependencyChecker.MarkFramebufferTextureRead(currentSurfaceContext);

    // Create sync for next frame native texture.
    syncCreated |= mTextureDependencyChecker.CreateNativeTextureSync(currentSurfaceContext);

    if(syncCreated)
    {
      // Need to call glFlush() after create sync object.
      mGlAbstraction->Flush();
    }
  }
  else
  {
    DALI_LOG_ERROR("ResolvePresentRenderTarget() failed! render target : %p\n", renderTarget);
  }
}

void EglGraphicsController::PostRender()
{
  // Destroy the textures which were kept while a surface context was current.
  // NOTE : We can assume that current context is resource context now.
  if(!mDiscardTextureSet.empty())
  {
    DALI_TIME_CHECKER_SCOPE(gTimeCheckerFilter, "Flush(deferred texture discards)");

    // Flush as a whole, so that the create and update queues never keep a destroyed object.
    Flush();
  }

  {
    DALI_TIME_CHECKER_SCOPE(gTimeCheckerFilter, "TextureDependencyChecker::Reset");
    mTextureDependencyChecker.Reset();
  }

  DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
  mSyncPool.AgeSyncObjects();

  // Delete discarded resource context sync objects.
  // NOTE : We can assume that current context is resource context now.
  const std::size_t discardedSyncObjectCount = mSyncPool.ProcessDiscardSyncObjects(mCurrentContext);
  DALI_TIME_CHECKER_END_WITH_MESSAGE(gTimeCheckerFilter, discardedSyncObjectCount > 0u ? "SyncPool::AgeSyncObjects + ProcessDiscardSyncObjects(with discards)" : "SyncPool::AgeSyncObjects + ProcessDiscardSyncObjects(no discards)");

  ProcessDeferredNativeImageReleases();
}

void EglGraphicsController::AddDeferredNativeImageRelease(Graphics::UniquePtr<GLES::SyncObject> sync,
                                                          std::function<void()>                 releaseCallback,
                                                          const void*                           nativeImage,
                                                          const void*                           nativeSurface,
                                                          std::function<void()>                 errorCallback,
                                                          std::function<void()>                 discardCallback)
{
  DeferredNativeImageRelease release;
  if(sync)
  {
    release.syncs.push_back(std::move(sync));
  }
  release.releaseCallback = std::move(releaseCallback);
  release.nativeImage     = nativeImage;
  release.nativeSurface   = nativeSurface;
  release.errorCallback   = std::move(errorCallback);
  release.discardCallback = std::move(discardCallback);
  mDeferredNativeImageReleases.push_back(std::move(release));
}

void EglGraphicsController::UpdateNativeImageResourceSync(const void* resourceKey, bool flush)
{
  if(!resourceKey)
  {
    return;
  }

  DALI_ASSERT_DEBUG(mCurrentContext && mGlAbstraction);

  // A fence only covers commands submitted in its own context. Replacing it
  // may discard an older fence from that context, but never another reader's.
  auto&                                 syncs = mNativeImageResourceSyncs[resourceKey];
  auto                                  iter  = std::find_if(syncs.begin(), syncs.end(), [this](const auto& entry)
                                    { return entry.context == mCurrentContext; });
  Graphics::UniquePtr<GLES::SyncObject> sync;
  if(mGLESVersion >= GLES::GLESVersion::GLES_30)
  {
    sync = NewObject<GLES::SyncObject>(Graphics::SyncObjectCreateInfo{}, *this, Graphics::UniquePtr<GLES::SyncObject>{});
    if(!sync->InitializeResource())
    {
      sync.reset();
    }
  }
  if(sync)
  {
    // Polling may later run in the resource context. Submit in the creator
    // context instead of relying on the waiter's flush flag to submit it.
    if(flush)
    {
      mGlAbstraction->Flush();
    }
  }
  else
  {
    DALI_LOG_WARNING("Native image fence unavailable; completing current context work. image=%p\n", resourceKey);
    mGlAbstraction->Finish();
  }

  if(iter != syncs.end())
  {
    iter->sync = std::move(sync);
  }
  else
  {
    syncs.push_back({mCurrentContext, std::move(sync)});
  }
}

void EglGraphicsController::DiscardNativeImageResourceSync(const void* resourceKey)
{
  mNativeImageResourceSyncs.erase(resourceKey);
}

void EglGraphicsController::ReleaseNativeImageResource(const void*           resourceKey,
                                                       std::function<void()> releaseCallback,
                                                       const void*           nativeSurface,
                                                       std::function<void()> errorCallback,
                                                       std::function<void()> discardCallback)
{
  AddDeferredNativeImageRelease(nullptr, std::move(releaseCallback), resourceKey, nativeSurface, std::move(errorCallback), std::move(discardCallback));
  auto& release = mDeferredNativeImageReleases.back();
  // These fences were already flushed in their creator contexts.
  release.firstPoll = false;
  auto iter         = mNativeImageResourceSyncs.find(resourceKey);
  if(iter != mNativeImageResourceSyncs.end())
  {
    for(auto& entry : iter->second)
    {
      if(entry.sync)
      {
        release.syncs.push_back(std::move(entry.sync));
      }
    }
    mNativeImageResourceSyncs.erase(iter);
  }
}

bool EglGraphicsController::NeedsNativeImageReleaseProcessing() const
{
  return std::any_of(mDeferredNativeImageReleases.begin(), mDeferredNativeImageReleases.end(), [](const auto& release)
  { return !release.waitFailed; });
}

void EglGraphicsController::ProcessDeferredNativeImageReleases()
{
  if(mDeferredNativeImageReleases.empty())
  {
    return;
  }

  DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
  const std::size_t pendingReleaseCount = mDeferredNativeImageReleases.size();

  // Check each active fence once per PostRender with a zero timeout.
  std::vector<std::function<void()>> callbacks;
  for(auto iter = mDeferredNativeImageReleases.begin(); iter != mDeferredNativeImageReleases.end();)
  {
    if(iter->waitFailed)
    {
      ++iter;
      continue;
    }
    bool completed = true;
    bool failed    = false;
    for(auto& sync : iter->syncs)
    {
      if(sync)
      {
        const auto result = sync->Poll(iter->firstPoll);
        if(result == GLES::SyncObject::PollResult::SIGNALED)
        {
          sync.reset();
        }
        else
        {
          completed = false;
          failed |= result == GLES::SyncObject::PollResult::FAILED;
        }
      }
    }
    iter->firstPoll = false;
    if(completed)
    {
      if(iter->releaseCallback)
      {
        callbacks.push_back(std::move(iter->releaseCallback));
      }
      iter = mDeferredNativeImageReleases.erase(iter);
    }
    else
    {
      if(failed)
      {
        DALI_LOG_ERROR("Native image release wait failed; retaining resource. image=%p surface=%p\n", iter->nativeImage, iter->nativeSurface);
        iter->waitFailed = true;
        if(iter->errorCallback)
        {
          callbacks.push_back(std::move(iter->errorCallback));
        }
      }
      ++iter;
    }
  }
  // Notify after iteration: callbacks may enqueue another release.
  if(!callbacks.empty())
  {
    DALI_TIME_CHECKER_BEGIN(gTimeCheckerFilter);
    for(auto& callback : callbacks)
    {
      callback();
    }
    DALI_TIME_CHECKER_END_WITH_MESSAGE_GENERATOR(gTimeCheckerFilter, [&](std::ostringstream& oss)
    {
      oss << "DeferredNativeImageRelease callbacks(count:" << callbacks.size() << ")";
    });
  }

  DALI_TIME_CHECKER_END_WITH_MESSAGE_GENERATOR(gTimeCheckerFilter, [&](std::ostringstream& oss)
  {
    oss << "ProcessDeferredNativeImageReleases(pending:" << pendingReleaseCount << " callbacks:" << callbacks.size() << " remaining:" << mDeferredNativeImageReleases.size() << ")";
  });
}

void EglGraphicsController::DiscardNativeImageReleases()
{
  // Context teardown owns the outstanding GL objects; no context is required.
  mNativeImageResourceSyncs.clear();
  // EGL is still alive, but no GL context may be current during shutdown.
  // Destroy imports without completion notifications; context teardown owns
  // the remaining GL sync objects.
  while(!mDeferredNativeImageReleases.empty())
  {
    auto releases = std::move(mDeferredNativeImageReleases);
    mDeferredNativeImageReleases.clear();
    for(auto& release : releases)
    {
      if(release.discardCallback)
      {
        release.discardCallback();
      }
    }
  }
}

Integration::GlAbstraction& EglGraphicsController::GetGlAbstraction()
{
  DALI_ASSERT_DEBUG(mGlAbstraction && "Graphics controller not initialized");
  return *mGlAbstraction;
}

Integration::GraphicsConfig& EglGraphicsController::GetGraphicsConfig()
{
  DALI_ASSERT_DEBUG(mGlAbstraction && "Graphics controller not initialized");
  return *mGlAbstraction;
}

Internal::Adaptor::EglSyncImplementation& EglGraphicsController::GetEglSyncImplementation()
{
  DALI_ASSERT_DEBUG(mEglSyncImplementation && "Sync implementation not initialized");
  return *mEglSyncImplementation;
}

Graphics::UniquePtr<CommandBuffer> EglGraphicsController::CreateCommandBuffer(
  const CommandBufferCreateInfo&       commandBufferCreateInfo,
  Graphics::UniquePtr<CommandBuffer>&& oldCommandBuffer)
{
  return NewObject<GLES::CommandBuffer>(commandBufferCreateInfo, *this, std::move(oldCommandBuffer));
}

Graphics::UniquePtr<RenderPass> EglGraphicsController::CreateRenderPass(const RenderPassCreateInfo& renderPassCreateInfo, Graphics::UniquePtr<RenderPass>&& oldRenderPass)
{
  return NewObject<GLES::RenderPass>(renderPassCreateInfo, *this, std::move(oldRenderPass));
}

Graphics::UniquePtr<Texture>
EglGraphicsController::CreateTexture(const TextureCreateInfo& textureCreateInfo, Graphics::UniquePtr<Texture>&& oldTexture)
{
  return NewObject<GLES::Texture>(textureCreateInfo, *this, std::move(oldTexture));
}

Graphics::UniquePtr<Buffer> EglGraphicsController::CreateBuffer(
  const BufferCreateInfo& bufferCreateInfo, Graphics::UniquePtr<Buffer>&& oldBuffer)
{
  return NewObject<GLES::Buffer>(bufferCreateInfo, *this, std::move(oldBuffer));
}

Graphics::UniquePtr<Framebuffer> EglGraphicsController::CreateFramebuffer(
  const FramebufferCreateInfo& framebufferCreateInfo, Graphics::UniquePtr<Framebuffer>&& oldFramebuffer)
{
  return NewObject<GLES::Framebuffer>(framebufferCreateInfo, *this, std::move(oldFramebuffer));
}

void EglGraphicsController::UpdateFramebufferRenderbufferUsage(Framebuffer& framebuffer, const DepthStencilState& depthStencilState)
{
  // Cast to GLES::Framebuffer and update
  auto* glesFramebuffer = static_cast<GLES::Framebuffer*>(&framebuffer);
  if(glesFramebuffer)
  {
    glesFramebuffer->UpdateDepthStencilState(depthStencilState);
  }
}

Graphics::UniquePtr<Pipeline> EglGraphicsController::CreatePipeline(
  const PipelineCreateInfo& pipelineCreateInfo, Graphics::UniquePtr<Graphics::Pipeline>&& oldPipeline)
{
  // Create pipeline cache if needed
  if(!mPipelineCache)
  {
    mPipelineCache = std::make_unique<GLES::PipelineCache>(*this);
  }

  return mPipelineCache->GetPipeline(pipelineCreateInfo, std::move(oldPipeline));
}

Graphics::UniquePtr<Program> EglGraphicsController::CreateProgram(
  const ProgramCreateInfo& programCreateInfo, UniquePtr<Program>&& oldProgram)
{
  // Create pipeline cache if needed
  if(!mPipelineCache)
  {
    mPipelineCache = std::make_unique<GLES::PipelineCache>(*this);
  }

  return mPipelineCache->GetProgram(programCreateInfo, std::move(oldProgram));
}

Graphics::UniquePtr<Shader> EglGraphicsController::CreateShader(const ShaderCreateInfo& shaderCreateInfo, Graphics::UniquePtr<Shader>&& oldShader)
{
  // Create pipeline cache if needed
  if(!mPipelineCache)
  {
    mPipelineCache = std::make_unique<GLES::PipelineCache>(*this);
  }
  return mPipelineCache->GetShader(shaderCreateInfo, std::move(oldShader));
}

Graphics::UniquePtr<Sampler> EglGraphicsController::CreateSampler(const SamplerCreateInfo& samplerCreateInfo, Graphics::UniquePtr<Sampler>&& oldSampler)
{
  return NewObject<GLES::Sampler>(samplerCreateInfo, *this, std::move(oldSampler));
}

Graphics::UniquePtr<RenderTarget> EglGraphicsController::CreateRenderTarget(const RenderTargetCreateInfo& renderTargetCreateInfo, Graphics::UniquePtr<RenderTarget>&& oldRenderTarget)
{
  return NewObject<GLES::RenderTarget>(renderTargetCreateInfo, *this, std::move(oldRenderTarget));
}

Graphics::UniquePtr<SyncObject> EglGraphicsController::CreateSyncObject(const SyncObjectCreateInfo& syncObjectCreateInfo,
                                                                        UniquePtr<SyncObject>&&     oldSyncObject)
{
  if(GetGLESVersion() < GLES::GLESVersion::GLES_30)
  {
    return NewObject<EGL::SyncObject>(syncObjectCreateInfo, *this, std::move(oldSyncObject));
  }
  else
  {
    return NewObject<GLES::SyncObject>(syncObjectCreateInfo, *this, std::move(oldSyncObject));
  }
}

MemoryRequirements EglGraphicsController::GetBufferMemoryRequirements(Buffer& buffer) const
{
  MemoryRequirements requirements{};

  auto* gl = GetGL();
  if(DALI_LIKELY(gl))
  {
    GLint align;
    gl->GetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &align);
    requirements.alignment = align;
  }
  return requirements;
}

TextureProperties EglGraphicsController::GetTextureProperties(const Texture& texture)
{
  const GLES::Texture* glesTexture = static_cast<const GLES::Texture*>(&texture);
  const auto&          createInfo  = glesTexture->GetCreateInfo();

  TextureProperties properties{};
  properties.format       = createInfo.format;
  properties.compressed   = glesTexture->IsCompressed();
  properties.extent2D     = createInfo.size;
  properties.nativeHandle = glesTexture->GetGLTexture();
  // TODO: Skip format1, emulated, packed, directWriteAccessEnabled of TextureProperties for now

  return properties;
}

const Graphics::Reflection& EglGraphicsController::GetProgramReflection(const Graphics::Program& program)
{
  return static_cast<const Graphics::GLES::Program*>(&program)->GetReflection();
}

void EglGraphicsController::CreateSurfaceContext(Dali::Integration::RenderSurfaceInterface* surface)
{
  std::unique_ptr<GLES::Context> context = std::make_unique<GLES::Context>(*this, mGlAbstraction);
  mSurfaceContexts.push_back(std::make_pair(surface, std::move(context)));
}

void EglGraphicsController::DeleteSurfaceContext(Dali::Integration::RenderSurfaceInterface* surface)
{
  auto       iter       = mSurfaceContexts.begin();
  auto       newEndIter = mSurfaceContexts.begin();
  const auto endIter    = mSurfaceContexts.end();
  for(; iter != endIter; ++iter)
  {
    if(iter->first != surface)
    {
      if(newEndIter != iter)
      {
        *newEndIter = std::move(*iter);
      }
      newEndIter++;
      continue;
    }
    else
    {
      const auto* invalidatedContext = iter->second.get();

      // Mark as given context will be deleted soon.
      // It will make sync object id that created by given context
      // become invalidated.
      mSyncPool.InvalidateContext(invalidatedContext);

      // Remove cached info about given context from texture dependency checker.
      // It will guard several cache-miss issues if new context is created with same pointer as given context.
      mTextureDependencyChecker.InvalidateContext(invalidatedContext);

      // Preserve outstanding completion checks even if a new context later
      // occupies the same address as the destroyed context.
      for(auto& resource : mNativeImageResourceSyncs)
      {
        for(auto& entry : resource.second)
        {
          if(entry.context == invalidatedContext)
          {
            entry.context = nullptr;
          }
        }
      }
    }
  }

  mSurfaceContexts.erase(newEndIter, endIter);
}

void EglGraphicsController::ActivateResourceContext()
{
  mCurrentContext = mContext.get();
  mCurrentContext->GlContextCreated();
  if(!mSharedContext)
  {
    auto eglGraphics = dynamic_cast<Dali::Internal::Adaptor::EglGraphics*>(mGraphics);
    if(eglGraphics)
    {
      mSharedContext = eglGraphics->GetEglImplementation().GetContext();
    }
  }
}

void EglGraphicsController::ActivateSurfaceContext(Dali::Integration::RenderSurfaceInterface* surface)
{
  if(surface && mGraphics->IsResourceContextSupported())
  {
    auto* context = GetSurfaceContext(surface);

    if(context)
    {
      mCurrentContext = context;
      mCurrentContext->GlContextCreated();
    }
  }
}

GLES::Context* EglGraphicsController::GetSurfaceContext(Dali::Integration::RenderSurfaceInterface* surface) const
{
  if(DALI_LIKELY(surface))
  {
    auto iter = std::find_if(mSurfaceContexts.begin(), mSurfaceContexts.end(), [surface](const SurfaceContextPair& pair)
    { return (pair.first == surface); });

    if(iter != mSurfaceContexts.end())
    {
      return iter->second.get();
    }
  }
  return nullptr;
}

void EglGraphicsController::AddTexture(GLES::Texture& texture)
{
  // Assuming we are on the correct context
  mCreateTextureQueue.push(&texture);
}

void EglGraphicsController::AddBuffer(GLES::Buffer& buffer)
{
  // Assuming we are on the correct context
  mCreateBufferQueue.push(&buffer);
}

void EglGraphicsController::AddFramebuffer(GLES::Framebuffer& framebuffer)
{
  // Assuming we are on the correct context
  mCreateFramebufferQueue.push(&framebuffer);
}

void EglGraphicsController::ProcessDiscardQueues()
{
  DALI_TRACE_SCOPE(gTraceFilter, "DALI_EGL_CONTROLLER_DISCARD_QUEUE");

  // Remove items which initialize failed and discard.
  if(DALI_UNLIKELY(mResourceInitializeFailed))
  {
    InvalidateDiscardResourceSet(mDiscardTextureSet, mCreateTextureQueue);
    InvalidateDiscardResourceQueue(mDiscardBufferQueue, mCreateBufferQueue);
    InvalidateDiscardResourceQueue(mDiscardFramebufferQueue, mCreateFramebufferQueue);
  }

  // Process buffers
  ProcessDiscardQueue<GLES::Buffer>(mDiscardBufferQueue);

  // Process Framebuffers
  ProcessDiscardQueue<GLES::Framebuffer>(mDiscardFramebufferQueue);

  // Process textures
  // Textures are destroyed in the resource context only.
  // Some drivers do not release the memory of a texture which is destroyed in a surface context.
  // While a surface context is current they stay queued, so that destroying them never costs a context switch.
  // They are destroyed by the next flush in the resource context, at the latest by PostRender().
  // Note : No GL call is made during shutdown.
  if((mCurrentContext == mContext.get()) || gIsShuttingDown)
  {
    ProcessDiscardSet<GLES::Texture>(mDiscardTextureSet);
  }

  // Process RenderPass
  ProcessDiscardQueue<GLES::RenderPass>(mDiscardRenderPassQueue);

  // Process RenderTarget
  ProcessDiscardQueue<GLES::RenderTarget>(mDiscardRenderTargetQueue);

  // Process pipelines
  if(mPipelineCache && !mDiscardPipelineQueue.empty())
  {
    mPipelineCache->MarkPipelineCacheFlushRequired();
  }
  ProcessDiscardQueue(mDiscardPipelineQueue);

  // Process programs
  if(mPipelineCache && !mDiscardProgramQueue.empty())
  {
    mPipelineCache->MarkProgramCacheFlushRequired();
  }
  ProcessDiscardQueue<GLES::Program>(mDiscardProgramQueue);

  // Process shaders
  ProcessDiscardQueue<GLES::Shader>(mDiscardShaderQueue);

  // Process samplers
  ProcessDiscardQueue<GLES::Sampler>(mDiscardSamplerQueue);

  // Process command buffers
  ProcessDiscardQueue<GLES::CommandBuffer>(mDiscardCommandBufferQueue);
}

void EglGraphicsController::ProcessCreateQueues()
{
  DALI_TRACE_SCOPE(gTraceFilter, "DALI_EGL_CONTROLLER_CREATE_QUEUE");
  // Process textures
  ProcessCreateQueue(mCreateTextureQueue);

  // Process buffers
  ProcessCreateQueue(mCreateBufferQueue);

  // Process framebuffers
  ProcessCreateQueue(mCreateFramebufferQueue);
}

void EglGraphicsController::ProcessCommandBuffer(const GLES::CommandBuffer& commandBuffer)
{
  auto       count    = 0u;
  const auto commands = commandBuffer.GetCommands(count);

  DALI_TRACE_BEGIN_WITH_MESSAGE_GENERATOR(gTraceFilter, "DALI_EGL_CONTROLLER_PROCESS", [&](std::ostringstream& oss)
  { oss << "[commandCount:" << count << "]"; });

  for(auto i = 0u; i < count; ++i)
  {
    auto& cmd = commands[i];
    // process command
    switch(cmd.type)
    {
      case GLES::CommandType::FLUSH:
      {
        // Nothing to do here
        break;
      }
      case GLES::CommandType::BIND_TEXTURES:
      {
        mCurrentContext->BindTextures(cmd.bindTextures.textureBindings.Ptr(), cmd.bindTextures.textureBindingsCount);
        break;
      }
      case GLES::CommandType::BIND_VERTEX_BUFFERS:
      {
        auto bindings = cmd.bindVertexBuffers.vertexBufferBindings.Ptr();
        mCurrentContext->BindVertexBuffers(bindings, cmd.bindVertexBuffers.vertexBufferBindingsCount);
        break;
      }
      case GLES::CommandType::BIND_UNIFORM_BUFFER:
      {
        auto& bindings = cmd.bindUniformBuffers;
        mCurrentContext->BindUniformBuffers(bindings.uniformBufferBindingsCount ? bindings.uniformBufferBindings.Ptr() : nullptr, bindings.uniformBufferBindingsCount);
        break;
      }
      case GLES::CommandType::BIND_INDEX_BUFFER:
      {
        mCurrentContext->BindIndexBuffer(cmd.bindIndexBuffer);
        break;
      }
      case GLES::CommandType::BIND_SAMPLERS:
      {
        break;
      }
      case GLES::CommandType::BIND_PIPELINE:
      {
        auto pipeline = static_cast<const GLES::Pipeline*>(cmd.bindPipeline.pipeline);
        mCurrentContext->BindPipeline(pipeline);
        break;
      }
      case GLES::CommandType::DRAW:
      {
        mCurrentContext->Flush(false, cmd.draw, mTextureDependencyChecker);
        break;
      }
      case GLES::CommandType::DRAW_INDEXED:
      {
        mCurrentContext->Flush(false, cmd.draw, mTextureDependencyChecker);
        break;
      }
      case GLES::CommandType::DRAW_INDEXED_INDIRECT:
      {
        mCurrentContext->Flush(false, cmd.draw, mTextureDependencyChecker);
        break;
      }
      case GLES::CommandType::SET_SCISSOR: // @todo Consider correcting for orientation here?
      {
        mGlAbstraction->Scissor(cmd.scissor.region.x, cmd.scissor.region.y, cmd.scissor.region.width, cmd.scissor.region.height);
        break;
      }
      case GLES::CommandType::SET_SCISSOR_TEST:
      {
        mCurrentContext->SetScissorTestEnabled(cmd.scissorTest.enable);
        break;
      }
      case GLES::CommandType::SET_VIEWPORT: // @todo Consider correcting for orientation here?
      {
        mGlAbstraction->Viewport(static_cast<Dali::GLint>(cmd.viewport.region.x), static_cast<Dali::GLint>(cmd.viewport.region.y), static_cast<Dali::GLsizei>(cmd.viewport.region.width), static_cast<Dali::GLsizei>(cmd.viewport.region.height));
        break;
      }

      case GLES::CommandType::SET_COLOR_MASK:
      {
        mCurrentContext->ColorMask(cmd.colorMask.enabled);
        break;
      }
      case GLES::CommandType::CLEAR_STENCIL_BUFFER:
      {
        mCurrentContext->ClearStencilBuffer();
        break;
      }
      case GLES::CommandType::CLEAR_DEPTH_BUFFER:
      {
        mCurrentContext->ClearDepthBuffer();
        break;
      }

      case GLES::CommandType::SET_STENCIL_TEST_ENABLE:
      {
        mCurrentContext->SetStencilTestEnable(cmd.stencilTest.enabled);
        break;
      }

      case GLES::CommandType::SET_STENCIL_STATE:
      {
        mCurrentContext->StencilFunc(cmd.stencilState.compareOp,
                                     cmd.stencilState.reference,
                                     cmd.stencilState.compareMask);
        mCurrentContext->StencilOp(cmd.stencilState.failOp,
                                   cmd.stencilState.depthFailOp,
                                   cmd.stencilState.passOp);
        break;
      }

      case GLES::CommandType::SET_STENCIL_WRITE_MASK:
      {
        mCurrentContext->StencilMask(cmd.stencilWriteMask.mask);
        break;
      }

      case GLES::CommandType::SET_DEPTH_COMPARE_OP:
      {
        mCurrentContext->SetDepthCompareOp(cmd.depth.compareOp);
        break;
      }
      case GLES::CommandType::SET_DEPTH_TEST_ENABLE:
      {
        mCurrentContext->SetDepthTestEnable(cmd.depth.testEnabled);
        break;
      }
      case GLES::CommandType::SET_DEPTH_WRITE_ENABLE:
      {
        mCurrentContext->SetDepthWriteEnable(cmd.depth.writeEnabled);
        break;
      }

      case GLES::CommandType::BEGIN_RENDERPASS:
      {
        const auto& descriptor   = *(cmd.beginRenderPass.descriptor);
        auto&       renderTarget = *(descriptor.renderTarget);
        const auto& targetInfo   = renderTarget.GetCreateInfo();

        if(targetInfo.surface)
        {
          // switch to surface context
          mGraphics->ActivateSurfaceContext(static_cast<Dali::Integration::RenderSurfaceInterface*>(targetInfo.surface));
        }
        else if(targetInfo.framebuffer)
        {
          // switch to resource context
          mGraphics->ActivateResourceContext();
        }

        mCurrentContext->BeginRenderPass(descriptor, mTextureDependencyChecker, cmd.beginRenderPass.isFirstRenderPass);

        break;
      }
      case GLES::CommandType::END_RENDERPASS:
      {
        mCurrentContext->EndRenderPass(mTextureDependencyChecker, cmd.endRenderPass.isLastRenderPass);

        // This sync object is to enable cpu to wait for rendering to complete, not gpu.
        // It's only needed for reading the framebuffer texture in the client.
        auto syncObject = const_cast<GLES::SyncObject*>(static_cast<const GLES::SyncObject*>(cmd.endRenderPass.syncObject));
        if(syncObject)
        {
          syncObject->InitializeResource();
        }
        break;
      }
      case GLES::CommandType::READ_PIXELS:
      {
        mCurrentContext->ReadPixels(cmd.readPixelsBuffer.buffer);
        break;
      }
      case GLES::CommandType::PRESENT_RENDER_TARGET:
      {
        ResolvePresentRenderTarget(cmd.presentRenderTarget.targetToPresent);

        // The command buffer will be pushed into the queue of presentation command buffers
        // for further reuse.
        if(commandBuffer.GetCreateInfo().fixedCapacity == 1)
        {
          mPresentationCommandBuffers.push(&commandBuffer);
        }
        break;
      }
      case GLES::CommandType::EXECUTE_COMMAND_BUFFERS:
      {
        // Process secondary command buffers
        // todo: check validity of the secondaries
        //       there are operations which are illigal to be done
        //       within secondaries.
        auto buffers = cmd.executeCommandBuffers.buffers.Ptr();
        for(auto j = 0u; j < cmd.executeCommandBuffers.buffersCount; ++j)
        {
          auto& buf = buffers[j];
          ProcessCommandBuffer(*static_cast<const GLES::CommandBuffer*>(buf));
        }
        break;
      }
      case GLES::CommandType::DRAW_NATIVE:
      {
        auto* info = cmd.drawNative.drawNativeInfo.Ptr();

        // Skip rendering for OffsreenRendering, or gles2.0 case.
        // TODO : Allow it in future!
        if(!info->glesNativeInfo.useOwnEglContext && mCurrentContext == mContext.get())
        {
          break;
        }

        // ISOLATED execution mode will isolate GL graphics context from
        // DALi renderning pipeline which is the safest way of rendering
        // the 'injected' code.
        const bool isolated = (info->executionMode == DrawNativeExecutionMode::ISOLATED);
        if(isolated)
        {
          if(!mCurrentContext->PrepareForNativeRendering())
          {
            // The callback assumes a context of its own, so skip it rather than run it on DALi's.
            break;
          }
        }
        else
        {
          // Before native rendering reset all states and caches.
          mCurrentContext->ResetGLESState(true);
        }

        if(info->glesNativeInfo.eglSharedContextStoragePointer)
        {
          auto* anyContext = reinterpret_cast<Dali::Any*>(info->glesNativeInfo.eglSharedContextStoragePointer);
          *anyContext      = mSharedContext;
        }

        CallbackBase::ExecuteReturn<bool>(*info->callback, info->userData);
        if(isolated)
        {
          mCurrentContext->RestoreFromNativeRendering();
        }
        else
        {
          // After native rendering reset all states and caches again.
          // This is going to be called only when DIRECT execution mode is used
          // and some GL states need to be reset.
          // This does not guarantee that after execution a custom GL code
          // the main rendering pipeline will work correctly and it's a responsibility
          // of developer to make sure the GL states are not interfering with main
          // rendering pipeline (by restoring/cleaning up GL states after drawing).
          mCurrentContext->ResetGLESState(true);
        }
        break;
      }
    }
  }
  DALI_TRACE_END(gTraceFilter, "DALI_EGL_CONTROLLER_PROCESS");
}

void EglGraphicsController::ProcessCommandQueues()
{
  DUMP_FRAME_START();

  while(!mCommandQueue.empty())
  {
    auto cmdBuf = mCommandQueue.front();
    mCommandQueue.pop();

    DUMP_FRAME_COMMAND_BUFFER(cmdBuf);
    ProcessCommandBuffer(*cmdBuf);
  }

  DUMP_FRAME_END();
}

void EglGraphicsController::ProcessTextureUpdateQueue()
{
  if(mTextureUpdateRequests.empty())
  {
    return;
  }
  DALI_TRACE_SCOPE(gTraceFilter, "DALI_EGL_CONTROLLER_TEXTURE_UPDATE");
  while(!mTextureUpdateRequests.empty())
  {
    TextureUpdateRequest& request = mTextureUpdateRequests.front();

    auto& info   = request.first;
    auto& source = request.second;

    switch(source.sourceType)
    {
      case Graphics::TextureUpdateSourceInfo::Type::MEMORY:
      case Graphics::TextureUpdateSourceInfo::Type::PIXEL_DATA:
      {
        // GPU memory must be already allocated.

        // Check if it needs conversion
        auto*       texture            = static_cast<GLES::Texture*>(info.dstTexture);
        const auto& createInfo         = texture->GetCreateInfo();
        auto        srcFormat          = GLES::GLTextureFormatType(info.srcFormat).format;
        auto        srcType            = GLES::GLTextureFormatType(info.srcFormat).type;
        auto        destInternalFormat = GLES::GLTextureFormatType(createInfo.format).internalFormat;
        auto        destFormat         = GLES::GLTextureFormatType(createInfo.format).format;

        // From render-texture.cpp
        const bool isSubImage(info.dstOffset2D.x != 0 || info.dstOffset2D.y != 0 ||
                              info.srcExtent2D.width != (createInfo.size.width / (1 << info.level)) ||
                              info.srcExtent2D.height != (createInfo.size.height / (1 << info.level)));

        uint8_t* sourceBuffer                = nullptr;
        bool     sourceBufferReleaseRequired = false;
        if(source.sourceType == Graphics::TextureUpdateSourceInfo::Type::MEMORY)
        {
          sourceBuffer                = reinterpret_cast<uint8_t*>(source.memorySource.memory);
          sourceBufferReleaseRequired = true;
        }
        else
        {
          Dali::Integration::PixelDataBuffer pixelBufferData = Dali::Integration::GetPixelDataBuffer(source.pixelDataSource.pixelData);

          sourceBuffer                = pixelBufferData.buffer + info.srcOffset;
          sourceBufferReleaseRequired = Dali::Integration::IsPixelDataReleaseAfterUpload(source.pixelDataSource.pixelData) && info.srcOffset == 0u;
        }

        // Skip texture upload if given texture is already discarded for this render loop.
        if(mDiscardTextureSet.find(texture) == mDiscardTextureSet.end())
        {
          auto                 sourceStride = info.srcStride;
          std::vector<uint8_t> tempBuffer;

          uint8_t* srcBuffer = sourceBuffer;

          if(mGlAbstraction->TextureRequiresConverting(srcFormat, destFormat, isSubImage))
          {
            // Convert RGB to RGBA if necessary.
            if(texture->TryConvertPixelData(sourceBuffer, info.srcFormat, createInfo.format, info.srcSize, info.srcStride, info.srcExtent2D.width, info.srcExtent2D.height, tempBuffer))
            {
              srcBuffer    = &tempBuffer[0];
              sourceStride = 0u; // Converted buffer compacted. make stride as 0.
              srcFormat    = destFormat;
              srcType      = GLES::GLTextureFormatType(createInfo.format).type;
            }
          }

          // Calculate the maximum mipmap level for the texture
          texture->SetMaxMipMapLevel(Max(texture->GetMaxMipMapLevel(), info.level));

          GLenum bindTarget{GL_TEXTURE_2D};
          GLenum target{GL_TEXTURE_2D};

          if(createInfo.textureType == Graphics::TextureType::TEXTURE_CUBEMAP)
          {
            bindTarget = GL_TEXTURE_CUBE_MAP;
            target     = GL_TEXTURE_CUBE_MAP_POSITIVE_X + info.layer;
          }

          mGlAbstraction->PixelStorei(GL_UNPACK_ALIGNMENT, 1);
          mGlAbstraction->PixelStorei(GL_UNPACK_ROW_LENGTH, sourceStride);

          mCurrentContext->BindTexture(bindTarget, texture->GetGLTexture());

          if(!isSubImage)
          {
            if(!texture->IsCompressed())
            {
              mGlAbstraction->TexImage2D(target,
                                         info.level,
                                         destInternalFormat,
                                         info.srcExtent2D.width,
                                         info.srcExtent2D.height,
                                         0,
                                         srcFormat,
                                         srcType,
                                         srcBuffer);
            }
            else
            {
              mGlAbstraction->CompressedTexImage2D(target,
                                                   info.level,
                                                   destInternalFormat,
                                                   info.srcExtent2D.width,
                                                   info.srcExtent2D.height,
                                                   0,
                                                   info.srcSize,
                                                   srcBuffer);
            }
          }
          else
          {
            if(!texture->IsCompressed())
            {
              mGlAbstraction->TexSubImage2D(target,
                                            info.level,
                                            info.dstOffset2D.x,
                                            info.dstOffset2D.y,
                                            info.srcExtent2D.width,
                                            info.srcExtent2D.height,
                                            srcFormat,
                                            srcType,
                                            srcBuffer);
            }
            else
            {
              mGlAbstraction->CompressedTexSubImage2D(target,
                                                      info.level,
                                                      info.dstOffset2D.x,
                                                      info.dstOffset2D.y,
                                                      info.srcExtent2D.width,
                                                      info.srcExtent2D.height,
                                                      srcFormat,
                                                      info.srcSize,
                                                      srcBuffer);
            }
          }
          // Reset texture bind after using.
          mCurrentContext->BindTexture(bindTarget, 0);
        }

        if(sourceBufferReleaseRequired && sourceBuffer != nullptr)
        {
          if(source.sourceType == Graphics::TextureUpdateSourceInfo::Type::MEMORY)
          {
            free(reinterpret_cast<void*>(sourceBuffer));
          }
          else
          {
            Dali::Integration::ReleasePixelDataBuffer(source.pixelDataSource.pixelData);
          }
        }
        break;
      }
      default:
      {
        // TODO: other sources
        break;
      }
    }

    mTextureUpdateRequests.pop();
  }
}

void EglGraphicsController::UpdateTextures(const std::vector<TextureUpdateInfo>&       updateInfoList,
                                           const std::vector<TextureUpdateSourceInfo>& sourceList)
{
  // Store updates
  for(auto& info : updateInfoList)
  {
    mTextureUpdateRequests.push(std::make_pair(info, sourceList[info.srcReference]));
    auto& pair = mTextureUpdateRequests.back();
    switch(pair.second.sourceType)
    {
      case Graphics::TextureUpdateSourceInfo::Type::MEMORY:
      {
        auto& updateInfo = pair.first;
        auto& source     = pair.second;

        // allocate staging memory and copy the data
        // TODO: using PBO with GLES3, this is just naive
        // oldschool way

        uint8_t* stagingBuffer = reinterpret_cast<uint8_t*>(malloc(updateInfo.srcSize));

        if(DALI_UNLIKELY(stagingBuffer == nullptr))
        {
          DALI_LOG_ERROR("malloc is failed. request malloc size : %u\n", updateInfo.srcSize);
        }
        else
        {
          uint8_t* srcMemory = &reinterpret_cast<uint8_t*>(source.memorySource.memory)[updateInfo.srcOffset];

          std::copy(srcMemory, srcMemory + updateInfo.srcSize, stagingBuffer);

          mTextureUploadTotalCPUMemoryUsed += updateInfo.srcSize;
        }

        // store staging buffer
        source.memorySource.memory = stagingBuffer;
        break;
      }
      case Graphics::TextureUpdateSourceInfo::Type::PIXEL_DATA:
      {
        // Increase CPU memory usage since ownership of PixelData is now on mTextureUpdateRequests.
        mTextureUploadTotalCPUMemoryUsed += info.srcSize;
        break;
      }
      case Graphics::TextureUpdateSourceInfo::Type::BUFFER:
      {
        // TODO, with PBO support
        break;
      }
      case Graphics::TextureUpdateSourceInfo::Type::TEXTURE:
      {
        // TODO texture 2 texture in-GPU copy
        break;
      }
    }
  }

  // If upload buffer exceeds maximum size, flush.
  if(mTextureUploadTotalCPUMemoryUsed > TEXTURE_UPLOAD_MAX_BUFER_SIZE_MB * 1024 * 1024)
  {
    Flush();
    mTextureUploadTotalCPUMemoryUsed = 0;
  }
}

void EglGraphicsController::ProcessTextureMipmapGenerationQueue()
{
  if(mTextureMipmapGenerationRequests.empty())
  {
    return;
  }
  DALI_TRACE_SCOPE(gTraceFilter, "DALI_EGL_CONTROLLER_TEXTURE_MIPMAP");
  while(!mTextureMipmapGenerationRequests.empty())
  {
    auto* texture = mTextureMipmapGenerationRequests.front();

    if(mDiscardTextureSet.find(texture) == mDiscardTextureSet.end())
    {
      mCurrentContext->BindTexture(texture->GetGlTarget(), texture->GetGLTexture());
      mCurrentContext->GenerateMipmap(texture->GetGlTarget());
      // Reset texture bind after using.
      mCurrentContext->BindTexture(texture->GetGlTarget(), 0);

      mTextureMipmapGenerationRequests.pop();
    }
  }
}

void EglGraphicsController::GenerateTextureMipmaps(const Graphics::Texture& texture)
{
  mTextureMipmapGenerationRequests.push(static_cast<const GLES::Texture*>(&texture));
}

Graphics::UniquePtr<Memory> EglGraphicsController::MapBufferRange(const MapBufferInfo& mapInfo)
{
  // Mapping buffer requires the object to be created NOW
  // Workaround - flush now, otherwise there will be given a staging buffer
  // in case when the buffer is not there yet
  if(!mCreateBufferQueue.empty())
  {
    mGraphics->ActivateResourceContext();
    ProcessCreateQueues();
  }

  if(GetGLESVersion() < GLES::GLESVersion::GLES_30)
  {
    return Graphics::UniquePtr<Memory>(new GLES::Memory2(mapInfo, *this));
  }
  else
  {
    return Graphics::UniquePtr<Memory>(new GLES::Memory3(mapInfo, *this));
  }
}

bool EglGraphicsController::GetProgramParameter(Graphics::Program& program, uint32_t parameterId, void* outData)
{
  return static_cast<GLES::Program*>(&program)->GetImplementation()->GetParameter(parameterId, outData);
}

GLES::PipelineCache& EglGraphicsController::GetPipelineCache() const
{
  return *mPipelineCache;
}

Graphics::Texture* EglGraphicsController::CreateTextureByResourceId(uint32_t resourceId, const Graphics::TextureCreateInfo& createInfo)
{
  Graphics::Texture*                     ret = nullptr;
  Graphics::UniquePtr<Graphics::Texture> texture;

  auto iter = mExternalTextureResources.find(resourceId);
  DALI_ASSERT_ALWAYS(iter == mExternalTextureResources.end());

  texture = CreateTexture(createInfo, std::move(texture));

  ret = texture.get();

  mExternalTextureResources.insert(std::make_pair(resourceId, std::move(texture)));

  return ret;
}

void EglGraphicsController::DiscardTextureFromResourceId(uint32_t resourceId)
{
  auto iter = mExternalTextureResources.find(resourceId);
  if(iter != mExternalTextureResources.end())
  {
    mExternalTextureResources.erase(iter);
  }
}

Graphics::Texture* EglGraphicsController::GetTextureFromResourceId(uint32_t resourceId)
{
  Graphics::Texture* ret = nullptr;

  auto iter = mExternalTextureResources.find(resourceId);
  if(iter != mExternalTextureResources.end())
  {
    ret = iter->second.get();
  }

  return ret;
}

Graphics::UniquePtr<Graphics::Texture> EglGraphicsController::ReleaseTextureFromResourceId(uint32_t resourceId)
{
  Graphics::UniquePtr<Graphics::Texture> texture;

  auto iter = mExternalTextureResources.find(resourceId);
  if(iter != mExternalTextureResources.end())
  {
    texture = std::move(iter->second);
    mExternalTextureResources.erase(iter);
  }

  return texture;
}

const Matrix& EglGraphicsController::GetClipMatrix(const RenderTarget* renderTarget) const
{
  return Matrix::IDENTITY;
}

uint32_t EglGraphicsController::GetDeviceLimitation(Dali::Graphics::DeviceCapability capability)
{
  switch(capability)
  {
    case DeviceCapability::MIN_UNIFORM_BUFFER_OFFSET_ALIGNMENT:
    {
      GLint i = 0;
      glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &i);
      return i;
    }
    case DeviceCapability::SUPPORTED_GRAPHICS_FEATURE_FLAGS:
    {
      return static_cast<uint32_t>(DEFAULT_GRAPHICS_FEATURE_FLAGS);
    }
    case DeviceCapability::SUPPORTED_DYNAMIC_STATES:
    default:
    {
      return 0u;
    }
  }
}

bool EglGraphicsController::IsCompatible(const Graphics::RenderTarget& renderTargetA, const Graphics::RenderTarget& renderTargetB, const Graphics::RenderPass& renderPassA, const Graphics::RenderPass& renderPassB)
{
  return true;
}

void EglGraphicsController::UpdateRenderTarget(Graphics::RenderTarget& renderTarget, const Graphics::RenderTargetCreateInfo& renderTargetCreateInfo)
{
  auto glesRenderTarget     = static_cast<GLES::RenderTarget*>(&renderTarget);
  auto createInfo           = const_cast<RenderTargetCreateInfo*>(&glesRenderTarget->GetCreateInfo());
  createInfo->extent.width  = renderTargetCreateInfo.extent.width;
  createInfo->extent.height = renderTargetCreateInfo.extent.height;
}

} //namespace DALI_NAMESPACE::Graphics
