/**********************************************************************

  mod-remote-control

  @file TcpServer.h
  @brief Loopback-only TCP listener speaking newline-delimited JSON.

  Winsock2 directly rather than wxSocketServer: Audacity builds a custom
  wxWidgets (wxwidgets/3.1.3.9-audacity) with several components disabled,
  so wxNet availability is not guaranteed. This module is Windows-only,
  which makes raw Winsock the simpler, dependency-free choice.

  Socket I/O runs on worker threads. Anything that touches Audacity must be
  marshalled to the GUI thread by the LineHandler -- see CommandHandler.

**********************************************************************/

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace RemoteControl {

class TcpServer final
{
public:
   //! Deliberately not `SOCKET`, to keep <winsock2.h> out of this header.
   using SocketHandle = std::uintptr_t;
   static constexpr SocketHandle kInvalidSocket = ~SocketHandle(0);

   //! Longest accepted request line. A client that sends more without a
   //! newline is dropped rather than allowed to grow our buffer without bound.
   static constexpr std::size_t kMaxLineBytes = 64 * 1024;

   //! Reply sink handed to the LineHandler. Callable from any thread, and a
   //! no-op once the client has gone away.
   using Reply = std::function<void(std::string)>;

   //! Invoked on a socket worker thread for each complete line received.
   using LineHandler = std::function<void(const std::string &line, Reply reply)>;

   TcpServer() = default;
   ~TcpServer();

   TcpServer(const TcpServer &) = delete;
   TcpServer &operator=(const TcpServer &) = delete;

   /*!
    Bind 127.0.0.1:port and start accepting.

    @param greeting sent unsolicited to each client on connect.
    @return false if Winsock or the bind failed; `error` then explains.
    */
   bool Start(unsigned short port, std::string greeting, LineHandler handler);

   //! Idempotent. Joins every worker thread before returning.
   void Stop();

   bool IsRunning() const { return mRunning; }

   //! Why Start() failed, for logging.
   const std::string &LastError() const { return mLastError; }

   //! Send one line to every connected client. Safe from any thread.
   void Broadcast(const std::string &message);

private:
   class Connection;

   void AcceptLoop();
   void ReadLoop(std::shared_ptr<Connection> connection);
   //! Join and drop connections whose reader has finished.
   void ReapFinished();

   SocketHandle mListener { kInvalidSocket };
   std::thread mAcceptThread;
   std::atomic<bool> mStopping { false };
   std::atomic<bool> mRunning { false };
   bool mWinsockReady { false };
   std::string mGreeting;
   std::string mLastError;
   LineHandler mHandler;

   mutable std::mutex mConnectionsMutex;
   std::vector<std::shared_ptr<Connection>> mConnections;
};

} // namespace RemoteControl
