/**********************************************************************

  mod-remote-control

  @file CommandHandler.cpp

**********************************************************************/

#include "CommandHandler.h"
#include "TransportState.h"

#include <memory>

#include "ActiveProject.h"
#include "AudioIO.h"
#include "BasicUI.h"
#include "Project.h"
#include "ProjectAudioManager.h"

namespace RemoteControl {

namespace {

/*!
 The project a transport command should act on.

 While a stream is running, the project that owns it is the only one allowed
 to stop it -- ProjectAudioManager::Stop() silently returns unless
 CanStopAudioStream() holds. Targeting the focused project instead would make
 `stop` do nothing whenever a second project window has focus.
 */
std::shared_ptr<AudacityProject> TransportProject()
{
   if (const auto pAudioIO = AudioIO::Get())
      if (auto pOwner = pAudioIO->GetOwningProject())
         return pOwner;
   return GetActiveProject().lock();
}

} // namespace

void CommandHandler::Handle(const std::string &line, TcpServer::Reply reply)
{
   const auto request = ParseRequest(line);
   if (!request.valid) {
      reply(MakeError(request.id, request.error));
      return;
   }

   BasicUI::CallAfter([this, request, reply]{ Dispatch(request, reply); });
}

void CommandHandler::Dispatch(
   const Request &request, const TcpServer::Reply &reply) const
{
   if (request.cmd == "get_status") {
      reply(MakeStatusReply(request.id, mState.Snapshot()));
      return;
   }

   if (request.cmd == "start_recording") {
      // Recording goes into the focused project, exactly as the toolbar
      // button does.
      const auto pProject = GetActiveProject().lock();
      if (!pProject) {
         reply(MakeError(request.id, "no active project"));
         return;
      }

      auto &manager = ProjectAudioManager::Get(*pProject);
      if (manager.Recording()) {
         reply(MakeError(request.id, "already recording"));
         return;
      }

      // Not TransportUtilities::RecordAndWait: that adds a modal
      // ProgressDialog loop meant for batch mode, which would block the GUI
      // thread for the whole recording.
      manager.OnRecord(false);
      reply(MakeOk(request.id));
      return;
   }

   if (request.cmd == "stop") {
      const auto pProject = TransportProject();
      if (!pProject) {
         reply(MakeError(request.id, "no active project"));
         return;
      }

      // Harmless when nothing is running, so this stays idempotent.
      ProjectAudioManager::Get(*pProject).Stop();
      reply(MakeOk(request.id));
      return;
   }

   reply(MakeError(request.id, "unknown command: " + request.cmd));
}

} // namespace RemoteControl
