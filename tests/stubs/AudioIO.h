#pragma once
#include <cstddef>
#include <memory>
#include "Observer.h"
class AudacityProject;
struct AudioIOEvent {
   AudacityProject *pProject;
   enum Type { PLAYBACK, CAPTURE, MONITOR, PAUSE } type;
   bool on;
};
class AudioIO : public Observer::Publisher<AudioIOEvent> {
public:
   static AudioIO *Get();
   std::shared_ptr<AudacityProject> GetOwningProject() const;
   bool IsCapturing() const;
   std::size_t GetNumCaptureChannels() const;
   double GetStreamTime();
};
