#ifndef OM_RENDERER_SEGBUF_HPP
#define OM_RENDERER_SEGBUF_HPP

#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/om_renderer_layer.hpp"
#include <iostream>
#include <list>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace openminecraft::renderer::common::wrap
{
struct OMRendererSegBufBlock
{
    uint32_t offset;
    uint32_t length;

    auto slice(uint32_t n) -> OMRendererSegBufBlock
    {
        if (n <= length)
        {
            OMRendererSegBufBlock b = {offset, n};
            offset += n;
            length -= n;
            return b;
        }
        else
        {
            OMRendererSegBufBlock b = {offset, length};
            offset += length;
            length = 0;
            return b;
        }
    }
};

class OMRendererSegBuf
{
  public:
    OMRendererSegBuf(OMRenderer *renderer, std::string tag, uint32_t initialSize,
                     OMBufferLocation location = OMBufferLocation::Auto)
        : renderer(renderer), bufferTag(std::move(tag)), totalSize(initialSize), location(location)
    {
        renderer->registerBuffer(bufferTag, InstanceData, totalSize, location);
        freeBlocks = {{0, totalSize}};

        shadow.resize(totalSize, 0);

        buffer()->updateData(shadow.data());
    }

    ~OMRendererSegBuf()
    {
        for (auto &r : retiredBuffers)
        {
            renderer->unregisterBuffer(r.first);
        }

        retiredBuffers.clear();
        renderer->unregisterBuffer(bufferTag);
    }

    auto buffer() -> OMRendererBuffer *
    {
        return renderer->getBuffer(bufferTag);
    }

    auto allocate(uint32_t minSize, uint32_t maxSize, uint32_t alignment) -> OMRendererSegBufBlock
    {
        if (maxSize < minSize)
            maxSize = minSize;

        for (auto it = freeBlocks.begin(); it != freeBlocks.end(); ++it)
        {
            if (it->length >= minSize)
            {
                auto allo = it->length < maxSize ? it->length : maxSize;
                allo -= (allo % alignment);
                OMRendererSegBufBlock allocated = it->slice(allo);

                if (it->length == 0)
                {
                    freeBlocks.erase(it);
                }
                ++allocatedBlocks;
                return allocated;
            }
        }

        expand();

        return allocate(minSize, maxSize, alignment);
    }

    void deallocate(OMRendererSegBufBlock block)
    {
        if (block.length == 0)
            return;

        if (allocatedBlocks > 0)
        {
            --allocatedBlocks;
        }

        std::memset(shadow.data() + block.offset, 0, block.length);
        markDirty(block.offset, block.length);

        auto it = freeBlocks.begin();
        while (it != freeBlocks.end() && it->offset < block.offset)
        {
            ++it;
        }
        freeBlocks.insert(it, block);

        // freeBlocks stays sorted on insert, so only a linear merge of adjacent blocks is needed
        mergeFreeBlocks();
    }

    auto compact(std::list<OMRendererSegBufBlock> blocks) -> std::list<OMRendererSegBufBlock>
    {
        blocks.sort([](const OMRendererSegBufBlock &a, const OMRendererSegBufBlock &b) { return a.offset < b.offset; });

        std::list<OMRendererSegBufBlock> result;

        for (auto &block : blocks)
        {
            if (block.length == 0)
            {
                continue;
            }

            auto it = freeBlocks.begin();

            while (it != freeBlocks.end() && (it->length < block.length || it->offset >= block.offset))
            {
                ++it;
            }

            if (it == freeBlocks.end())
            {
                result.push_back(block);
                continue;
            }

            auto target = it->slice(block.length);

            if (it->length == 0)
            {
                freeBlocks.erase(it);
            }

            std::memmove(shadow.data() + target.offset, shadow.data() + block.offset, block.length);
            std::memset(shadow.data() + block.offset, 0, block.length);

            markDirty(target.offset, block.length);
            markDirty(block.offset, block.length);

            // Keep the free list sorted during compaction. It is searched in
            // order by later iterations, so appending an arbitrary freed block
            // would break the invariant used by target selection.
            const auto freePos = std::lower_bound(
                freeBlocks.begin(), freeBlocks.end(), block,
                [](const OMRendererSegBufBlock &a, const OMRendererSegBufBlock &b) { return a.offset < b.offset; });
            freeBlocks.insert(freePos, block);

            block.offset = target.offset;
            result.push_back(block);
        }

        normalizeFreeBlocks();

        return result;
    }

    // Default upload budget per flush: avoid multi-hundred-MB uploads causing tens of ms of stutter.
    // Unfinished ranges resume next frame (at most 6 layers x this value per frame).
    static constexpr uint64_t flushBudgetBytes = 64 * 1024 * 1024;

    void flushDirty(uint64_t budget = flushBudgetBytes)
    {
        ++frameCounter;

        for (size_t i = 0; i < retiredBuffers.size();)
        {
            if (frameCounter - retiredBuffers[i].second > 8)
            {
                renderer->unregisterBuffer(retiredBuffers[i].first);
                retiredBuffers.erase(retiredBuffers.begin() + static_cast<std::ptrdiff_t>(i));
            }
            else
            {
                ++i;
            }
        }

        uint64_t spent = 0;
        size_t consumed = 0;

        while (consumed < dirtyRanges.size() && spent < budget)
        {
            auto &range = dirtyRanges[consumed];
            const uint64_t length = static_cast<uint64_t>(range.end - range.begin);
            const uint64_t available = budget - spent;
            const uint32_t part = static_cast<uint32_t>(std::min<uint64_t>(length, available));

            buffer()->updateDataPart(shadow.data() + range.begin, range.begin, part);
            spent += part;

            if (part < length)
            {
                range.begin += part;
                break;
            }

            ++consumed;
        }

        dirtyRanges.erase(dirtyRanges.begin(), dirtyRanges.begin() + static_cast<std::ptrdiff_t>(consumed));
    }

    void update(OMRendererSegBufBlock block, const void *data)
    {
        std::memcpy(shadow.data() + block.offset, data, block.length);
        markDirty(block.offset, block.length);
    }

    std::string bufferTag;
    uint32_t generation = 0;
    uint32_t totalSize;
    OMBufferLocation location = OMBufferLocation::Auto;

    auto usedSize() -> uint32_t
    {
        if (freeBlocks.empty())
        {
            return totalSize;
        }

        return freeBlocks.back().offset;
    }

    auto blockCount() -> uint32_t
    {
        return freeBlocks.size();
    }

    auto freeBytes() const -> uint64_t
    {
        uint64_t bytes = 0;
        for (const auto &block : freeBlocks)
        {
            bytes += block.length;
        }
        return bytes;
    }

    auto freeRegionCount() const -> uint32_t
    {
        return static_cast<uint32_t>(freeBlocks.size());
    }

    // Free bytes that still lie inside the submitted range [0, limit).
    // These bytes are holes in the draw range and are processed as empty faces.
    auto freeBytesBefore(uint64_t limit) const -> uint64_t
    {
        uint64_t bytes = 0;
        for (const auto &block : freeBlocks)
        {
            if (block.offset >= limit)
            {
                break;
            }
            const uint64_t begin = block.offset;
            const uint64_t end = std::min<uint64_t>(static_cast<uint64_t>(block.offset) + block.length, limit);
            if (end > begin)
            {
                bytes += end - begin;
            }
        }
        return bytes;
    }

    auto allocatedRegionCount() const -> uint32_t
    {
        return allocatedBlocks;
    }

  private:
    OMRenderer *renderer;
    std::vector<OMRendererSegBufBlock> freeBlocks;
    std::vector<uint8_t> shadow;
    uint32_t allocatedBlocks = 0;

    struct OMRendererSegBufDirtyRange
    {
        uint32_t begin;
        uint32_t end;
    };

    // Adjacent/overlapping dirty ranges merge when the gap is <= 16KB, avoiding too many per-block upload calls without
    // treating the whole buffer as dirty (the old [dirtyMin, dirtyMax] scheme degraded to full uploads when chunks were
    // scattered).
    static constexpr uint32_t dirtyMergeGap = 16 * 1024;
    std::vector<OMRendererSegBufDirtyRange> dirtyRanges;
    uint32_t frameCounter = 0;
    std::vector<std::pair<std::string, uint32_t>> retiredBuffers;

    void markDirty(uint32_t offset, uint32_t length)
    {
        if (length == 0)
        {
            return;
        }

        const uint32_t end = offset + length;

        size_t pos = 0;
        while (pos < dirtyRanges.size() && dirtyRanges[pos].begin < offset)
        {
            ++pos;
        }

        dirtyRanges.insert(dirtyRanges.begin() + std::ptrdiff_t(pos), OMRendererSegBufDirtyRange{offset, end});

        std::vector<OMRendererSegBufDirtyRange> merged;
        merged.reserve(dirtyRanges.size());

        for (const auto &range : dirtyRanges)
        {
            if (merged.empty() || static_cast<uint64_t>(merged.back().end) + dirtyMergeGap < range.begin)
            {
                merged.push_back(range);
            }
            else
            {
                merged.back().end = std::max(merged.back().end, range.end);
            }
        }

        dirtyRanges.swap(merged);
    }

    void normalizeFreeBlocks()
    {
        std::sort(freeBlocks.begin(), freeBlocks.end(),
                  [](const OMRendererSegBufBlock &a, const OMRendererSegBufBlock &b) { return a.offset < b.offset; });
        mergeFreeBlocks();
    }

    // Linearly merge adjacent free blocks (assumes sorted by offset)
    void mergeFreeBlocks()
    {
        std::vector<OMRendererSegBufBlock> merged;
        for (const auto &cur : freeBlocks)
        {
            if (merged.empty() || merged.back().offset + merged.back().length != cur.offset)
            {
                merged.push_back(cur);
            }
            else
            {
                merged.back().length += cur.length;
            }
        }
        freeBlocks = std::move(merged);
    }

    void expand()
    {
        // Grow aggressively to reduce reallocations/copies while streaming.
        constexpr uint32_t growthFactor = 2;
        const uint32_t oldTotal = totalSize;
        const uint64_t grown = static_cast<uint64_t>(oldTotal) * growthFactor;
        uint32_t newTotal = static_cast<uint32_t>(std::min<uint64_t>(grown, 0xffffffffu));

        if (newTotal <= oldTotal)
        {
            newTotal = oldTotal + 1024 * 1024;
        }

        const uint32_t grownBytes = newTotal - oldTotal;
        const std::string newTag = bufferTag + ".g" + std::to_string(++generation);
        auto *newBuffer = renderer->registerBuffer(newTag, InstanceData, newTotal, location);

        // The shadow is authoritative: flushDirty may still have pending ranges
        // that the old GPU buffer does not contain yet. Copy the full CPU shadow,
        // not the old GPU buffer, otherwise those pending faces disappear when
        // the segment buffer grows.
        shadow.resize(newTotal, 0);
        newBuffer->updateDataPart(shadow.data(), 0, oldTotal);
        newBuffer->updateDataPart(shadow.data() + oldTotal, oldTotal, grownBytes);

        // The old GPU buffer may still be referenced by in-flight frames: release it a few frames later
        retiredBuffers.emplace_back(bufferTag, frameCounter);
        bufferTag = newTag;

        freeBlocks.push_back({oldTotal, grownBytes});

        totalSize = newTotal;

        normalizeFreeBlocks();
    }
};

} // namespace openminecraft::renderer::common::wrap

#endif
