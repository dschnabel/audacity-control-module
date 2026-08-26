/**********************************************************************

  mod-remote-control

  @file CommandHandler.h
  @brief Maps request verbs onto Audacity transport actions.

  Requests arrive on socket worker threads. Everything here that touches
  Audacity is marshalled onto the GUI thread with BasicUI::CallAfter first;
  ProjectAudioManager is not thread-safe.

**********************************************************************/

#pragma once

#include "Protocol.h"
#include "TcpServer.h"

#include <string>

class AudacityProject;

namespace RemoteControl {

class TransportState;

class CommandHandler final
{
public:
   explicit CommandHandler(TransportState &state)
      : mState { state }
   {}

   CommandHandler(const CommandHandler &) = delete;
   CommandHandler &operator=(const CommandHandler &) = delete;

   //! Entry point for TcpServer. Any thread.
   void Handle(const std::string &line, TcpServer::Reply reply);

private:
   //! GUI thread only.
   void Dispatch(const Request &request, const TcpServer::Reply &reply) const;

   TransportState &mState;
};

} // namespace RemoteControl
