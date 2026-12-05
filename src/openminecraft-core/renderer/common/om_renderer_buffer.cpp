#include "openminecraft/renderer/common/om_renderer_buffer.hpp"

namespace openminecraft::renderer::common
{
OMRendererBuffer::OMRendererBuffer(OMBufferUsage usage, uint64_t length, OMRenderer *renderer,
                                   OMBufferLocation location)
    : usage(usage), length(length), location(location), renderer(renderer), logger("OMRendererBuffer", this)
{
    logger.info("{} bytes of buffer ({}) Allocated", length, usage);
}

OMRendererBuffer::~OMRendererBuffer()
{
    logger.info("{} bytes Freed", length);
}
} // namespace openminecraft::renderer::common
