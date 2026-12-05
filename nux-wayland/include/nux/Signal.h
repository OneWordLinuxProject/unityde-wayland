#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace nux
{

template <typename... Args>
class Signal
{
public:
  using Callback = std::function<void(Args...)>;
  using ConnectionId = std::uint64_t;

  ConnectionId connect(Callback cb)
  {
    ConnectionId id = ++next_id_;
    slots_.emplace_back(id, std::move(cb));
    return id;
  }

  void disconnect(ConnectionId id)
  {
    slots_.erase(
      std::remove_if(slots_.begin(), slots_.end(),
                     [id](auto const& pair) { return pair.first == id; }),
      slots_.end());
  }

  void clear() { slots_.clear(); }

  void emit(Args... args) const
  {
    // Iterate over a snapshot so callbacks may safely disconnect/reconnect.
    auto snapshot = slots_;
    for (auto const& entry : snapshot)
    {
      if (entry.second)
        entry.second(args...);
    }
  }

private:
  ConnectionId next_id_ = 0;
  std::vector<std::pair<ConnectionId, Callback>> slots_;
};

} // namespace nux
