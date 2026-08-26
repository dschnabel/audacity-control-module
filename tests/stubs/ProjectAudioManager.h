#pragma once
class AudacityProject;
class ProjectAudioManager final {
public:
   static ProjectAudioManager &Get(AudacityProject &project);
   static const ProjectAudioManager &Get(const AudacityProject &project);
   bool Paused() const;
   bool Playing() const;
   bool Recording() const;
   bool Appending() const;
   bool CanStopAudioStream() const;
   void OnRecord(bool altAppearance);
   void OnPause();
   void Stop(bool stopStream = true);
};
