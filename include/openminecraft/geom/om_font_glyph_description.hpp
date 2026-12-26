#ifndef OM_FONT_GLYPH_DESCRIPTION_HPP
#define OM_FONT_GLYPH_DESCRIPTION_HPP

#include "glm/ext/matrix_float3x3.hpp"
#include "glm/ext/matrix_transform.hpp"
#include "glm/ext/vector_float4.hpp"
#include "glm/ext/vector_int2.hpp"
#include "glm/fwd.hpp"
#include "glm/glm.hpp"
#include "openminecraft/geom/om_font_outline.hpp"
#include <cstdint>
#include <iostream>
#include <utility>
#include <variant>
#include <vector>
namespace openminecraft::geom
{
struct OMFontgGlyphStopColor
{
    uint32_t color;
    bool isforeground;
    float offset;
};
enum OMFontGlyphCommandType
{
    FillGlyph = 0,
    FillColor = 1,
    Image = 2,
    LinearGradient = 3,
    SweepGradient = 4,
    RadialGradient = 5,
    PushGroup = 6,
    PopGroup = 7
};
struct OMFontGlyphCommand
{
    OMFontGlyphCommandType type;
    std::vector<uint32_t> clips;
    glm::mat3 transform;
    union {
        struct
        {
            uint32_t object;
            uint32_t color;
            bool isforeground;
        } fillGlyph;

        struct
        {
            uint32_t color;
            bool isforeground;
        } fillColor;

        struct
        {
            uint32_t object;
            float slant;
        } image;

        struct
        {
            uint32_t object;
            float x0, y0;
            float x1, y1;
            float x2, y2;
        } linearGradient;

        struct
        {
            uint32_t object;
            float x0, y0;
            float startAngle, endAngle;
        } sweepGradient;

        struct
        {
            uint32_t object;
            float x0, y0;
            float x1, y1;
            float r0x, r0y, r1x, r1y;
        } radialGradient;

        struct
        {
            uint32_t mode;
        } pushGroup;
    };
};

class OMFontGlyphDescription
{
  public:
    OMFontGlyphDescription(glm::vec2 scaling) : scaling(scaling)
    {
        currentTransform.emplace_back(glm::identity<glm::mat3>());
        clipStorage = new OMFontOutline;
    }
    ~OMFontGlyphDescription()
    {
        delete clipStorage;
    }

    auto pushObject(glm::vec4 c) -> uint32_t
    {
        auto id = objects.size();
        objects.emplace_back(c);
        return id;
    }
    auto pushObject(OMFontOutline outline, glm::vec4 bbox) -> uint32_t
    {
        auto id = objects.size();
        for (auto &o : outline.operations)
        {
            o.target /= scaling;
            o.control1 /= scaling;
            o.control2 /= scaling;
        }
        objects.emplace_back(std::make_pair(bbox, outline));
        return id;
    }
    auto pushObject(uint32_t width, uint32_t height, void *data) -> uint32_t
    {
        auto id = objects.size();
        std::vector<uint8_t> imagedata;
        imagedata.assign(reinterpret_cast<uint8_t *>(data), reinterpret_cast<uint8_t *>(data) + 4 * width * height);
        objects.emplace_back(std::make_pair(glm::ivec2{width, height}, imagedata));
        return id;
    }
    auto pushObject(std::pair<std::vector<OMFontgGlyphStopColor>, uint32_t> c) -> uint32_t
    {
        auto id = objects.size();
        objects.emplace_back(c);
        return id;
    }
    void pushClip(uint32_t id)
    {
        clipStatus.push_back(id);
    }
    void popClip()
    {
        clipStatus.pop_back();
    }

    void addCommand(OMFontGlyphCommand cmd)
    {
        cmd.clips = clipStatus;
        cmd.transform = currentTransform.back();
        commands.emplace_back(cmd);
    }
    void pushTransform(glm::mat3 p)
    {
        currentTransform.push_back(currentTransform.back() * p);
    }
    void popTransform()
    {
        currentTransform.pop_back();
    }

    std::vector<OMFontGlyphCommand> commands;
    // {xmin, ymin, xmax, ymax}
    // id 0, 1, 2, 3
    std::vector<
        std::variant<std::pair<glm::vec4, OMFontOutline>, glm::vec4, std::pair<glm::ivec2, std::vector<uint8_t>>,
                     std::pair<std::vector<OMFontgGlyphStopColor>, uint32_t>>>
        objects;
    void *parent;
    const glm::vec2 scaling;
    OMFontOutline *clipStorage;

  private:
    std::vector<uint32_t> clipStatus;
    std::vector<glm::mat3> currentTransform;
};

static auto glyphDesc(void *p) -> OMFontGlyphDescription *
{
    return reinterpret_cast<OMFontGlyphDescription *>(p);
}
} // namespace openminecraft::geom

#endif