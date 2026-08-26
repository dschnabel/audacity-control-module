#pragma once
#include <memory>
class AudacityProject;
std::weak_ptr<AudacityProject> GetActiveProject();
