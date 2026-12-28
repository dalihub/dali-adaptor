#ifndef DALI_INTERNAL_ADAPTOR_KERNEL_TRACE_H
#define DALI_INTERNAL_ADAPTOR_KERNEL_TRACE_H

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

#include <dali/internal/network/common/trace-interface.h>
#include <dali/public-api/common/dali-namespace.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
/**
 * Concrete Kernel Tracing Interface.
 * Used to log trace messages to the kernel using ftrace.
 *
 */
class KernelTrace : public TraceInterface
{
public:
  /**
   * Constructor
   */
  KernelTrace();

  /**
   * Destructor
   */
  ~KernelTrace() override;

  KernelTrace(const KernelTrace&)            = delete; ///< Deleted copy constructor.
  KernelTrace& operator=(const KernelTrace&) = delete; ///< Deleted copy assignment operator.

  /**
   * @copydoc KernelTracerInterface::KernelTrace()
   */
  void Trace(const PerformanceMarker& marker, const std::string& traceMessage) override;

private:
  int  mFileDescriptor;
  bool mLoggedError : 1;
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_ADAPTOR_KERNEL_TRACE_H
