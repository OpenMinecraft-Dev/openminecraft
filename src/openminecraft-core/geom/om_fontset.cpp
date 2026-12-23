#include "openminecraft/geom/om_fontset.hpp"
#include "glm/ext/vector_float2.hpp"
#include "openminecraft/geom/om_font.hpp"
#include "openminecraft/geom/om_font_outline.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/glm.hpp>

namespace openminecraft::geom
{
static auto resolveGlyphs(const std::vector<std::shared_ptr<OMFont>> &fontList, const std::string &s)
    -> std::vector<OMFontShapeResult>
{
    std::vector<OMFontShapeResult> glyphs = {};
    int id = 0;
    bool rtl = false;

    for (auto f : fontList)
    {
        auto r = f->shape(s, rtl);

        if (glyphs.size() < r.size())
        {
            glyphs.resize(r.size());
        }

        for (int i = 0; i < r.size(); ++i)
        {
            if (glyphs[i].glyphId == 0x0 && r[i].glyphId != 0x0)
            {
                glyphs[i] = r[i];
                glyphs[i].fontId = id;
            }
        }
        ++id;
    }

    return glyphs;
}

auto OMFontSet::shape(std::string s) -> std::vector<OMFontSetShapeResult>
{
    auto glyphs = resolveGlyphs(fontList, s);

    bool rtl = false;
    std::vector<OMFontSetShapeResult> result;

    glm::vec2 penpos(0.0f);
    for (auto &g : glyphs)
    {
        if (g.glyphId == 0x0)
        {
            continue;
        }
        auto bbox = g.font->fetchBox(g.glyphId, false);
        float left = bbox.x;
        float right = bbox.y;
        float top = bbox.z;
        float bottom = bbox.w;

        auto mes = g.font->metrics(rtl);

        float x = penpos.x + g.offsetx + left;
        float y = penpos.y + g.offsety - bottom + mes.x;
        float w = right - left;
        float h = bottom - top;

        result.emplace_back(OMFontSetShapeResult{g.font, g.fontId, g.glyphId, glm::vec2(x, y), glm::vec2(w, h)});

        penpos.x += g.advancex;
        penpos.y += g.advancey;
    }

    return result;
}

auto OMFontSet::advance(std::string s) -> float
{
    auto glyphs = resolveGlyphs(fontList, s);

    glm::vec2 penpos(0.0f);
    float originX = 0.0f;
    bool first = true;

    for (auto &g : glyphs)
    {
        if (g.glyphId == 0x0)
        {
            continue;
        }

        if (first)
        {
            auto bbox = g.font->fetchBox(g.glyphId, false);
            originX = penpos.x + g.offsetx + bbox.x;
            first = false;
        }

        penpos.x += g.advancex;
        penpos.y += g.advancey;
    }

    if (first)
    {
        return 0.0f;
    }

    return penpos.x - originX;
}

static auto approximateCubicToQuadratic(glm::vec2 P0, glm::vec2 P1, glm::vec2 P2, glm::vec2 P3) -> glm::vec2
{
    glm::vec2 startDelta = P1 - P0;
    glm::vec2 endDelta = P3 - P2;
    float det = startDelta.x * endDelta.y - startDelta.y * endDelta.x;
    if (fabs(det) < 1e-6)
    {
        return (P1 + P2) * glm::vec2(0.5);
    }
    glm::vec2 diff = P3 - P0;
    float s = (diff.x * endDelta.y - diff.y * endDelta.x) / det;

    return P0 + s * startDelta;
}

auto OMFontSet::bound(std::vector<OMFontSetShapeResult> shaped) -> glm::vec2
{
    if (shaped.empty())
        return glm::vec2(0.0f);

    glm::vec2 maxb(0.0f);
    for (auto &g : shaped)
    {
        maxb = glm::max(maxb, g.position + g.size);
    }

    float globalAsc = 0.0f;
    float globalDesc = 0.0f;
    float globalGap = 0.0f;
    for (auto &f : fontList)
    {
        auto met = fontList[0]->metrics(false);
        globalAsc = std::max(globalAsc, met.x);
        globalDesc = std::max(globalDesc, met.y);
        globalGap = std::max(globalGap, met.z);
    }
    maxb.y = globalAsc - globalDesc + globalGap;
    return {maxb.x - shaped[0].position.x, maxb.y};
}
auto OMFontSet::compileNew(OMFontSetShapeResult r) -> std::vector<uint32_t>
{
    return r.font->buildGlyph(r.glyphId, false);
}

// INFO: compiled glyph structure
// Chunk 1: bounding box (4 floats)
// Chunk 2: curve counts (n, 1 float)
// Chunk 3: curve segment counts (n floats)
// Chunk 4: curve begin points (2*n floats)
// Chunk 5: curve data
auto OMFontSet::compile(OMFontSetShapeResult r) -> std::vector<float>
{
    std::vector<glm::vec2> bufferData = {};
    std::vector<glm::vec2> beginPoints = {};
    std::vector<int> curves = {};
    std::vector<float> finalData = {};

    auto outline = r.font->buildOutline(r.glyphId, false);
    auto ext = r.font->scale();

    int vtxCount = 0;
    glm::vec2 curr = {};
    for (auto &ot : outline.operations)
    {
        switch (ot.type)

        {
        case geom::Move:
            beginPoints.emplace_back(ot.target / ext);
            break;
        case geom::Line:
            bufferData.emplace_back(ot.target / ext);
            bufferData.emplace_back(INFINITY, INFINITY);
            ++vtxCount;
            break;
        case geom::Cubic:
            bufferData.emplace_back(ot.target / ext);
            bufferData.emplace_back(approximateCubicToQuadratic(curr, ot.control1, ot.control2, ot.target) / ext);
            ++vtxCount;
            break;
        case geom::Quadratic:
            bufferData.emplace_back(ot.target / ext);
            bufferData.emplace_back(ot.control1 / ext);
            ++vtxCount;
            break;
        case geom::Close:
            curves.push_back(vtxCount);
            vtxCount = 0;
            continue;
        }

        curr = ot.target / ext;
    }
    auto bbox = r.font->fetchBox(r.glyphId, false);
    finalData.push_back(bbox.x);
    finalData.push_back(bbox.y);
    finalData.push_back(bbox.z);
    finalData.push_back(bbox.w);
    finalData.push_back(curves.size());
    for (auto c : curves)
    {
        finalData.push_back(c);
    }
    for (auto p : beginPoints)
    {
        finalData.push_back(p.x);
        finalData.push_back(p.y);
    }
    for (auto chunkData : bufferData)
    {
        finalData.push_back(chunkData.x);
        finalData.push_back(chunkData.y);
    }

    return finalData;
}
} // namespace openminecraft::geom
