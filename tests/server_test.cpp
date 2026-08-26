// Exercises TcpServer's framing, reply routing, broadcast and shutdown on
// Linux via the winshim. Windows-specific socket behaviour is NOT covered.
#include "TcpServer.h"
#include "Protocol.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace RemoteControl;

static int failures = 0;
static void Check(bool ok, const char *what)
{
   std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok) ++failures;
}

namespace {

constexpr unsigned short kPort = 47311;

class Client final
{
public:
   bool Connect()
   {
      mFd = ::socket(AF_INET, SOCK_STREAM, 0);
      sockaddr_in address {};
      address.sin_family = AF_INET;
      address.sin_port = ::htons(kPort);
      address.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
      return ::connect(mFd, reinterpret_cast<sockaddr *>(&address),
                       sizeof(address)) == 0;
   }
   ~Client() { if (mFd >= 0) ::close(mFd); }

   void Send(const std::string &raw)
   {
      ::send(mFd, raw.data(), raw.size(), 0);
   }

   //! Read one \n-terminated line, or "" on timeout.
   std::string ReadLine()
   {
      const auto deadline =
         std::chrono::steady_clock::now() + std::chrono::seconds(3);
      for (;;) {
         if (const auto at = mBuffer.find('\n'); at != std::string::npos) {
            auto line = mBuffer.substr(0, at);
            mBuffer.erase(0, at + 1);
            return line;
         }
         if (std::chrono::steady_clock::now() > deadline)
            return {};

         timeval timeout { 0, 100 * 1000 };
         fd_set readable;
         FD_ZERO(&readable);
         FD_SET(mFd, &readable);
         if (::select(mFd + 1, &readable, nullptr, nullptr, &timeout) <= 0)
            continue;

         char chunk[1024];
         const auto n = ::recv(mFd, chunk, sizeof(chunk), 0);
         if (n <= 0)
            return {};
         mBuffer.append(chunk, static_cast<std::size_t>(n));
      }
   }

private:
   int mFd { -1 };
   std::string mBuffer;
};

} // namespace

int main()
{
   TcpServer server;
   std::atomic<int> handled { 0 };

   const auto greeting = MakeHello("3.7.8", "0.1.0");
   const auto started = server.Start(
      kPort, greeting,
      [&handled](const std::string &line, TcpServer::Reply reply){
         ++handled;
         const auto request = ParseRequest(line);
         if (!request.valid)
            reply(MakeError(request.id, request.error));
         else if (request.cmd == "get_status")
            reply(MakeStatusReply(request.id, Status{ true, false, false }));
         else
            reply(MakeOk(request.id));
      });

   Check(started, "server binds 127.0.0.1 and starts");
   if (!started) {
      std::printf("  %s\n", server.LastError().c_str());
      return 1;
   }

   {
      Client client;
      Check(client.Connect(), "client connects");
      Check(client.ReadLine() == greeting, "greeting arrives unsolicited");

      client.Send("{\"id\":1,\"cmd\":\"get_status\"}\n");
      Check(client.ReadLine() ==
               R"({"id":1,"ok":true,"recording":true,"playing":false,"paused":false})",
            "request gets its reply");

      // Pipelined in one write, with CRLF and a stray blank line.
      client.Send("{\"id\":2,\"cmd\":\"stop\"}\r\n\r\n{\"id\":3,\"cmd\":\"stop\"}\n");
      Check(client.ReadLine() == R"({"id":2,"ok":true})", "CRLF line accepted");
      Check(client.ReadLine() == R"({"id":3,"ok":true})",
            "several lines in one packet are split, blank line ignored");

      // Split one request across two writes.
      client.Send("{\"id\":4,\"cm");
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      client.Send("d\":\"stop\"}\n");
      Check(client.ReadLine() == R"({"id":4,"ok":true})",
            "request split across packets is reassembled");

      client.Send("not json\n");
      Check(client.ReadLine() == R"({"id":0,"ok":false,"error":"malformed JSON"})",
            "malformed line is reported, connection survives");

      client.Send("{\"id\":5,\"cmd\":\"stop\"}\n");
      Check(client.ReadLine() == R"({"id":5,"ok":true})",
            "connection still usable after a bad line");
   }

   // --- broadcast to several clients ---------------------------------------
   {
      Client a, b;
      Check(a.Connect() && b.Connect(), "two clients connect");
      a.ReadLine();
      b.ReadLine();

      const auto event = MakeTransportEvent(Status{ true, false, false });
      server.Broadcast(event);
      Check(a.ReadLine() == event, "client A receives the broadcast");
      Check(b.ReadLine() == event, "client B receives the broadcast");
   }

   // A disconnected client must not wedge or crash a later broadcast.
   std::this_thread::sleep_for(std::chrono::milliseconds(200));
   server.Broadcast(MakeTransportEvent(Status{ false, false, false }));
   Check(true, "broadcast after every client left does not hang or crash");

   // --- oversize line ------------------------------------------------------
   {
      Client client;
      Check(client.Connect(), "client connects for the oversize test");
      client.ReadLine();
      const std::string flood(TcpServer::kMaxLineBytes + 1024, 'x');
      client.Send(flood);
      Check(client.ReadLine() ==
               R"({"id":0,"ok":false,"error":"request line too long"})",
            "unterminated oversize line is refused");
   }

   Check(handled > 0, "handler ran");

   server.Stop();
   Check(!server.IsRunning(), "Stop() joins cleanly");

   // Rebinding proves the listener socket was really released.
   const auto restarted = server.Start(
      kPort, greeting,
      [](const std::string &, TcpServer::Reply reply){ reply(MakeOk(0)); });
   Check(restarted, "port is free again after Stop()");
   server.Stop();

   std::printf("\n%s\n", failures ? "FAILURES" : "all passed");
   return failures ? 1 : 0;
}
