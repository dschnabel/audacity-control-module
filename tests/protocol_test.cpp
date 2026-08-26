#include "Protocol.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace RemoteControl;

static int failures = 0;

static void Check(bool condition, const std::string &what)
{
   std::printf("%s  %s\n", condition ? "ok  " : "FAIL", what.c_str());
   if (!condition) ++failures;
}

int main()
{
   // --- parsing ------------------------------------------------------------
   {
      const auto r = ParseRequest(R"({"id":1,"cmd":"start_recording"})");
      Check(r.valid && r.hasId && r.id == 1 && r.cmd == "start_recording",
            "parses a well-formed request");
   }
   {
      const auto r = ParseRequest(R"({"cmd":"stop"})");
      Check(r.valid && !r.hasId && r.id == 0 && r.cmd == "stop",
            "id is optional and defaults to 0");
   }
   {
      const auto r = ParseRequest(R"({"id":7,"cmd":"x")");
      Check(!r.valid && r.error == "malformed JSON", "rejects truncated JSON");
   }
   {
      const auto r = ParseRequest("[1,2,3]");
      Check(!r.valid && r.error == "expected a JSON object", "rejects non-objects");
   }
   {
      const auto r = ParseRequest(R"({"id":1})");
      Check(!r.valid && r.error == "missing \"cmd\"", "requires cmd");
   }
   {
      const auto r = ParseRequest(R"({"id":1,"cmd":5})");
      Check(!r.valid && r.error == "\"cmd\" must be a string", "cmd must be a string");
   }
   {
      const auto r = ParseRequest(R"({"id":"nope","cmd":"stop"})");
      Check(!r.valid && r.error == "\"id\" must be an integer", "id must be an integer");
   }
   {
      const auto r = ParseRequest(R"({"id":4294967296,"cmd":"stop"})");
      Check(r.valid && r.id == 4294967296LL, "id survives beyond 32 bits");
   }
   {
      const auto r = ParseRequest("");
      Check(!r.valid, "empty line is rejected, not crashed on");
   }

   // --- encoding -----------------------------------------------------------
   Check(MakeHello("3.7.8", "0.1.0") ==
            R"({"event":"hello","protocol":1,"audacity":"3.7.8","module":"0.1.0"})",
         "hello matches PROTOCOL.md");
   Check(MakeOk(2) == R"({"id":2,"ok":true})", "ok matches PROTOCOL.md");
   Check(MakeStatusReply(3, Status{ true, false, false }) ==
            R"({"id":3,"ok":true,"recording":true,"playing":false,"paused":false})",
         "status reply matches PROTOCOL.md");
   Check(MakeTransportEvent(Status{ true, false, false }) ==
            R"({"event":"transport","recording":true,"playing":false,"paused":false})",
         "transport event matches PROTOCOL.md");
   Check(MakeError(1, "already recording") ==
            R"({"id":1,"ok":false,"error":"already recording"})",
         "error matches PROTOCOL.md");

   // Error text is attacker-influenced (it echoes the verb), so it must be
   // escaped rather than concatenated blindly -- a raw quote would otherwise
   // let a client forge a second field.
   Check(MakeError(1, "unknown command: \"a\nb\"") ==
            R"({"id":1,"ok":false,"error":"unknown command: \"a\nb\""})",
         "error text is JSON-escaped");

   // --- round trip ---------------------------------------------------------
   {
      const auto r = ParseRequest(MakeError(9, "x\"y"));
      Check(r.error == "missing \"cmd\"", "encoder output re-parses cleanly");
   }

   // --- Status equality drives event suppression ---------------------------
   Check(Status{ true, false, true } == Status{ true, false, true },
         "identical snapshots compare equal");
   Check(Status{ true, false, false } != Status{ true, false, true },
         "a paused change is a real transition");

   std::printf("\n%s\n", failures ? "FAILURES" : "all passed");
   return failures ? 1 : 0;
}
