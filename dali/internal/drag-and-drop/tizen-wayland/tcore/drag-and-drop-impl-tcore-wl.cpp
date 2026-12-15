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
#include <dali/internal/drag-and-drop/tizen-wayland/tcore/drag-and-drop-impl-tcore-wl.h>

// EXTERNAL INCLUDES
#include <dali/devel-api/common/singleton-service.h>
#include <dali/integration-api/debug.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

// INTERNAL INCLUDES
#include <dali/internal/drag-and-drop/common/drag-and-drop-factory.h>
#include <dali/internal/window-system/common/window-impl.h>
#include <dali/internal/window-system/common/window-system-impl.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace
{
static constexpr Dali::TypeInfoId gSingletonTypeInfoId = DALI_TYPE_ID(Dali::DragAndDrop);

static constexpr int32_t MAX_MIME_SIZE = 10;

/**
 * @brief Holds the mime types of a data offer and frees them when it goes out of scope.
 */
class MimeTypeList
{
public:
  explicit MimeTypeList(tizen_core_wl_data_offer_h offer)
  {
    mValid = tizen_core_wl_data_get_mimes(offer, &mMimes, &mCount) == TIZEN_CORE_WL_ERROR_NONE && mMimes;
  }

  ~MimeTypeList()
  {
    if(mMimes)
    {
      for(int i = 0; i < mCount; ++i)
      {
        std::free(mMimes[i]);
      }
      std::free(mMimes);
    }
  }

  MimeTypeList(const MimeTypeList&)            = delete;
  MimeTypeList& operator=(const MimeTypeList&) = delete;

  /// @return true if the mime types were retrieved.
  explicit operator bool() const
  {
    return mValid;
  }

  /// @return The mime type array, Count() entries long.
  char** Get() const
  {
    return mMimes;
  }

  /// @return The number of mime types.
  int Count() const
  {
    return mCount;
  }

private:
  char** mMimes{nullptr};
  int    mCount{0};
  bool   mValid{false};
};
} // namespace

static bool IsIntersection(int px, int py, int tx, int ty, int tw, int th)
{
  return (px >= tx && py >= ty && px <= (tx + tw) && py <= (ty + th));
}

static tizen_core_wl_window_h GetWindowFromNativeHandle(const Dali::Any& handle)
{
  if(handle.Empty())
  {
    return nullptr;
  }
  if(handle.IsType<tizen_core_wl_window_h>())
  {
    return AnyCast<tizen_core_wl_window_h>(handle);
  }
  return nullptr;
}

static void TcoreEventDataSend(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  dndImpl->SendData(event_data);
}

static void TcoreEventDataSourceEnd(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl   = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  bool  cancelled = false;
  if(tizen_core_wl_event_data_source_end_get_cancelled(
       static_cast<tizen_core_wl_event_data_source_end_h>(event_data), &cancelled) == TIZEN_CORE_WL_ERROR_NONE)
  {
    if(cancelled)
    {
      dndImpl->CallSourceEvent(Dali::DragAndDrop::SourceEventType::CANCEL);
    }
    else
    {
      dndImpl->CallSourceEvent(Dali::DragAndDrop::SourceEventType::ACCEPT);
    }
  }
}

static void TcoreEventDataSourceDrop(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  dndImpl->CallSourceEvent(Dali::DragAndDrop::SourceEventType::FINISH);
}

static void TcoreEventOfferDataReady(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  dndImpl->ReceiveData(event_data);
}

static void TcoreEventDataMotion(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  dndImpl->CalculateDragEvent(event_data);
}

static void TcoreEventDataDrop(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  dndImpl->CalculateViewRegion(event_data);
}

static void TcoreEventDataEnter(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  tizen_core_wl_data_offer_h offer = nullptr;
  if(tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event_data), &offer) == TIZEN_CORE_WL_ERROR_NONE && offer)
  {
    tizen_core_wl_data_accept(offer, nullptr);
  }
}

static void TcoreEventDataLeave(void* event_data, tizen_core_wl_event_type_e event_type, void* user_data)
{
  auto* dndImpl = reinterpret_cast<DragAndDropTcoreWl*>(user_data);
  dndImpl->ResetDropTargets();
}

Dali::DragAndDrop GetDragAndDrop()
{
  Dali::DragAndDrop      dnd;
  Dali::SingletonService service(SingletonService::Get());
  if(service)
  {
    Dali::BaseHandle handle = service.GetSingleton(gSingletonTypeInfoId);
    if(handle)
    {
      dnd = Dali::DragAndDrop(static_cast<DragAndDrop*>(handle.GetObjectPtr()));
    }
    else
    {
      dnd = Dali::DragAndDrop(DragAndDropTcoreWl::NewForBaseHandle());
      service.Register(gSingletonTypeInfoId, dnd);
    }
  }
  return dnd;
}

class DragAndDropFactoryTcoreWl : public DragAndDropFactory
{
public:
  Dali::DragAndDrop CreateDragAndDrop() override
  {
    return GetDragAndDrop();
  }
};

std::unique_ptr<DragAndDropFactory> GetDragAndDropFactory()
{
  return std::unique_ptr<DragAndDropFactory>(new DragAndDropFactoryTcoreWl());
}

DragAndDropTcoreWl::DragAndDropTcoreWl()
{
  WindowSystem::AddTcoreDisplayObserver(*this);

  tizen_core_wl_display_h display = WindowSystem::GetTcoreDisplay();
  if(!display)
  {
    return;
  }

  tizen_core_event_h event = nullptr;
  if(tizen_core_wl_display_get_event(display, &event) != TIZEN_CORE_WL_ERROR_NONE || !event)
  {
    return;
  }

  tizen_core_wl_event_listener_h h = nullptr;

  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_SOURCE_SEND, TcoreEventDataSend, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mSendHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_SOURCE_END, TcoreEventDataSourceEnd, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mSourceEndHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_SOURCE_DROP, TcoreEventDataSourceDrop, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mSourceDropHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_READY, TcoreEventOfferDataReady, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mReceiveHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_MOTION, TcoreEventDataMotion, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mMotionHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_DROP, TcoreEventDataDrop, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mDropHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_ENTER, TcoreEventDataEnter, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mEnterHandler = h;
  }
  if(tizen_core_wl_event_add_listener(event, TIZEN_CORE_WL_EVENT_DATA_LEAVE, TcoreEventDataLeave, this, &h) == TIZEN_CORE_WL_ERROR_NONE)
  {
    mLeaveHandler = h;
  }

  mEvent = event;
}

DragAndDropTcoreWl::~DragAndDropTcoreWl()
{
  WindowSystem::RemoveTcoreDisplayObserver(*this);
  RemoveListeners();
}

void DragAndDropTcoreWl::OnTcoreDisplayDestroy()
{
  RemoveListeners();
  mEvent = nullptr;
}

void DragAndDropTcoreWl::RemoveListeners()
{
  if(!mEvent)
  {
    return;
  }
  for(tizen_core_wl_event_listener_h* handler : {&mSendHandler, &mSourceEndHandler, &mSourceDropHandler, &mReceiveHandler, &mMotionHandler, &mDropHandler, &mEnterHandler, &mLeaveHandler})
  {
    if(*handler)
    {
      tizen_core_wl_event_remove_listener(mEvent, *handler);
      *handler = nullptr;
    }
  }
}

bool DragAndDropTcoreWl::StartDragAndDrop(Dali::Actor source, Dali::Window shadowWindow, const Dali::DragAndDrop::DragData& data, SourceCallback callback)
{
  auto parent = Dali::Window::Get(source);

  mDataMap.clear();
  for(uint32_t i = 0u; i < data.GetDataCount(); ++i)
  {
    const Dali::String mimeType            = data.GetMimeType(i);
    mDataMap[std::string(mimeType.CStr())] = std::string(data.GetData(i).CStr());
  }

  mSourceCallback = callback;
  mDragWindow     = shadowWindow;

  tizen_core_wl_window_h parentWindow = GetWindowFromNativeHandle(parent.GetNativeHandle());
  tizen_core_wl_window_h dragWindow   = GetWindowFromNativeHandle(mDragWindow.GetNativeHandle());
  if(!parentWindow || !dragWindow)
  {
    return false;
  }

  tizen_core_wl_display_h display   = nullptr;
  tizen_core_wl_seat_h    seat      = nullptr;
  tizen_core_wl_data_h    tcoreData = nullptr;
  if(tizen_core_wl_window_get_display(parentWindow, &display) != TIZEN_CORE_WL_ERROR_NONE || !display)
  {
    return false;
  }
  if(tizen_core_wl_display_get_default_seat(display, &seat) != TIZEN_CORE_WL_ERROR_NONE || !seat)
  {
    return false;
  }
  if(tizen_core_wl_seat_get_data(seat, &tcoreData) != TIZEN_CORE_WL_ERROR_NONE)
  {
    return false;
  }

  // Keep the MIME strings alive until the backend has copied them.
  const uint32_t            mimeTypesCount = data.GetDataCount();
  std::vector<Dali::String> mimeTypes(mimeTypesCount);
  std::vector<const char*>  waylandMimeTypes(mimeTypes.size() + 1u);
  for(uint32_t i = 0u; i < mimeTypesCount; ++i)
  {
    mimeTypes[i]        = data.GetMimeType(i);
    waylandMimeTypes[i] = mimeTypes[i].CStr();
  }
  waylandMimeTypes[mimeTypesCount] = nullptr;

  if(tizen_core_wl_data_set_drag_types(tcoreData, waylandMimeTypes.data()) != TIZEN_CORE_WL_ERROR_NONE)
  {
    return false;
  }
  if(tizen_core_wl_data_start_drag(tcoreData, parentWindow, dragWindow, &mSerial) != TIZEN_CORE_WL_ERROR_NONE)
  {
    return false;
  }

  CallSourceEvent(Dali::DragAndDrop::SourceEventType::START);
  return true;
}

bool DragAndDropTcoreWl::AddListener(Dali::Actor target, const Dali::String& mimeType, DragCallback callback)
{
  for(auto itr = mDropTargets.begin(); itr != mDropTargets.end(); ++itr)
  {
    if((*itr).target == target)
    {
      return false;
    }
  }

  auto                   window       = Dali::Window::Get(target);
  tizen_core_wl_window_h parentWindow = nullptr;

  if(!window)
  {
    target.SceneConnectedSignal().Connect(this, &DragAndDropTcoreWl::DropTargetSceneOn);
  }
  else
  {
    parentWindow = GetWindowFromNativeHandle(window.GetNativeHandle());
    if(!parentWindow)
    {
      return false;
    }
  }

  DropTarget targetData;
  targetData.target       = target;
  targetData.mimeType     = mimeType.CStr();
  targetData.callback     = callback;
  targetData.inside       = false;
  targetData.parentWindow = parentWindow;
  mDropTargets.push_back(targetData);
  return true;
}

bool DragAndDropTcoreWl::AddListener(Dali::Window target, const Dali::String& mimeType, DragCallback callback)
{
  for(auto itr = mDropWindowTargets.begin(); itr != mDropWindowTargets.end(); ++itr)
  {
    if((*itr).target == target)
    {
      return false;
    }
  }

  tizen_core_wl_window_h window = GetWindowFromNativeHandle(target.GetNativeHandle());
  if(!window)
  {
    return false;
  }

  DropWindowTarget targetData;
  targetData.target   = target;
  targetData.mimeType = mimeType.CStr();
  targetData.callback = callback;
  targetData.inside   = false;
  targetData.window   = window;
  mDropWindowTargets.push_back(targetData);
  return true;
}

bool DragAndDropTcoreWl::RemoveListener(Dali::Actor target)
{
  for(auto itr = mDropTargets.begin(); itr != mDropTargets.end(); ++itr)
  {
    if((*itr).target == target)
    {
      mDropTargets.erase(itr);
      return true;
    }
  }
  return true;
}

bool DragAndDropTcoreWl::RemoveListener(Dali::Window target)
{
  for(auto itr = mDropWindowTargets.begin(); itr != mDropWindowTargets.end(); ++itr)
  {
    if((*itr).target == target)
    {
      mDropWindowTargets.erase(itr);
      return true;
    }
  }
  return true;
}

void DragAndDropTcoreWl::CallSourceEvent(Dali::DragAndDrop::SourceEventType type)
{
  if(mSourceCallback)
  {
    mSourceCallback(type);
    if(type != Dali::DragAndDrop::SourceEventType::START)
    {
      mDragWindow.Reset();
    }
  }
}

void DragAndDropTcoreWl::ResetDropTargets()
{
  for(std::size_t i = 0; i < mDropTargets.size(); i++)
  {
    if(mDropTargets[i].inside)
    {
      DragEventBuilder dragEvent;
      dragEvent.SetAction(Dali::DragAndDrop::DragType::LEAVE);
      dragEvent.SetPosition(Dali::Vector2(-1, -1));
      mDropTargets[i].callback(dragEvent);
    }
    mDropTargets[i].inside = false;
  }
  for(std::size_t i = 0; i < mDropWindowTargets.size(); i++)
  {
    if(mDropWindowTargets[i].inside)
    {
      DragEventBuilder dragEvent;
      dragEvent.SetAction(Dali::DragAndDrop::DragType::LEAVE);
      dragEvent.SetPosition(Dali::Vector2(-1, -1));
      mDropWindowTargets[i].callback(dragEvent);
    }
    mDropWindowTargets[i].inside = false;
  }
}

void DragAndDropTcoreWl::SendData(void* event)
{
  auto*    ev      = static_cast<tizen_core_wl_event_data_source_send_h>(event);
  char*    typeStr = nullptr;
  int      fd      = -1;
  uint32_t serial  = 0;
  if(tizen_core_wl_event_data_source_send_get_type(ev, &typeStr) != TIZEN_CORE_WL_ERROR_NONE || !typeStr)
  {
    return;
  }
  std::unique_ptr<char, decltype(&std::free)> typeGuard(typeStr, &std::free);
  if(tizen_core_wl_event_data_source_send_get_fd(ev, &fd) != TIZEN_CORE_WL_ERROR_NONE || fd < 0)
  {
    return;
  }
  tizen_core_wl_event_data_source_base_get_serial(static_cast<tizen_core_wl_event_data_source_base_h>(event), &serial);

  if(serial != mSerial)
  {
    close(fd);
    return;
  }

  auto iter = mDataMap.find(typeStr);
  if(iter != mDataMap.end())
  {
    const std::string& dataStr  = iter->second;
    size_t             dataSize = dataStr.size() + 1u;
    ssize_t            ret      = write(fd, dataStr.c_str(), dataSize);
    if(DALI_UNLIKELY(ret != static_cast<ssize_t>(dataSize)))
    {
      DALI_LOG_ERROR("SendData write failed: %zd\n", ret);
    }
  }
  close(fd);
}

void DragAndDropTcoreWl::ReceiveData(void* event)
{
  auto*       ev       = static_cast<tizen_core_wl_event_data_ready_h>(event);
  void*       dataPtr  = nullptr;
  int         len      = 0;
  const char* mimetype = nullptr;
  tizen_core_wl_event_data_ready_get_data(ev, &dataPtr);
  tizen_core_wl_event_data_ready_get_len(ev, &len);
  tizen_core_wl_event_data_ready_get_mimetype(ev, &mimetype);

  if(mTargetIndex != -1)
  {
    const char*      mimes[] = {mimetype ? mimetype : "", nullptr};
    DragEventBuilder dragEvent(Dali::DragAndDrop::DragType::DROP, mPosition);
    dragEvent.AddMimeType(mimes[0]);
    dragEvent.SetData(dataPtr ? static_cast<char*>(dataPtr) : "");
    mDropTargets[mTargetIndex].callback(dragEvent);
    mDropTargets[mTargetIndex].inside = false;
  }
  mTargetIndex = -1;

  tizen_core_wl_window_h eventWindow = nullptr;
  tizen_core_wl_event_data_ready_get_window(ev, &eventWindow);

  if(mWindowTargetIndex != -1)
  {
    const char*      mimes[] = {mimetype ? mimetype : "", nullptr};
    DragEventBuilder dragEvent(Dali::DragAndDrop::DragType::DROP, mWindowPosition);
    dragEvent.AddMimeType(mimes[0]);
    dragEvent.SetData(dataPtr ? static_cast<char*>(dataPtr) : "");
    mDropWindowTargets[mWindowTargetIndex].callback(dragEvent);
    mDropWindowTargets[mWindowTargetIndex].inside = false;
  }
  else if(eventWindow)
  {
    for(std::size_t i = 0; i < mDropWindowTargets.size(); i++)
    {
      if(mDropWindowTargets[i].window == eventWindow)
      {
        const char*      mimes[] = {mimetype ? mimetype : "", nullptr};
        DragEventBuilder dragEvent(Dali::DragAndDrop::DragType::DROP, mWindowPosition);
        dragEvent.AddMimeType(mimes[0]);
        dragEvent.SetData(dataPtr ? static_cast<char*>(dataPtr) : "");
        mDropWindowTargets[i].callback(dragEvent);
        break;
      }
    }
  }
  mWindowTargetIndex = -1;
}

Vector2 DragAndDropTcoreWl::RecalculatePositionByOrientation(int x, int y, Dali::Window window)
{
  int screenWidth, screenHeight;
  Internal::Adaptor::WindowSystem::GetScreenSize(screenWidth, screenHeight);
  Internal::Adaptor::Window& windowImpl   = Dali::GetImplementation(window);
  int                        angle        = windowImpl.GetCurrentWindowRotationAngle();
  auto                       positionSize = window.GetPositionSize();

  int newX, newY;
  if(angle == 90)
  {
    newX = (positionSize.width - 1) - y;
    newY = x;
  }
  else if(angle == 180)
  {
    newX = (positionSize.height - 1) - x;
    newY = (positionSize.width - 1) - y;
  }
  else if(angle == 270)
  {
    newX = y;
    newY = (positionSize.height - 1) - x;
  }
  else
  {
    newX = x;
    newY = y;
  }
  return Dali::Vector2(static_cast<float>(newX), static_cast<float>(newY));
}

void DragAndDropTcoreWl::TriggerDragEventForTarget(int targetIndex, void* event, char** mimes, int mimesCount, DragEventBuilder& dragEvent)
{
  tizen_core_wl_event_data_motion_h ev = static_cast<tizen_core_wl_event_data_motion_h>(event);
  int                               x = 0, y = 0;
  tizen_core_wl_event_data_motion_get_position(ev, &x, &y);

  Vector2       position      = mDropTargets[targetIndex].target.GetProperty<Vector2>(Dali::Actor::Property::SCREEN_POSITION);
  Vector2       size          = mDropTargets[targetIndex].target.GetProperty<Vector2>(Dali::Actor::Property::SIZE);
  Dali::Window  window        = Dali::Window::Get(mDropTargets[targetIndex].target);
  Dali::Vector2 cursor        = RecalculatePositionByOrientation(x, y, window);
  bool          currentInside = IsIntersection(static_cast<int>(cursor.x), static_cast<int>(cursor.y), static_cast<int>(position.x), static_cast<int>(position.y), static_cast<int>(size.width), static_cast<int>(size.height));

  tizen_core_wl_data_offer_h offer = nullptr;
  tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event), &offer);

  if(currentInside && !mDropTargets[targetIndex].inside)
  {
    mDropTargets[targetIndex].inside = true;
    dragEvent.SetAction(Dali::DragAndDrop::DragType::ENTER);
    dragEvent.SetPosition(cursor);
    mDropTargets[targetIndex].callback(dragEvent);
    if(offer && mimes)
    {
      tizen_core_wl_data_set_mimes(offer, mimes);
    }
  }
  else if(!currentInside && mDropTargets[targetIndex].inside)
  {
    mDropTargets[targetIndex].inside = false;
    dragEvent.SetAction(Dali::DragAndDrop::DragType::LEAVE);
    dragEvent.SetPosition(cursor);
    mDropTargets[targetIndex].callback(dragEvent);
    if(offer)
    {
      tizen_core_wl_data_accept(offer, nullptr);
    }
  }
  else if(currentInside && mDropTargets[targetIndex].inside)
  {
    dragEvent.SetAction(Dali::DragAndDrop::DragType::MOVE);
    dragEvent.SetPosition(cursor);
    mDropTargets[targetIndex].callback(dragEvent);
  }
}

void DragAndDropTcoreWl::ProcessDragEventsForTargets(void* event, DragEventBuilder& dragEvent, char** mimes, int mimesCount)
{
  tizen_core_wl_window_h eventWindow = nullptr;
  tizen_core_wl_event_data_base_get_window(static_cast<tizen_core_wl_event_data_base_h>(event), &eventWindow);

  for(std::size_t targetIndex = 0; targetIndex < mDropTargets.size(); targetIndex++)
  {
    if(mDropTargets[targetIndex].parentWindow != eventWindow)
    {
      continue;
    }
    TriggerDragEventForTarget(static_cast<int>(targetIndex), event, mimes, mimesCount, dragEvent);
  }
}

void DragAndDropTcoreWl::TriggerDragEventForWindowTarget(int targetIndex, void* event, char** mimes, int mimesCount, DragEventBuilder& dragEvent)
{
  tizen_core_wl_event_data_motion_h ev = static_cast<tizen_core_wl_event_data_motion_h>(event);
  int                               x = 0, y = 0;
  tizen_core_wl_event_data_motion_get_position(ev, &x, &y);

  Dali::Window  window        = mDropWindowTargets[targetIndex].target;
  auto          positionSize  = window.GetPositionSize();
  Dali::Vector2 cursor        = RecalculatePositionByOrientation(x, y, window);
  bool          currentInside = IsIntersection(
    static_cast<int>(cursor.x) + positionSize.x, static_cast<int>(cursor.y) + positionSize.y,
    positionSize.x, positionSize.y, positionSize.width, positionSize.height);

  tizen_core_wl_data_offer_h offer = nullptr;
  tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event), &offer);

  if(currentInside && !mDropWindowTargets[targetIndex].inside)
  {
    mDropWindowTargets[targetIndex].inside = true;
    dragEvent.SetAction(Dali::DragAndDrop::DragType::ENTER);
    dragEvent.SetPosition(cursor);
    mDropWindowTargets[targetIndex].callback(dragEvent);
    if(offer && mimes)
    {
      tizen_core_wl_data_set_mimes(offer, mimes);
    }
  }
  else if(!currentInside && mDropWindowTargets[targetIndex].inside)
  {
    mDropWindowTargets[targetIndex].inside = false;
    dragEvent.SetAction(Dali::DragAndDrop::DragType::LEAVE);
    dragEvent.SetPosition(cursor);
    mDropWindowTargets[targetIndex].callback(dragEvent);
    if(offer)
    {
      tizen_core_wl_data_accept(offer, nullptr);
    }
  }
  else if(currentInside && mDropWindowTargets[targetIndex].inside)
  {
    dragEvent.SetAction(Dali::DragAndDrop::DragType::MOVE);
    dragEvent.SetPosition(cursor);
    mDropWindowTargets[targetIndex].callback(dragEvent);
  }
}

void DragAndDropTcoreWl::ProcessDragEventsForWindowTargets(void* event, DragEventBuilder& dragEvent, char** mimes, int mimesCount)
{
  tizen_core_wl_window_h eventWindow = nullptr;
  tizen_core_wl_event_data_base_get_window(static_cast<tizen_core_wl_event_data_base_h>(event), &eventWindow);

  for(std::size_t targetIndex = 0; targetIndex < mDropWindowTargets.size(); targetIndex++)
  {
    if(mDropWindowTargets[targetIndex].window != eventWindow)
    {
      continue;
    }
    TriggerDragEventForWindowTarget(static_cast<int>(targetIndex), event, mimes, mimesCount, dragEvent);
  }
}

bool DragAndDropTcoreWl::CalculateDragEvent(void* event)
{
  tizen_core_wl_data_offer_h offer = nullptr;
  if(tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event), &offer) != TIZEN_CORE_WL_ERROR_NONE || !offer)
  {
    return true;
  }

  MimeTypeList mimeTypeList(offer);
  if(!mimeTypeList)
  {
    DragEventBuilder dragEvent;
    ProcessDragEventsForTargets(event, dragEvent, nullptr, 0);
    ProcessDragEventsForWindowTargets(event, dragEvent, nullptr, 0);
    return true;
  }

  char** mimetypes = mimeTypeList.Get();
  int    types_num = mimeTypeList.Count();

  unsigned int mimeCount = static_cast<unsigned int>(types_num);
  if(mimeCount > MAX_MIME_SIZE)
  {
    mimeCount = MAX_MIME_SIZE;
  }
  const char* mimesPool[MAX_MIME_SIZE];
  for(unsigned int i = 0; i < mimeCount; ++i)
  {
    mimesPool[i] = mimetypes[i];
  }
  DragEventBuilder dragEvent;
  for(unsigned int index = 0; index < mimeCount; ++index)
  {
    dragEvent.AddMimeType(mimesPool[index]);
  }

  std::vector<char*> mimePtrs(static_cast<size_t>(types_num) + 1u);
  for(int i = 0; i < types_num; i++)
  {
    mimePtrs[i] = mimetypes[i];
  }
  mimePtrs[types_num] = nullptr;

  ProcessDragEventsForTargets(event, dragEvent, mimePtrs.data(), types_num);
  ProcessDragEventsForWindowTargets(event, dragEvent, mimePtrs.data(), types_num);
  return true;
}

bool DragAndDropTcoreWl::ProcessDropEventsForTargets(void* event, char** mimes, int mimesCount)
{
  auto*                      ev          = static_cast<tizen_core_wl_event_data_drop_h>(event);
  tizen_core_wl_window_h     eventWindow = nullptr;
  int                        x = 0, y = 0;
  tizen_core_wl_data_offer_h offer = nullptr;
  tizen_core_wl_event_data_base_get_window(static_cast<tizen_core_wl_event_data_base_h>(event), &eventWindow);
  tizen_core_wl_event_data_drop_get_position(ev, &x, &y);
  tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event), &offer);

  tizen_core_wl_display_h display = nullptr;
  if(!eventWindow || tizen_core_wl_window_get_display(eventWindow, &display) != TIZEN_CORE_WL_ERROR_NONE)
  {
    return false;
  }

  for(std::size_t i = 0; i < mDropTargets.size(); i++)
  {
    if(mDropTargets[i].parentWindow != eventWindow)
    {
      continue;
    }

    Vector2       position = mDropTargets[i].target.GetProperty<Vector2>(Dali::Actor::Property::SCREEN_POSITION);
    Vector2       size     = mDropTargets[i].target.GetProperty<Vector2>(Dali::Actor::Property::SIZE);
    Dali::Window  window   = Dali::Window::Get(mDropTargets[i].target);
    Dali::Vector2 cursor   = RecalculatePositionByOrientation(x, y, window);

    if(!IsIntersection(static_cast<int>(cursor.x), static_cast<int>(cursor.y), static_cast<int>(position.x), static_cast<int>(position.y), static_cast<int>(size.width), static_cast<int>(size.height)))
    {
      continue;
    }

    mTargetIndex = static_cast<int>(i);
    mPosition    = Dali::Vector2(position.x, position.y);

    for(int j = 0; j < mimesCount && mimes && mimes[j]; j++)
    {
      const char* availableType = mimes[j];
      if(!strcmp(mDropTargets[i].mimeType.c_str(), "*/*") || !strcmp(availableType, mDropTargets[i].mimeType.c_str()))
      {
        tizen_core_wl_data_receive(offer, const_cast<char*>(availableType));
        tizen_core_wl_display_flush(display);
        return true;
      }
    }
  }
  return false;
}

bool DragAndDropTcoreWl::ProcessDropEventsForWindowTargets(void* event, char** mimes, int mimesCount)
{
  auto*                      ev          = static_cast<tizen_core_wl_event_data_drop_h>(event);
  tizen_core_wl_window_h     eventWindow = nullptr;
  int                        x = 0, y = 0;
  tizen_core_wl_data_offer_h offer = nullptr;
  tizen_core_wl_event_data_base_get_window(static_cast<tizen_core_wl_event_data_base_h>(event), &eventWindow);
  tizen_core_wl_event_data_drop_get_position(ev, &x, &y);
  tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event), &offer);

  tizen_core_wl_display_h display = nullptr;
  if(!eventWindow || tizen_core_wl_window_get_display(eventWindow, &display) != TIZEN_CORE_WL_ERROR_NONE)
  {
    return false;
  }

  for(std::size_t i = 0; i < mDropWindowTargets.size(); i++)
  {
    if(mDropWindowTargets[i].window != eventWindow)
    {
      continue;
    }

    Dali::Window  window       = mDropWindowTargets[i].target;
    auto          positionSize = window.GetPositionSize();
    Dali::Vector2 cursor       = RecalculatePositionByOrientation(x, y, window);
    if(!IsIntersection(
         static_cast<int>(cursor.x) + positionSize.x, static_cast<int>(cursor.y) + positionSize.y,
         positionSize.x, positionSize.y, positionSize.width, positionSize.height))
    {
      continue;
    }

    mWindowTargetIndex = static_cast<int>(i);
    mWindowPosition    = Dali::Vector2(static_cast<float>(positionSize.x), static_cast<float>(positionSize.y));

    for(int j = 0; j < mimesCount && mimes && mimes[j]; j++)
    {
      const char* availableType = mimes[j];
      if(!strcmp(mDropWindowTargets[i].mimeType.c_str(), "*/*") || !strcmp(availableType, mDropWindowTargets[i].mimeType.c_str()))
      {
        tizen_core_wl_data_receive(offer, const_cast<char*>(availableType));
        tizen_core_wl_display_flush(display);
        return true;
      }
    }
  }
  return false;
}

bool DragAndDropTcoreWl::CalculateViewRegion(void* event)
{
  mTargetIndex       = -1;
  mWindowTargetIndex = -1;

  tizen_core_wl_data_offer_h offer = nullptr;
  tizen_core_wl_event_data_base_get_offer(static_cast<tizen_core_wl_event_data_base_h>(event), &offer);
  if(!offer)
  {
    return false;
  }

  MimeTypeList mimeTypeList(offer);
  if(!mimeTypeList)
  {
    return false;
  }

  char** mimetypes = mimeTypeList.Get();
  int    types_num = mimeTypeList.Count();

  bool ok = ProcessDropEventsForTargets(event, mimetypes, types_num) || ProcessDropEventsForWindowTargets(event, mimetypes, types_num);
  return ok;
}

void DragAndDropTcoreWl::DropTargetSceneOn(Dali::Actor target)
{
  target.SceneConnectedSignal().Disconnect(this, &DragAndDropTcoreWl::DropTargetSceneOn);
  for(auto iter = mDropTargets.begin(), iterEnd = mDropTargets.end(); iter != iterEnd; iter++)
  {
    if((*iter).target == target)
    {
      auto                   window       = Dali::Window::Get(target);
      tizen_core_wl_window_h parentWindow = GetWindowFromNativeHandle(window.GetNativeHandle());
      if(parentWindow)
      {
        (*iter).parentWindow = parentWindow;
      }
      break;
    }
  }
}

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE
