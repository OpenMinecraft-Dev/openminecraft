#ifndef OM_RENDERER_LAYER_OPENGL_BUFFER_HPP
#define OM_RENDERER_LAYER_OPENGL_BUFFER_HPP

#include "GL/glcorearb.h"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl.hpp"
#include <cstdint>
namespace openminecraft::renderer::opengl
{
class OMRendererBufferOpenGL : public common::OMRendererBuffer
{
  public:
    OMRendererBufferOpenGL(common::OMBufferUsage usage, uint64_t length, OMRendererOpenGL *,
                           common::OMBufferLocation location = common::OMBufferLocation::Auto);
    ~OMRendererBufferOpenGL() override;

    void updateData(void *src) override;
    void updateDataPart(void *src, uint64_t offset, uint64_t length) override;
    void moveDataPart(uint64_t target, uint64_t original, uint64_t length) override;
    void bind();
    void unbind();
    void copyTo(OMRendererBuffer *) override;
    auto fetchData() -> std::shared_ptr<void> override;
    GLuint buffer = 0;
    GLuint texel = 0;

  private:
    OMRendererOpenGL *renderer;
    uint64_t length;

  public:
    common::OMBufferUsage usage;
};

} // namespace openminecraft::renderer::opengl

#endif
