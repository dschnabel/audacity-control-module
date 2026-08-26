/**********************************************************************

  mod-remote-control

  @file TransportState.h
  @brief Reads and observes Audacity's transport state.

  This is the reason the module exists: `mod-script-pipe` cannot report
  whether Audacity is recording, because every `AudacityCommand` (GetInfo
  included) is dispatched with `EffectManager::kConfigured`, and
  CommandDispatch::DoAudacityCommand calls ProjectAudioManager::Stop()
  before running it. Polling for status over the pipe stops the recording.

  Here we instead subscribe to AudioIO's Observer::Publisher<AudioIOEvent>,
  which fires on every transport transition regardless of what caused it --
  a scripted command, the toolbar button, or the stream ending on its own.

**********************************************************************/

#pragma once

#include "Protocol.h"

#include <functional>

#include "Observer.h"

//! Defined in AudioIO.h. Declared here at global scope deliberately: an
//! elaborated `const struct AudioIOEvent &` inside the namespace below would
//! declare RemoteControl::AudioIOEvent instead, which is not the type AudioIO
//! publishes.
struct AudioIOEvent;

namespace RemoteControl {

class TransportState final
{
public:
   //! Invoked whenever the snapshot changes. Called on the publishing thread
   //! (the GUI thread in practice); must not block.
   using ChangeHandler = std::function<void(const Status &)>;

   TransportState() = default;
   TransportState(const TransportState &) = delete;
   TransportState &operator=(const TransportState &) = delete;

   /*!
    Subscribe to AudioIO. Must run on the GUI thread, and only once AudioIO
    exists -- i.e. at `AppInitialized`, not `ModuleInitialize`. In
    AudacityApp::OnInit, ModuleManager::Initialize() runs before
    AudioIO::Init(), so AudioIO::Get() is still null at ModuleInitialize.

    @return false if AudioIO is not available yet.
    */
   bool Start(ChangeHandler handler);

   //! Drop the subscription. GUI thread.
   void Stop();

   //! Current transport state. Must be called on the GUI thread.
   Status Snapshot() const;

private:
   void OnAudioIOEvent(const AudioIOEvent &event);

   Observer::Subscription mSubscription;
   ChangeHandler mHandler;
   //! Last value handed to mHandler, so we only report real transitions.
   Status mLast;
};

} // namespace RemoteControl
