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
#include <dali/internal/app-entity/tizen/entity-data-host-tizen.h>

// EXTERNAL INCLUDES
#include <cstdlib>

#ifdef ENABLE_ENTITY_DATA_TIDL
#include <glib.h>
#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#endif

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/environment-variable.h>
#ifdef ENABLE_ENTITY_DATA_TIDL
#include <dali/devel-api/threading/thread.h>
#include <dali/extension-api/adaptor-framework/event-thread-callback.h>
#include <dali/integration-api/adaptor-framework/adaptor.h>
#include <dali/integration-api/adaptor-framework/log-factory-interface.h>
#include <dali/integration-api/debug.h>

// GENERATED INCLUDES
#include <view-stub.h>
#endif // ENABLE_ENTITY_DATA_TIDL

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
using Dali::Integration::FocusedActorProvider;
#ifdef ENABLE_ENTITY_DATA_TIDL
namespace Generated = ::rpc_port::implview;

class EntityDataRpcThread : public Dali::Thread
{
  using Task = std::function<void()>;

public:
  explicit EntityDataRpcThread(EntityDataService& service)
  : mService(service),
    mLogFactory(Dali::Adaptor::IsAvailable() ? &Dali::Adaptor::Get().GetLogFactory() : nullptr),
    mContext(g_main_context_new(), g_main_context_unref),
    mLoop(g_main_loop_new(mContext.get(), false), g_main_loop_unref),
    mMainCallback(Dali::Callback<void()>::New(this, &EntityDataRpcThread::ProcessMainRequests))
  {
  }

  ~EntityDataRpcThread() override
  {
    // A queued stop also works if Listen() has yet to return.
    std::unique_ptr<GSource, decltype(&g_source_unref)> source(g_idle_source_new(), g_source_unref);
    g_source_set_priority(source.get(), G_PRIORITY_HIGH);
    g_source_set_callback(source.get(), QuitLoop, mLoop.get(), nullptr);
    g_source_attach(source.get(), mContext.get());
    Join();
  }

  bool IsListening() const
  {
    return mListening.load();
  }

  void PostToMain(Task request)
  {
    {
      std::lock_guard<std::mutex> lock(mRequestMutex);
      mMainRequests.push_back(std::move(request));
    }
    mMainCallback.Trigger();
  }

  void PostToRpc(Task task)
  {
    std::unique_ptr<GSource, decltype(&g_source_unref)> source(g_idle_source_new(), g_source_unref);
    g_source_set_priority(source.get(), G_PRIORITY_DEFAULT);
    g_source_set_callback(source.get(), RunTask, new Task(std::move(task)), DeleteTask);
    g_source_attach(source.get(), mContext.get());
  }

private:
  void Run() override;

  static gboolean QuitLoop(gpointer data)
  {
    g_main_loop_quit(static_cast<GMainLoop*>(data));
    return false;
  }

  static gboolean RunTask(gpointer data)
  {
    (*static_cast<Task*>(data))();
    return false;
  }

  static void DeleteTask(gpointer data)
  {
    delete static_cast<Task*>(data);
  }

  void ProcessMainRequests()
  {
    std::vector<Task> requests;
    {
      std::lock_guard<std::mutex> lock(mRequestMutex);
      requests.swap(mMainRequests);
    }
    for(auto& request : requests)
    {
      request();
    }
  }

private:
  EntityDataService&                                            mService;
  const Dali::LogFactoryInterface*                               mLogFactory;
  std::atomic<bool>                                             mListening{false};
  std::unique_ptr<GMainContext, decltype(&g_main_context_unref)> mContext;
  std::unique_ptr<GMainLoop, decltype(&g_main_loop_unref)>        mLoop;
  std::mutex                                                    mRequestMutex;
  std::vector<Task>                                             mMainRequests;
  Dali::Extension::EventThreadCallback                          mMainCallback;
};

namespace
{
#if defined(DEBUG_ENABLED)
Dali::Integration::Log::Filter* gLogFilter = Dali::Integration::Log::Filter::New(Debug::NoLogging, false, "LOG_ENTITY_DATA");
#endif

/// Converts internal EntityData into the generated TizenEntityView.
Generated::TizenEntityView ToTizenEntityView(const EntityData& entityData)
{
  Generated::ScreenBounds screenBounds(static_cast<double>(entityData.screenBounds.x),
                                       static_cast<double>(entityData.screenBounds.y),
                                       static_cast<double>(entityData.screenBounds.width),
                                       static_cast<double>(entityData.screenBounds.height));
  Generated::WindowBounds windowBounds(static_cast<double>(entityData.windowBounds.x),
                                       static_cast<double>(entityData.windowBounds.y),
                                       static_cast<double>(entityData.windowBounds.width),
                                       static_cast<double>(entityData.windowBounds.height));
  Generated::Annotation   annotation(entityData.annotation.entityId, entityData.annotation.entityType, entityData.annotation.entityInfo);

  // TizenEntity base fields: Id, Extra (Extra is unused by this contract).
  return Generated::TizenEntityView(entityData.actorId, std::string(), entityData.actorTypeName, entityData.description, screenBounds, windowBounds, entityData.isFocused, entityData.isEnabled, annotation);
}

/**
 * @brief Per-connection TIDL request handler that delegates the entity-data
 * actions to the shared EntityDataService and maps generated/internal types.
 */
class EntityDataTidlRequestHandler : public Generated::stub::TizenActionView::ServiceBase
{
public:
  EntityDataTidlRequestHandler(EntityDataService& service, EntityDataRpcThread& thread, std::string sender, std::string instance)
  : ServiceBase(std::move(sender), std::move(instance)),
    mService(service),
    mThread(thread)
  {
  }

  void OnCreate() override
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host OnCreate: sender=%s instance=%s\n",
                  GetSender().c_str(), GetInstance().c_str());
  }

  void OnTerminate() override
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host OnTerminate: sender=%s instance=%s\n",
                  GetSender().c_str(), GetInstance().c_str());
  }

  Generated::TizenEntityStatus FindById(std::string id, Generated::TizenEntityView&) override
  {
    return Defer<Generated::TizenEntityView>(DeferFindById(), [id = std::move(id)](EntityDataService& service, Generated::TizenEntityView& output)
    {
      return FindByIdOnMain(service, id, output);
    });
  }

  Generated::TizenEntityStatus GetFocusedView(Generated::TizenEntityView&) override
  {
    return Defer<Generated::TizenEntityView>(DeferGetFocusedView(), [](EntityDataService& service, Generated::TizenEntityView& output)
    {
      return GetFocusedViewOnMain(service, output);
    });
  }

  Generated::TizenEntityStatus GetAnnotatedViews(std::vector<Generated::TizenEntityView>&) override
  {
    return Defer<std::vector<Generated::TizenEntityView>>(DeferGetAnnotatedViews(), [](EntityDataService& service, std::vector<Generated::TizenEntityView>& output)
    {
      return GetAnnotatedViewsOnMain(service, output);
    });
  }

  Generated::TizenEntityStatus GetScreenSummary(std::optional<Generated::TizenEntityScreenSummary>&) override
  {
    return Defer<std::optional<Generated::TizenEntityScreenSummary>>(DeferGetScreenSummary(), [](EntityDataService& service, std::optional<Generated::TizenEntityScreenSummary>& output)
    {
      return GetScreenSummaryOnMain(service, output);
    });
  }

private:
  template<typename Output, typename Responder, typename Query>
  Generated::TizenEntityStatus Defer(std::shared_ptr<Responder> responder, Query query)
  {
    // The connection can close while the main thread is handling the query.
    // The generated responder holds a weak reference and checks it on the RPC thread.
    mThread.PostToMain([thread = &mThread, service = &mService, responder = std::move(responder), query = std::move(query)]
    {
      try
      {
        Output output;
        auto status = query(*service, output);
        thread->PostToRpc([responder, status = std::move(status), output = std::move(output)]() mutable
        {
          responder->Reply(std::move(status), std::move(output));
        });
      }
      catch(const std::exception& error)
      {
        thread->PostToRpc([responder, message = std::string(error.what())]
        {
          responder->Reject(Generated::stub::RemoteException(RPC_PORT_ERROR_IO_ERROR, message));
        });
      }
    });
    return {};
  }

  static Generated::TizenEntityStatus FindByIdOnMain(EntityDataService& service, const std::string& id, Generated::TizenEntityView& generatedView)
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host FindById: request id=%s\n", id.c_str());
    EntityData entityData;
    if(!service.FindByActorId(id, entityData))
    {
      DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host FindById: not found id=%s\n", id.c_str());
      return Generated::TizenEntityStatus(false, "View not found");
    }

    generatedView = ToTizenEntityView(entityData);
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host FindById: response id=%s type=%s entityId=%s\n",
                  entityData.actorId.c_str(), generatedView.GetType().c_str(),
                  generatedView.GetAnnotation().GetEntityId().c_str());
    return Generated::TizenEntityStatus(true, std::string());
  }

  static Generated::TizenEntityStatus GetFocusedViewOnMain(EntityDataService& service, Generated::TizenEntityView& generatedView)
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetFocusedView: request\n");
    EntityData entityData;
    if(!service.GetFocusedEntityData(entityData))
    {
      DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetFocusedView: no focused view\n");
      return Generated::TizenEntityStatus(false, "No focused view");
    }
    generatedView = ToTizenEntityView(entityData);
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetFocusedView: response id=%s type=%s entityId=%s\n",
                  entityData.actorId.c_str(), generatedView.GetType().c_str(),
                  generatedView.GetAnnotation().GetEntityId().c_str());
    return Generated::TizenEntityStatus(true, std::string());
  }

  static Generated::TizenEntityStatus GetAnnotatedViewsOnMain(EntityDataService& service, std::vector<Generated::TizenEntityView>& views)
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetAnnotatedViews: request\n");
    std::vector<EntityData> entityDataList;
    if(!service.GetAnnotatedEntities(entityDataList))
    {
      views.clear();
      DALI_LOG_ERROR("Failed to enumerate annotated entities\n");
      return Generated::TizenEntityStatus(false, "Failed to enumerate annotated views");
    }
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetAnnotatedViews: service count=%zu\n", entityDataList.size());

    views.clear();
    views.reserve(entityDataList.size());
    for(const auto& entityData : entityDataList)
    {
      DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetAnnotatedViews: id=%s type=%s entityId=%s\n",
                    entityData.actorId.c_str(), entityData.actorTypeName.c_str(), entityData.annotation.entityId.c_str());
      views.push_back(ToTizenEntityView(entityData));
    }
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetAnnotatedViews: response count=%zu\n", views.size());
    return Generated::TizenEntityStatus(true, std::string());
  }

  static Generated::TizenEntityStatus GetScreenSummaryOnMain(EntityDataService& service, std::optional<Generated::TizenEntityScreenSummary>& screen)
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetScreenSummary: request\n");
    std::string summary;
    if(!service.GetScreenSummary(summary))
    {
      DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetScreenSummary: no summary available\n");
      return Generated::TizenEntityStatus(false, "unavailable: no screen summary");
    }
    screen = Generated::TizenEntityScreenSummary(std::nullopt, std::nullopt, std::move(summary));
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host GetScreenSummary: response\n");
    return Generated::TizenEntityStatus(true, std::string());
  }

private:
  EntityDataService&   mService;
  EntityDataRpcThread& mThread;
};

/// Creates an EntityDataTidlRequestHandler for each connecting client.
class EntityDataServiceFactory : public Generated::stub::TizenActionView::ServiceBase::Factory
{
public:
  EntityDataServiceFactory(EntityDataService& service, EntityDataRpcThread& thread)
  : mService(service),
    mThread(thread)
  {
  }

  std::unique_ptr<Generated::stub::TizenActionView::ServiceBase> CreateService(std::string sender, std::string instance) override
  {
    DALI_LOG_INFO(gLogFilter, Debug::Verbose, "EntityData host CreateService: sender=%s instance=%s\n",
                  sender.c_str(), instance.c_str());
    return std::make_unique<EntityDataTidlRequestHandler>(mService, mThread, std::move(sender), std::move(instance));
  }

private:
  EntityDataService&   mService;
  EntityDataRpcThread& mThread;
};

} // namespace

void EntityDataRpcThread::Run()
{
  if(mLogFactory)
  {
    mLogFactory->InstallLogFunction();
  }

  g_main_context_push_thread_default(mContext.get());
  try
  {
    Generated::stub::TizenActionView stub;
    stub.Listen(std::make_shared<EntityDataServiceFactory>(mService, *this));
    mListening.store(true);
    DALI_LOG_INFO(gLogFilter, Debug::General, "Tizen.Action.View TIDL stub is listening\n");
    g_main_loop_run(mLoop.get());
    mListening.store(false);
  }
  catch(const std::exception& error)
  {
    DALI_LOG_ERROR("Failed to start Tizen.Action.View TIDL stub: %s\n", error.what());
  }
  g_main_context_pop_thread_default(mContext.get());
  Dali::Integration::Log::UninstallLogFunction();
}
#endif // ENABLE_ENTITY_DATA_TIDL

EntityDataHostTizen::EntityDataHostTizen(FocusedActorProvider* provider)
: mService(std::make_unique<EntityDataService>(provider))
{
#ifdef ENABLE_ENTITY_DATA_TIDL
  try
  {
    mRpcThread = std::make_unique<EntityDataRpcThread>(*mService);
    mRpcThread->Start();
  }
  catch(const std::exception& error)
  {
    DALI_LOG_ERROR("Failed to start Tizen.Action.View RPC worker: %s\n", error.what());
    mRpcThread.reset();
  }
#endif // ENABLE_ENTITY_DATA_TIDL
}

EntityDataHostTizen::~EntityDataHostTizen() = default;

EntityDataService& EntityDataHostTizen::GetService()
{
  return *mService;
}

bool EntityDataHostTizen::IsListening() const
{
#ifdef ENABLE_ENTITY_DATA_TIDL
  return mRpcThread && mRpcThread->IsListening();
#else
  return false;
#endif // ENABLE_ENTITY_DATA_TIDL
}

} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE

std::unique_ptr<Dali::Internal::Adaptor::EntityDataHost> Dali::Internal::Adaptor::CreateEntityDataHost(Dali::Integration::FocusedActorProvider* provider)
{
  auto disabled = Dali::EnvironmentVariable::GetEnvironmentVariable("DALI_DISABLE_ENTITY_DATA_TIDL");
  if(disabled && std::atoi(disabled))
  {
    return nullptr;
  }
  return std::make_unique<Dali::Internal::Adaptor::EntityDataHostTizen>(provider);
}
