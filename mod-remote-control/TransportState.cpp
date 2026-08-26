/**********************************************************************

  mod-remote-control

  @file TransportState.cpp

**********************************************************************/

#include "TransportState.h"

#include "ActiveProject.h"
#include "AudioIO.h"
#include "Project.h"
#include "ProjectAudioManager.h"

namespace RemoteControl {

bool TransportState::Start(ChangeHandler handler)
{
   auto pAudioIO = AudioIO::Get();
   if (!pAudioIO)
      return false;

   mHandler = std::move(handler);
   mLast = Snapshot();
   mSubscription = pAudioIO->Subscribe(
      [this](const AudioIOEvent &event){ OnAudioIOEvent(event); });

   return true;
}

void TransportState::Stop()
{
   mSubscription.Reset();
   mHandler = {};
}

Status TransportState::Snapshot() const
{
   Status status;

   auto pAudioIO = AudioIO::Get();
   if (!pAudioIO)
      return status;

   // While a stream is running its owning project is authoritative -- the user
   // may have focused a different project window since recording started.
   auto pProject = pAudioIO->GetOwningProject();
   if (!pProject)
      pProject = GetActiveProject().lock();
   if (!pProject)
      return status;

   const auto &manager = ProjectAudioManager::Get(*pProject);
   status.recording = manager.Recording();
   status.playing = manager.Playing();
   status.paused = manager.Paused();

   return status;
}

void TransportState::OnAudioIOEvent(const AudioIOEvent &event)
{
   // Input monitoring is not recording. AudioIO publishes it as its own type,
   // and StopStream deliberately reports MONITOR rather than CAPTURE when the
   // stream was only monitoring, so filtering here is safe.
   if (event.type == AudioIOEvent::MONITOR)
      return;

   const auto status = Snapshot();
   if (status == mLast)
      return;

   mLast = status;
   if (mHandler)
      mHandler(status);
}

} // namespace RemoteControl
