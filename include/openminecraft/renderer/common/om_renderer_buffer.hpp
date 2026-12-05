#ifndef OM_RENDERER_BUFFER_HPP
#define OM_RENDERER_BUFFER_HPP
#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/om_renderer_object.hpp"
#include <fmt/format.h>
#include <openminecraft/log/om_log_common.hpp>
#include <memory>

namespace openminecraft::renderer
{
class OMRenderer;
}

namespace openminecraft::renderer::common
{
enum class OMBufferLocation : uint8_t
{
    Auto,
    DeviceLocal,
    Host,
};

enum OMBufferUsage
{
    VertexIndex,
    VertexData,
    InstanceData,
    Uniform,
    Indirect,
    ShaderStorage,
    UniformTexel,
    Misc
};

inline auto resolveBufferLocation(OMBufferUsage usage, uint64_t length, OMBufferLocation location) -> OMBufferLocation
{
    if (location != OMBufferLocation::Auto)
    {
        return location;
    }

    // Large static geometry benefits from device-local memory. Small/dynamic
    // buffers (UI instances, uniforms, metadata) stay host-visible.
    if (usage == VertexData || usage == InstanceData || usage == VertexIndex)
    {
        return length >= 512 * 1024 ? OMBufferLocation::DeviceLocal : OMBufferLocation::Host;
    }
    return OMBufferLocation::Host;
}

class OMRendererBuffer : public OMRendererObject
{
  public:
    OMRendererBuffer(OMBufferUsage usage, uint64_t length, OMRenderer *renderer,
                     OMBufferLocation location = OMBufferLocation::Auto);
    virtual ~OMRendererBuffer();
    const OMBufferUsage usage;
    const uint64_t length;
    const OMBufferLocation location;
    void *data = nullptr;
    bool alwaysMapped = true;
    basics::OMVertexPropType format = basics::OMVertexPropType::Float;

    virtual void updateData(void *src) = 0;
    virtual void updateDataPart(void *src, uint64_t offset, uint64_t length) = 0;
    virtual void moveDataPart(uint64_t target, uint64_t original, uint64_t length) = 0;
    virtual void copyTo(OMRendererBuffer *) = 0;

    virtual auto fetchData() -> std::shared_ptr<void> = 0;
    auto objType() -> OMRendererObjectType override
    {
        return DataBuffer;
    }

    bool synced = false;

  protected:
    OMRenderer *renderer;

  private:
    log::OMLogger logger;
};
} // namespace openminecraft::renderer::common

template <> struct fmt::formatter<openminecraft::renderer::common::OMBufferUsage> : formatter<string_view>
{
    auto format(openminecraft::renderer::common::OMBufferUsage c, format_context &ctx) const -> format_context::iterator
    {
        std::string s;
        switch (c)
        {
        case openminecraft::renderer::common::OMBufferUsage::VertexIndex:
            s = "VertexIndex";
            break;
        case openminecraft::renderer::common::OMBufferUsage::VertexData:
            s = "VertexData";
            break;
        case openminecraft::renderer::common::OMBufferUsage::InstanceData:
            s = "InstanceData";
            break;
        case openminecraft::renderer::common::OMBufferUsage::Misc:
            s = "Misc";
            break;
        case openminecraft::renderer::common::OMBufferUsage::Uniform:
            s = "Uniform";
            break;
        case openminecraft::renderer::common::OMBufferUsage::Indirect:
            s = "Indirect";
            break;
        case openminecraft::renderer::common::OMBufferUsage::ShaderStorage:
            s = "ShaderStorage";
            break;
        case openminecraft::renderer::common::OMBufferUsage::UniformTexel:
            s = "UniformTexel";
            break;
        default:
            s = "<Invalid>";
            break;
        }
        return formatter<string_view>::format(s, ctx);
    }
};

#endif
