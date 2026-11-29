#ifndef OM_WORLD_RENDERER_HPP
#define OM_WORLD_RENDERER_HPP
#include "glm/ext/vector_float3.hpp"
#include "glm/fwd.hpp"
#include "openminecraft-shell/data/block/om_blockstate_resolver.hpp"
#include "openminecraft-shell/data/om_model_precompiler.hpp"
#include "openminecraft-shell/data/om_textureatlas.hpp"
#include "openminecraft-shell/data/om_textureatlas_plain.hpp"
#include "openminecraft/log/om_log_common.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/event/om_eventbus.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_handler.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_rendertarget.hpp"
#include "openminecraft/renderer/common/om_renderer_shader.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_blur.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_temptarget.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include <array>
#include <chrono>
#include <string>
#include <functional>

#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_RADIANS
#include "openminecraft/renderer/common/om_renderer_texture.hpp"

#include <memory>

using namespace openminecraft;
using namespace openminecraft::renderer;
using namespace openminecraft::renderer::common;

// INFO: The renderer test definition, behaves like a renderer handler (and it should be)
namespace openminecraft::shell::renderer
{
// INFO: simple vertex structure
using VertexStruct = basics::OMVertex<glm::vec3, glm::vec2>;

class OMWorldRenderer : public OMRendererHandler
{
  public:
    OMWorldRenderer(OMRenderer *renderer, std::shared_ptr<basics::OMCamera> camera,
                    std::shared_ptr<world::OMChunkManager<16>>, int renderDistance = 9);
    ~OMWorldRenderer() override;

    // INFO: count frames per second, submit and create tasks, etc.
    void submitTasks() override;
    void beforeFrame(openminecraft::util::OMTicker &ticker) override;
    void afterFrame(openminecraft::util::OMTicker &ticker) override;

    void record(bool r);
    auto getTick() -> int;

    // INFO: these are the resource handles used for rendering
    openminecraft::renderer::common::OMRendererBufferRef uniformBuffer, voxelModelBuffer, cameraBuffer;
    wrap::OMRendererTempTarget *tempTarget;
    wrap::voxel::OMVoxelManager *voxelManager;
    data::OMTextureAtlas *textureAtlas;
    data::OMTextureAtlasPlain *textureAtlasPlain;
    openminecraft::renderer::common::OMRendererTextureRef sunTex;
    openminecraft::renderer::common::OMRendererTextureRef moonTex;
    openminecraft::renderer::common::OMRendererTextureRef cloudTex;

    data::block::OMBlockStateResolver *blockStateResolver;
    data::OMModelPrecompiler *voxelHandler;

    std::shared_ptr<basics::OMCamera> camera;
    basics::OMVertexFormat format;

    std::array<glm::u8vec3, 256 * 256> grassColor, foliageColor, dryFoliageColor;

    log::OMLogger logger;

  private:
    OMRenderer *renderer;
    bool voxelRecordPending = false;
    bool voxelRecordResize = false;

    std::shared_ptr<OMShader> outputVtx;
    std::shared_ptr<OMShader> outputFrg;
};
} // namespace openminecraft::shell::renderer

#endif
