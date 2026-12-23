#pragma once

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

#include <dali/public-api/common/dali-namespace.h>
#include <dali/public-api/object/property-map.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace DALI_NAMESPACE
{
class WebEnginePlugin;

/**
 * Optional asynchronous request contract. Native access is serialized against
 * invalidation. Immutable metadata remains available after response completion.
 * A final shared request release abandons pending work using a backend response.
 * The request can be used, and its shared pointer copied and released, on any
 * thread, so a worker thread can respond after the interception callback returns.
 * Ignore() succeeds only on the interception callback's thread while that callback runs.
 * GetBody() and GetBodySize() return data only on the interception callback's thread
 * while that callback runs. The body pointer is valid until the callback returns.
 */
class WebEngineAsyncRequest
{
public:
  virtual ~WebEngineAsyncRequest() = default;
  virtual uint64_t GetRequestId() const = 0;
  virtual uint32_t GetWebViewId() const = 0;
  virtual std::string GetUrl() const = 0;
  virtual std::string GetMethod() const = 0;
  virtual Property::Map GetHeaders() const = 0;
  virtual bool Ignore() = 0;
  virtual bool SetResponseStatus(int32_t code, const std::string& text) = 0;
  virtual bool AddResponseHeader(const std::string& name, const std::string& value) = 0;
  virtual bool AddResponseHeaders(const Property::Map& headers) = 0;
  virtual bool SetResponse(const std::string& headers, const uint8_t* body, uint32_t length) = 0;
  virtual bool SetResponseBody(const uint8_t* body, uint32_t length) = 0;
  virtual bool WriteResponseChunk(const uint8_t* body, uint32_t length) = 0;
  virtual const uint8_t* GetBody() const = 0;
  virtual uint32_t GetBodySize() const = 0;
};
using WebEngineAsyncRequestPtr = std::shared_ptr<WebEngineAsyncRequest>;

/**
 * Optional context interface. Discover with dynamic_cast from WebEngineContext.
 * UI-side handler replacement drains admitted invocations. Register outside
 * callbacks of this context. Native invalidation stays installed independently.
 * Backends without a proven lifetime contract return false from registration.
 */
class WebEngineAsyncRequestContext
{
public:
  using InterceptedCallback = std::function<void(WebEngineAsyncRequestPtr)>;
  using CancelledCallback = std::function<void(uint64_t, uint32_t, const std::string&, const std::string&, const Property::Map&)>;
  virtual ~WebEngineAsyncRequestContext() = default;
  /** The callback is invoked on the engine IO thread, not on the DALi event thread. */
  virtual bool SetRequestInterceptedCallback(InterceptedCallback callback) = 0;
  /** The callback is invoked on the engine IO thread, not on the DALi event thread. */
  virtual bool SetRequestCancelledCallback(CancelledCallback callback) = 0;
  virtual void SetRequestOrigin(WebEnginePlugin* plugin, uint32_t id) = 0;
};
} // namespace DALI_NAMESPACE
