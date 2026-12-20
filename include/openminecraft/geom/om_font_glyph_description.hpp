#ifndef OM_FONT_GLYPH_DESCRIPTION_HPP
#define OM_FONT_GLYPH_DESCRIPTION_HPP

#include "glm/ext/matrix_float3x3.hpp"
#include "glm/ext/matrix_transform.hpp"
#include "glm/ext/vector_float4.hpp"
#include "glm/fwd.hpp"
#include "glm/glm.hpp"
#include "openminecraft/geom/om_font_outline.hpp"
#include <variant>
#include <vector>
namespace openminecraft::geom
{
enum OMFontGlyphCommandType
{
    FillGlyph,
    FillColor,
    Image
};
struct OMFontGlyphCommand
{
    OMFontGlyphCommandType type;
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
    auto pushObject(OMFontOutline outline) -> uint32_t
    {
        auto id = objects.size();
        for (auto &o : outline.operations)
        {
            o.target /= scaling;
            o.control1 /= scaling;
            o.control2 /= scaling;
        }
        objects.emplace_back(outline);
        return id;
    }
    auto pushObject(uint32_t width, uint32_t height, void *data) -> uint32_t
    {
        auto id = objects.size();
        std::vector<uint8_t> imagedata;
        imagedata.assign(reinterpret_cast<uint8_t *>(data), reinterpret_cast<uint8_t *>(data) + 4 * width * height);
        objects.emplace_back(imagedata);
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

    std::vector<OMFontGlyphCommand> commands;
    // {xmin, ymin, xmax, ymax}
    std::vector<std::variant<OMFontOutline, glm::vec4, std::vector<uint8_t>>> objects;
    std::vector<uint32_t> clipStatus;

    void *parent;
    std::vector<glm::mat3> currentTransform;
    glm::vec2 scaling;
    OMFontOutline *clipStorage;
};

static auto glyphDesc(void *p) -> OMFontGlyphDescription *
{
    return reinterpret_cast<OMFontGlyphDescription *>(p);
}
} // namespace openminecraft::geom

#endif