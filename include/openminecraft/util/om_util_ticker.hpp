#ifndef OM_UTIL_TICKER_HPP
#define OM_UTIL_TICKER_HPP

#include <chrono>
#include <stack>
#include <string>
#include <utility>
#include <vector>

namespace openminecraft::util
{
struct OMTickerEvent
{
    std::string id;
    bool pop;
    int depth;
};
class OMTicker
{
  public:
    OMTicker() = default;
    ~OMTicker() = default;

    inline void begin()
    {
        ticks.clear();
        while (!items.empty())
        {
            items.pop();
        }
    }

    void push(std::string id)
    {
        items.push(id);
        ticks.emplace_back(
            OMTickerEvent{id, false, static_cast<int>(items.size() - 1)},
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }
    void pop()
    {
        ticks.emplace_back(
            OMTickerEvent{items.top(), true, static_cast<int>(items.size() - 1)},
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
        items.pop();
    }

    std::stack<std::string> items;
    std::vector<std::pair<OMTickerEvent, uint64_t>> ticks;
};

// RAII scope so early returns in frame hooks still emit a matching pop.
class OMTickerScope
{
  public:
    OMTickerScope(OMTicker &ticker, std::string id) : ticker(ticker)
    {
        ticker.push(std::move(id));
    }

    ~OMTickerScope()
    {
        ticker.pop();
    }

    OMTickerScope(const OMTickerScope &) = delete;
    OMTickerScope &operator=(const OMTickerScope &) = delete;

  private:
    OMTicker &ticker;
};
} // namespace openminecraft::util

#endif
