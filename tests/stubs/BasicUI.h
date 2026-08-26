#pragma once
#include <functional>
namespace BasicUI {
using Action = std::function<void()>;
void CallAfter(Action action);
} // namespace BasicUI
