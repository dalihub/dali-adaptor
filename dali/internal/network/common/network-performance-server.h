#ifndef DALI_INTERNAL_ADAPTOR_NETWORK_PERFORMANCE_SERVER_H
#define DALI_INTERNAL_ADAPTOR_NETWORK_PERFORMANCE_SERVER_H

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
#include <dali/devel-api/threading/conditional-wait.h>
#include <dali/public-api/common/dali-vector.h>
#include <pthread.h>

// INTERNAL INCLUDES
#include <dali/extension-api/adaptor-framework/event-thread-callback.h>
#include <dali/internal/adaptor/common/adaptor-internal-services.h>
#include <dali/internal/network/common/network-performance-client.h>
#include <dali/internal/system/common/environment-options.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
class SocketInterface;
class PerformanceMarker;

/**
 *  @brief  The class listens for incoming connections on a dedicated thread.
 *
 *  When a new connection is established a client thread is spawned to
 *  handle that connection, along with a NetworkPerformanceClient object.
 *  The NetworkPerformanceClient object performs processing of incoming
 *  commands and holds the per-client state information for performance monitoring.
 *
 *  Server->Start()
 *  - Open socket
 *  - Spawns a thread to listen for incoming connections
 *  <---- New connection
 *  - Spawns a client thread to communicate with new client
 *
 *  Server->Stop()
 *  - Stops listening thread
 *  - Stops all client threads
 */
class NetworkPerformanceServer : public ClientSendDataInterface
{
public:
  /**
   * @brief Constructor
   * @param[in] adaptorServices adaptor internal services
   * @param[in] logOptions log options
   */
  NetworkPerformanceServer(AdaptorInternalServices& adaptorServices, const EnvironmentOptions& logOptions);

  /**
   * @brief Start the server, to be called form Dali main thread
   * @pre Can only be called form Dali main thread
   */
  void Start();

  /**
   * @brief Stop the server
   * @pre Can only be called form Dali main thread
   */
  void Stop();

  /**
   * @return true if the server is running
   */
  bool IsRunning() const;

  /**
   * @brief Transmit a marker to any clients are listening for this marker.
   * @param[in] marker performance marker
   * @param[in] description marker description
   * @pre Can be called from any thread
   *
   */
  void TransmitMarker(const PerformanceMarker& marker, const char* const description);

  /**
   * Destructor
   */
  ~NetworkPerformanceServer();

protected: // ClientSendDataInterface
  /**
   * @copydoc ClientSendDataInterface::TriggerMainThreadAutomation()
   */
  void TriggerMainThreadAutomation(CallbackBase* callback) override;

  /**
   * @copydoc ClientSendDataInterface::ClientSendDataInterface()
   */
  void SendData(const char* const data, unsigned int bufferSizeInBytes, unsigned int clientId) override;

  void AutomationCallback();

private:
  /**
   * Helper for the thread calling the entry function.
   * @param[in] This A pointer to the current RenderThread object
   */
  static void* ConnectionListenerFunc(void* This)
  {
    (static_cast<NetworkPerformanceServer*>(This))->ConnectionListener();
    return NULL;
  }

  /**
   * Helper for the thread calling the entry function.
   * @param[in] This A pointer to the current RenderThread object
   */
  static void* ClientThreadFunc(void* data);

  /**
   * @brief Client thread function
   * @param client network client object
   */
  void ClientThread(NetworkPerformanceClient* client);

  /**
   * @brief Stop all client threads and wait until they have finished accessing the server
   */
  void StopClients();

  /**
   * @brief Waits for new connections to be made
   */
  void ConnectionListener();

  /**
   * @brief Add a new client to the client list
   * @param clientSocket client socket
   * @return client
   */
  NetworkPerformanceClient* AddClient(SocketInterface* clientSocket);

  /**
   * @brief Delete a client from the client list
   * @param client  network client
   */
  void DeleteClient(NetworkPerformanceClient* client);

  NetworkPerformanceServer(const NetworkPerformanceServer&);            ///< undefined copy constructor
  NetworkPerformanceServer& operator=(const NetworkPerformanceServer&); ///< undefined assignment operator

  SocketFactoryInterface&                               mSocketFactory;  ///< used to create sockets
  std::unique_ptr<Dali::Extension::EventThreadCallback> mTrigger;        ///< For waking up main thread
  CallbackBase*                                         mClientCallback; ///< Wrong thread callback!

  const EnvironmentOptions&               mLogOptions;           ///< log options
  Dali::Vector<NetworkPerformanceClient*> mClients;              ///< list of connected clients
  pthread_t                               mServerThread;         ///< thread that listens for new connections
  SocketInterface*                        mListeningSocket;      ///< socket used to listen for new connections
  Dali::ConditionalWait                   mClientListWait;       ///< protects mClients, notified when a client is deleted
  unsigned int                            mClientUniqueId;       ///< increments for every client connection
  volatile unsigned int                   mClientCount;          ///< client count
  bool                                    mLogFunctionInstalled; ///< whether the log function is installed
};

} // namespace Adaptor

} // namespace Internal

} //namespace DALI_NAMESPACE

#endif //DALI_INTERNAL_ADAPTOR_NETWORK_PERFORMANCE_SERVER_H
