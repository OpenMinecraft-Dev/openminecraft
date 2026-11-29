#ifndef OM_UTIL_TICKER_DEBUG_HPP
#define OM_UTIL_TICKER_DEBUG_HPP

#include "openminecraft/util/om_util_ticker.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace openminecraft::util
{
struct OMTickDebugNode
{
    std::string id;
    uint64_t begin = 0;
    uint64_t end = 0;
    std::vector<std::shared_ptr<OMTickDebugNode>> children;

    [[nodiscard]] auto durationMs() const -> double
    {
        return end > begin ? static_cast<double>(end - begin) / 1.0e6 : 0.0;
    }
};

// Small snapshot helper for the in-app debugger. The application owns the
// ticker; the UI only requests a snapshot when the user presses Dump.
class OMTickerDebugger
{
  public:
    static void setTicker(OMTicker *ticker)
    {
        current() = ticker;
    }

    static void commit()
    {
        auto *ticker = current();
        if (ticker == nullptr)
        {
            return;
        }
        lastSnapshot() = build(*ticker);
    }

    static void setDumpHandler(std::function<void()> handler)
    {
        dumpHandler() = std::move(handler);
    }

    static void requestDump()
    {
        dumpRequested() = true;
    }

    static auto takeDumpRequest() -> bool
    {
        const bool requested = dumpRequested();
        dumpRequested() = false;
        return requested;
    }

    static auto snapshot() -> std::shared_ptr<OMTickDebugNode>
    {
        if (lastSnapshot())
        {
            return lastSnapshot();
        }
        auto root = std::make_shared<OMTickDebugNode>();
        root->id = "frame";
        return root;
    }

  private:
    static auto build(OMTicker &ticker) -> std::shared_ptr<OMTickDebugNode>
    {
        auto root = std::make_shared<OMTickDebugNode>();
        root->id = "frame";

        struct Frame
        {
            std::shared_ptr<OMTickDebugNode> node;
        };
        if (!ticker.ticks.empty())
        {
            root->begin = ticker.ticks.front().second;
            root->end = ticker.ticks.back().second;
        }

        std::vector<Frame> stack;
        stack.push_back({root});

        for (const auto &entry : ticker.ticks)
        {
            const auto &event = entry.first;
            const auto stamp = entry.second;

            if (!event.pop)
            {
                auto node = std::make_shared<OMTickDebugNode>();
                node->id = event.id;
                node->begin = stamp;
                stack.back().node->children.push_back(node);
                stack.push_back({node});
            }
            else if (stack.size() > 1)
            {
                stack.back().node->end = stamp;
                stack.pop_back();
            }
        }

        return root;
    }

    static auto dumpRequested() -> bool &
    {
        static bool requested = false;
        return requested;
    }

    static auto dumpHandler() -> std::function<void()> &
    {
        static std::function<void()> handler;
        return handler;
    }

    static auto lastSnapshot() -> std::shared_ptr<OMTickDebugNode> &
    {
        static std::shared_ptr<OMTickDebugNode> snapshot;
        return snapshot;
    }

    static auto current() -> OMTicker *&
    {
        static OMTicker *ticker = nullptr;
        return ticker;
    }
};
} // namespace openminecraft::util

#endif
