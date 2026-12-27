#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_glyphsdf_channel.hpp"
#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_shader.hpp"
#include <ios>
#include <iostream>
#include <cstdio>

namespace openminecraft::renderer::common::demiurge::element
{
auto OMDemiurgeGlyphSdfChannel::storeGlyph(geom::OMFontSetShapeResult r) -> int
{
    auto gid = static_cast<uint64_t>(r.fontId) << 32 | r.glyphId;
    if (glyphOffsets.count(gid))
    {
        return glyphOffsets[gid];
    }

    auto gdata = fontSet->compileNew(r);
    auto offset = glyphData.size();
    glyphData.insert(glyphData.end(), gdata.begin(), gdata.end());

    if (glyphBuffer->length < glyphData.size() * sizeof(uint32_t))
    {
        renderer->unregisterBuffer(glyphBuffer.getTag());
        glyphTag = baseGlyphTag + ".g" + std::to_string(++glyphGeneration);
        glyphBuffer = openminecraft::renderer::common::OMRendererBufferRef(renderer, glyphTag);
        renderer->registerBuffer(glyphTag, UniformTexel, 8 * glyphData.size() * sizeof(uint32_t));
        resources->bindInput(1, glyphBuffer);
        glyphBuffer->updateDataPart(glyphData.data(), 0, glyphData.size() * sizeof(uint32_t));
        recreation();
    }
    else
    {
        glyphBuffer->updateDataPart(&glyphData[offset], offset * sizeof(uint32_t), gdata.size() * sizeof(uint32_t));
    }

    glyphOffsets[gid] = offset;

    return offset;
}
void OMDemiurgeGlyphSdfChannel::init(const std::string &uniformTag, const std::string &targetTag)
{
    const auto uniform = openminecraft::renderer::common::OMRendererBufferRef(renderer, uniformTag);
    const auto target = openminecraft::renderer::common::OMRendererRenderTargetRef(renderer, targetTag);

    format.setInstance()
        ->appendPart("inGlyphPos", basics::Vec4f)
        ->appendPart("inGlyphColor", basics::Vec4f)
        ->appendPart("inGlyphDepth", basics::UInteger)
        ->appendPart("inGlyphFactor", basics::Float)
        ->appendPart("inGlyphId", basics::Integer)
        ->appendPart("inGlyphScale", basics::Vec2f)
        ->nextGroup()
        ->decideStruct();

    vtxShader = renderer->shaderManager.preprocess("demiurge/glyphsdf.vert.glsl", Vertex, GLSLSource, format);
    frgShader = renderer->shaderManager.preprocess("demiurge/glyphsdf.frag.glsl", Fragment, GLSLSource, format);

    resetInstanceBuffer(8);

    if (!glyphBuffer)
    {
        glyphTag = baseGlyphTag;
        glyphBuffer = openminecraft::renderer::common::OMRendererBufferRef(renderer, glyphTag);
        renderer->registerBuffer(glyphTag, UniformTexel, 1024 * sizeof(float));
    }

    pipeline = renderer->createPipeline()
                   ->input(UniformBuffer)
                   ->inputName("ScreenData")
                   ->input(UniformTexelBuffer)
                   ->inputName("GlyphData")
                   ->output(target)
                   ->shader(frgShader)
                   ->shader(vtxShader)
                   ->format(format)
                   ->blendFunc({SrcAlpha, OneMinusSrcAlpha, One, OneMinusSrcAlpha})
                   ->blend(true)
                   ->depth(true, true)
                   ->depthOp(LessOrEqual)
                   ->buildN();
    resources = pipeline->createResourceSet();
    resources->bindInput(0, uniform);
    resources->bindInput(1, glyphBuffer);
}
} // namespace openminecraft::renderer::common::demiurge::element
