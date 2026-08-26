/**********************************************************************

  mod-remote-control

  @file Protocol.h
  @brief Wire format: newline-delimited JSON over a loopback TCP socket.

  See PROTOCOL.md for the normative description.

**********************************************************************/

#pragma once

#include <string>

namespace RemoteControl {

//! A snapshot of Audacity's transport state.
struct Status final
{
   bool recording { false };
   bool playing   { false };
   bool paused    { false };

   friend bool operator==(const Status &a, const Status &b)
   {
      return a.recording == b.recording
         && a.playing == b.playing
         && a.paused == b.paused;
   }
   friend bool operator!=(const Status &a, const Status &b) { return !(a == b); }
};

//! One decoded request line.
struct Request final
{
   //! Client-chosen correlation id. Echoed back on the reply.
   long long id { 0 };
   //! Whether the client supplied an id at all (absent is legal; we echo 0).
   bool hasId { false };
   //! The command verb, e.g. "start_recording".
   std::string cmd;
   //! False when the line was not usable; `error` then says why.
   bool valid { false };
   std::string error;
};

//! Decode one line. Never throws; malformed input yields `valid == false`.
Request ParseRequest(const std::string &line);

//! Greeting sent unsolicited to every client on connect.
std::string MakeHello(
   const std::string &audacityVersion, const std::string &moduleVersion);

//! `{"id":N,"ok":true}`
std::string MakeOk(long long id);

//! `{"id":N,"ok":true,"recording":...,"playing":...,"paused":...}`
std::string MakeStatusReply(long long id, const Status &status);

//! `{"id":N,"ok":false,"error":"..."}`
std::string MakeError(long long id, const std::string &message);

//! `{"event":"transport","recording":...,"playing":...,"paused":...}`
std::string MakeTransportEvent(const Status &status);

} // namespace RemoteControl
