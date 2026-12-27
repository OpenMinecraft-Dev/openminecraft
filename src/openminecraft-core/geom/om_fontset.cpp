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

    std::vector<uint32_t> clusterStarts;
    clusterStarts.reserve(glyphs.size());
    for (const auto &g : glyphs)
    {
        if (g.cluster <= s.size())
        {
            clusterStarts.push_back(g.cluster);
        }
    }
    std::sort(clusterStarts.begin(), clusterStarts.end());
    clusterStarts.erase(std::unique(clusterStarts.begin(), clusterStarts.end()), clusterStarts.end());

    auto clusterEndFor = [&](uint32_t begin) -> uint32_t {
        auto it = std::upper_bound(clusterStarts.begin(), clusterStarts.end(), begin);
        return it == clusterStarts.end() ? static_cast<uint32_t>(s.size()) : *it;
    };

    float lineAscender = 0.0f;
    for (const auto &f : fontList)
    {
        lineAscender = std::max(lineAscender, f->metrics(rtl).x);
    }

    std::vector<glm::vec4> boxes(glyphs.size(), glm::vec4(0.0f));
    std::vector<float> originYs(glyphs.size(), 0.0f);
    float baseline = lineAscender;

    for (size_t i = 0; i < glyphs.size(); ++i)
    {
        auto &g = glyphs[i];
        if (g.glyphId == 0x0)
        {
            continue;
        }

        auto bbox = g.font->fetchBox(g.glyphId, false);
        auto mes = g.font->metrics(rtl);

        const float emH = mes.x - mes.y;
        const float bboxH = bbox.w - bbox.z;
        const bool fillEmbox = (bboxH >= emH - 0.02f) && (bbox.z >= 0.0f);
        const float originY = fillEmbox ? mes.y : 0.0f;
        const float inkTop = bbox.w + originY;

        boxes[i] = bbox;
        originYs[i] = originY;
        baseline = std::max(baseline, inkTop);
    }

    glm::vec2 penpos(0.0f);
    for (size_t i = 0; i < glyphs.size(); ++i)
    {
        auto &g = glyphs[i];
        if (g.glyphId == 0x0)
        {
            continue;
        }

        const glm::vec4 bbox = boxes[i];
        const float left = bbox.x;
        const float right = bbox.y;
        const float top = bbox.z;
        const float bottom = bbox.w;

        const float originY = originYs[i];
        const float inkTop = bottom + originY;
        const float inkBot = top + originY;

        float x = penpos.x + g.offsetx + left;
        float y = baseline + g.offsety - inkTop;
        float w = right - left;
        float h = inkTop - inkBot;

        const uint32_t clusterBegin = std::min<uint32_t>(g.cluster, static_cast<uint32_t>(s.size()));
        const uint32_t clusterEnd = clusterEndFor(clusterBegin);
        result.emplace_back(OMFontSetShapeResult{g.font, g.fontId, g.glyphId, glm::vec2(x, y), glm::vec2(w, h),
                                                 clusterBegin, clusterEnd});

        penpos.x += g.advancex;
        penpos.y += g.advancey;
    }

    return result;
}

auto OMFontSet::clusterBoundaries(const std::string &s) const -> std::vector<size_t>
{
    std::vector<size_t> boundaries = {0};
    if (s.empty())
    {
        return boundaries;
    }

    auto glyphs = resolveGlyphs(fontList, s);
    std::vector<uint32_t> clusters;
    clusters.reserve(glyphs.size());
    for (const auto &g : glyphs)
    {
        if (g.cluster <= s.size())
        {
            clusters.push_back(g.cluster);
        }
    }
    std::sort(clusters.begin(), clusters.end());
    clusters.erase(std::unique(clusters.begin(), clusters.end()), clusters.end());

    if (clusters.empty())
    {
        // No shaped glyphs at all: keep editing usable at UTF-8 codepoint
        // boundaries instead of collapsing the whole string into one cluster.
        for (size_t pos = 0; pos < s.size();)
        {
            ++pos;
            while (pos < s.size() && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80)
            {
                ++pos;
            }
            boundaries.push_back(pos);
        }
        return boundaries;
    }

    for (auto c : clusters)
    {
        if (c > 0 && c < s.size())
        {
            boundaries.push_back(c);
        }
    }
    boundaries.push_back(s.size());

    // Text editors treat a newline as an independently removable character
    // even if a font returns no glyph/cluster for it.
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\n')
        {
            boundaries.push_back(i);
            boundaries.push_back(i + 1);
        }
    }

    std::sort(boundaries.begin(), boundaries.end());
    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());
    return boundaries;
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
        auto met = f->metrics(false);
        globalAsc = std::max(globalAsc, met.x);
        globalDesc = std::max(globalDesc, met.y);
        globalGap = std::max(globalGap, met.z);
    }

    maxb.y = std::max(maxb.y, globalAsc - globalDesc + globalGap);
    return {maxb.x - shaped[0].position.x, maxb.y};
}

auto OMFontSet::compile(OMFontSetShapeResult r) -> std::vector<uint32_t>
{
    return r.font->buildGlyph(r.glyphId, false);
}
} // namespace openminecraft::geom