/**********************************************************************

  mod-remote-control

  @file TcpServer.cpp

**********************************************************************/

// winsock2.h must precede any windows.h that other headers might pull in.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include "TcpServer.h"

#include <utility>

namespace RemoteControl {

namespace {

//! How long a blocked accept/recv waits before re-checking the stop flag.
constexpr long kPollIntervalMicroseconds = 200 * 1000;

//! A client that stops draining its socket must not wedge a worker thread.
constexpr int kSendTimeoutMilliseconds = 5000;

SOCKET AsSocket(TcpServer::SocketHandle handle)
{
   return static_cast<SOCKET>(handle);
}

//! Block until `socket` is readable, the timeout expires, or it errors.
//! @return 1 readable, 0 timed out, -1 error
int WaitReadable(SOCKET socket)
{
   fd_set readable;
   FD_ZERO(&readable);
   FD_SET(socket, &readable);

   timeval timeout {};
   timeout.tv_sec = 0;
   timeout.tv_usec = kPollIntervalMicroseconds;

   const auto result = ::select(0, &readable, nullptr, nullptr, &timeout);
   if (result == SOCKET_ERROR)
      return -1;
   return result > 0 ? 1 : 0;
}

} // namespace

// ----------------------------------------------------------------------------
// Connection
// ----------------------------------------------------------------------------

class TcpServer::Connection final
{
public:
   explicit Connection(SOCKET socket)
      : mSocket { socket }
   {}

   ~Connection() { Close(); }

   Connection(const Connection &) = delete;
   Connection &operator=(const Connection &) = delete;

   SOCKET Get() const { return mSocket; }

   bool Closed() const { return mClosed.load(std::memory_order_acquire); }

   //! Append a newline and write the whole thing. Serialised so that a
   //! broadcast can never interleave with a command reply mid-line.
   void Send(const std::string &message)
   {
      if (Closed())
         return;

      std::string line = message;
      line += '\n';

      std::lock_guard<std::mutex> guard { mSendMutex };
      if (Closed())
         return;

      std::size_t sent = 0;
      while (sent < line.size()) {
         const auto written = ::send(
            mSocket, line.data() + sent,
            static_cast<int>(line.size() - sent), 0);
         if (written == SOCKET_ERROR || written == 0) {
            // Includes SO_SNDTIMEO expiry: treat a client that will not read
            // as gone rather than blocking this thread indefinitely.
            Close();
            return;
         }
         sent += static_cast<std::size_t>(written);
      }
   }

   void Close()
   {
      if (mClosed.exchange(true, std::memory_order_acq_rel))
         return;
      ::shutdown(mSocket, SD_BOTH);
      ::closesocket(mSocket);
   }

   std::thread mThread;
   std::atomic<bool> mFinished { false };

private:
   SOCKET mSocket;
   std::mutex mSendMutex;
   std::atomic<bool> mClosed { false };
};

// ----------------------------------------------------------------------------
// TcpServer
// ----------------------------------------------------------------------------

TcpServer::~TcpServer()
{
   Stop();
}

bool TcpServer::Start(
   unsigned short port, std::string greeting, LineHandler handler)
{
   if (mRunning)
      return true;

   mLastError.clear();
   mStopping = false;
   mGreeting = std::move(greeting);
   mHandler = std::move(handler);

   WSADATA data {};
   if (const auto result = ::WSAStartup(MAKEWORD(2, 2), &data); result != 0) {
      mLastError = "WSAStartup failed with error " + std::to_string(result);
      return false;
   }
   mWinsockReady = true;

   const auto listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
   if (listener == INVALID_SOCKET) {
      mLastError =
         "socket() failed with error " + std::to_string(::WSAGetLastError());
      Stop();
      return false;
   }

   // Deliberately NOT SO_REUSEADDR: on Windows that would let another process
   // bind the same port and hijack the connection.
   BOOL exclusive = TRUE;
   ::setsockopt(
      listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
      reinterpret_cast<const char *>(&exclusive), sizeof(exclusive));

   sockaddr_in address {};
   address.sin_family = AF_INET;
   address.sin_port = ::htons(port);
   // Loopback only. Never INADDR_ANY -- this interface can start a recording.
   address.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);

   if (::bind(
          listener, reinterpret_cast<const sockaddr *>(&address),
          sizeof(address)) == SOCKET_ERROR) {
      mLastError = "bind to 127.0.0.1:" + std::to_string(port) +
         " failed with error " + std::to_string(::WSAGetLastError());
      ::closesocket(listener);
      Stop();
      return false;
   }

   if (::listen(listener, SOMAXCONN) == SOCKET_ERROR) {
      mLastError =
         "listen() failed with error " + std::to_string(::WSAGetLastError());
      ::closesocket(listener);
      Stop();
      return false;
   }

   mListener = static_cast<SocketHandle>(listener);
   mRunning = true;
   mAcceptThread = std::thread([this]{ AcceptLoop(); });

   return true;
}

void TcpServer::Stop()
{
   mStopping = true;

   if (mAcceptThread.joinable())
      mAcceptThread.join();

   if (mListener != kInvalidSocket) {
      ::closesocket(AsSocket(mListener));
      mListener = kInvalidSocket;
   }

   // Close first so every reader wakes, then join them all.
   std::vector<std::shared_ptr<Connection>> connections;
   {
      std::lock_guard<std::mutex> guard { mConnectionsMutex };
      connections.swap(mConnections);
   }
   for (const auto &connection : connections)
      connection->Close();
   for (const auto &connection : connections)
      if (connection->mThread.joinable())
         connection->mThread.join();

   if (mWinsockReady) {
      ::WSACleanup();
      mWinsockReady = false;
   }

   mHandler = {};
   mRunning = false;
}

void TcpServer::Broadcast(const std::string &message)
{
   std::vector<std::shared_ptr<Connection>> connections;
   {
      std::lock_guard<std::mutex> guard { mConnectionsMutex };
      connections = mConnections;
   }
   for (const auto &connection : connections)
      connection->Send(message);
}

void TcpServer::ReapFinished()
{
   std::vector<std::shared_ptr<Connection>> finished;
   {
      std::lock_guard<std::mutex> guard { mConnectionsMutex };
      for (auto it = mConnections.begin(); it != mConnections.end();) {
         if ((*it)->mFinished.load(std::memory_order_acquire)) {
            finished.push_back(std::move(*it));
            it = mConnections.erase(it);
         }
         else
            ++it;
      }
   }
   for (const auto &connection : finished)
      if (connection->mThread.joinable())
         connection->mThread.join();
}

void TcpServer::AcceptLoop()
{
   const auto listener = AsSocket(mListener);

   while (!mStopping) {
      ReapFinished();

      const auto ready = WaitReadable(listener);
      if (ready < 0)
         break;
      if (ready == 0)
         continue;

      const auto accepted = ::accept(listener, nullptr, nullptr);
      if (accepted == INVALID_SOCKET) {
         if (mStopping)
            break;
         continue;
      }

      DWORD sendTimeout = kSendTimeoutMilliseconds;
      ::setsockopt(
         accepted, SOL_SOCKET, SO_SNDTIMEO,
         reinterpret_cast<const char *>(&sendTimeout), sizeof(sendTimeout));

      auto connection = std::make_shared<Connection>(accepted);
      {
         std::lock_guard<std::mutex> guard { mConnectionsMutex };
         mConnections.push_back(connection);
      }

      connection->mThread =
         std::thread([this, connection]{ ReadLoop(connection); });
   }
}

void TcpServer::ReadLoop(std::shared_ptr<Connection> connection)
{
   if (!mGreeting.empty())
      connection->Send(mGreeting);

   // Held by the reply sink, so a reply arriving after the client disconnects
   // finds a closed Connection rather than a dangling one.
   std::weak_ptr<Connection> weakConnection { connection };
   auto reply = [weakConnection](std::string message) {
      if (const auto locked = weakConnection.lock())
         locked->Send(message);
   };

   const auto socket = connection->Get();
   std::string pending;
   char buffer[4096];

   while (!mStopping && !connection->Closed()) {
      const auto ready = WaitReadable(socket);
      if (ready < 0)
         break;
      if (ready == 0)
         continue;

      const auto received = ::recv(socket, buffer, sizeof(buffer), 0);
      if (received <= 0)
         break; // orderly close, or the peer went away

      pending.append(buffer, static_cast<std::size_t>(received));

      for (auto newline = pending.find('\n'); newline != std::string::npos;
           newline = pending.find('\n')) {
         auto line = pending.substr(0, newline);
         pending.erase(0, newline + 1);

         // Tolerate CRLF from telnet-style clients.
         if (!line.empty() && line.back() == '\r')
            line.pop_back();
         if (line.empty())
            continue;

         if (mHandler)
            mHandler(line, reply);
      }

      // Checked only on the leftover tail: a burst of many short lines is
      // legitimate, a single unterminated line of this size is not.
      if (pending.size() > kMaxLineBytes) {
         connection->Send(
            R"({"id":0,"ok":false,"error":"request line too long"})");
         break;
      }
   }

   connection->Close();
   connection->mFinished.store(true, std::memory_order_release);
}

} // namespace RemoteControl
