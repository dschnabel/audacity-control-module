#pragma once
#include <functional>
#include <memory>
namespace Observer {
struct Message {};
class Subscription {
public:
   Subscription() = default;
   Subscription(Subscription &&) = default;
   Subscription &operator=(Subscription &&) = default;
   void Reset() noexcept {}
   bool Expired() const { return true; }
};
template <typename Message = Message, bool NotifyAll = true>
class Publisher {
public:
   using Callback = std::function<void(const Message &)>;
   [[nodiscard]] Subscription Subscribe(Callback) { return {}; }
};
} // namespace Observer
