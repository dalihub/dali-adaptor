#ifndef DALI_WIDGET_CONTROLLER_TIZEN_H
#define DALI_WIDGET_CONTROLLER_TIZEN_H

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
#include <dali/public-api/signals/connection-tracker.h>

// Suppress warnings from widget base headers which are not part of Dali codebase
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnon-virtual-dtor"
#ifdef USE_TCORE_BACKEND
#include <widget_base.hh>
#else
#include <widget_base.h>
#endif
#pragma GCC diagnostic pop

// INTERNAL INCLUDES
#include <dali/devel-api/adaptor-framework/widget-impl.h>
#include <dali/internal/system/common/widget-controller.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{

#ifdef USE_TCORE_BACKEND
using WidgetInstanceHandle = tizen_cpp::WidgetContext*;
#else
using WidgetInstanceHandle = widget_base_instance_h;
#endif

/**
 * @brief Holds the Implementation for the internal WidgetImpl class
 */
class WidgetImplTizen : public Widget::Impl
{
public:
  /**
   * Constructor
   */
  WidgetImplTizen(WidgetInstanceHandle instanceHandle);

  /**
   * Destructor
   */
  ~WidgetImplTizen() override;

public:
  /**
   * Set content information to widget framework
   */
  void SetContentInfo(const std::string& contentInfo) override;

  /**
   * Check Widget is using key
   */
  bool IsKeyEventUsing() const override;

  /**
   * Set the flag that widget is using keyEvent
   */
  void SetUsingKeyEvent(bool flag) override;

  /**
   * Set the Information of widget
   */
  void SetInformation(Dali::Window window, const std::string& widgetId) override;

  /**
   * Get the window
   */
  Dali::Window GetWindow() const override;

  /**
   * Get the widget id
   */
  std::string GetWidgetId() const override;

private:
  WidgetInstanceHandle mInstanceHandle;
  Dali::Window         mWindow;
  std::string          mWidgetId;
  bool                 mUsingKeyEvent;
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_WIDGET_CONTROLLER_TIZEN_H
