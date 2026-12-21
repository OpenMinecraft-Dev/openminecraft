#include "openminecraft/geom/om_font.hpp"
#include "glm/ext/matrix_float3x3.hpp"
#include "glm/ext/vector_float2.hpp"
#include "glm/ext/vector_float4.hpp"
#include "glm/fwd.hpp"
#include "harfbuzz/hb.h"
#include "openminecraft/geom/om_font_glyph_description.hpp"
#include "openminecraft/geom/om_font_outline.hpp"
#include "openminecraft/compiler/om_compiler_utils.hpp"
#include "openminecraft/specs/png/om_png.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace std
{
template <> struct hash<glm::mat3>
{
    auto operator()(const glm::mat3 &m) const noexcept -> size_t
    {
        size_t h = 0;
        for (int c = 0; c < 3; ++c)
        {
            for (int r = 0; r < 3; ++r)
            {
                size_t fh = std::hash<float>{}(m[c][r]);
                h ^= fh + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
            }
        }
        return h;
    }
};
} // namespace std

namespace openminecraft::geom
{
OMFont::OMFont(std::istream &istr) : logger("OMFont", this)
{
    auto temp = compiler::readOnce(&istr);

    auto blob = hb_blob_create(reinterpret_cast<const char *>(temp.data()), temp.size(), HB_MEMORY_MODE_DUPLICATE,
                               nullptr, nullptr);
    hbFace = hb_face_create(blob, 0);
    hbFont = hb_font_create(static_cast<hb_face_t *>(hbFace));
    hb_blob_destroy(blob);
}

static hb_draw_funcs_t *drawfuncs = nullptr;
static hb_paint_funcs_t *paintfuncs = nullptr;

auto OMFont::scale() -> glm::vec2
{
    auto font = static_cast<hb_font_t *>(hbFont);

    int xsc, ysc;
    hb_font_get_scale(font, &xsc, &ysc);

    return {xsc, ysc};
}
auto OMFont::buildOutline(int charcode, bool uni) -> OMFontOutline
{
    if (!drawfuncs)
    {
        drawfuncs = hb_draw_funcs_create();

        hb_draw_funcs_set_move_to_func(
            drawfuncs,
            [](hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float x, float y, void *user_data) {
                static_cast<OMFontOutline *>(drawdata)->moveTo({x, y});
            },
            nullptr, nullptr);
        hb_draw_funcs_set_line_to_func(
            drawfuncs,
            [](hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float x, float y, void *user_data) {
                static_cast<OMFontOutline *>(drawdata)->lineTo({x, y});
            },
            nullptr, nullptr);
        hb_draw_funcs_set_quadratic_to_func(
            drawfuncs,
            [](hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float cx, float cy, float x, float y,
               void *user_data) { static_cast<OMFontOutline *>(drawdata)->quadraticTo({x, y}, {cx, cy}); },
            nullptr, nullptr);
        hb_draw_funcs_set_cubic_to_func(
            drawfuncs,
            [](hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float cx1, float cy1, float cx2, float cy2,
               float x, float y,
               void *user_data) { static_cast<OMFontOutline *>(drawdata)->cubicTo({x, y}, {cx1, cy1}, {cx2, cy2}); },
            nullptr, nullptr);
        hb_draw_funcs_set_close_path_func(
            drawfuncs,
            [](hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, void *user_data) {
                static_cast<OMFontOutline *>(drawdata)->closePath();
            },
            nullptr, nullptr);
    }

    auto font = static_cast<hb_font_t *>(hbFont);

    hb_codepoint_t gly = charcode;
    if (uni)
    {
        hb_font_get_nominal_glyph(font, charcode, &gly);
    }

    OMFontOutline outline;

    hb_font_draw_glyph(font, gly, drawfuncs, &outline);

    return outline;
}

auto OMFont::fetchBox(int charcode, bool uni) -> glm::vec4
{
    auto font = static_cast<hb_font_t *>(hbFont);
    auto s = scale();

    hb_codepoint_t gly = charcode;
    if (uni)
    {
        hb_font_get_nominal_glyph(font, charcode, &gly);
    }
    hb_glyph_extents_t extents;
    hb_font_get_glyph_extents(font, gly, &extents);

    return {static_cast<float>(extents.x_bearing) / s.x, static_cast<float>(extents.x_bearing + extents.width) / s.x,
            static_cast<float>(extents.y_bearing + extents.height) / s.y, static_cast<float>(extents.y_bearing) / s.y};
}

auto OMFont::shape(std::string s, bool &isRTL) -> std::vector<OMFontShapeResult>
{
    auto buf = hb_buffer_create();
    hb_buffer_add_utf8(buf, s.c_str(), -1, 0, -1);
    hb_buffer_guess_segment_properties(buf);
    isRTL = hb_buffer_get_direction(buf) == HB_DIRECTION_RTL;

    hb_shape(static_cast<hb_font_t *>(hbFont), buf, nullptr, 0);

    uint32_t glyphs;
    auto glyphInfo = hb_buffer_get_glyph_infos(buf, &glyphs);
    auto glyphPos = hb_buffer_get_glyph_positions(buf, &glyphs);
    std::vector<OMFontShapeResult> result = {};

    auto scaleVec = scale();

    for (int i = 0; i < glyphs; ++i)
    {
        result.emplace_back(OMFontShapeResult{glyphInfo[i].codepoint, glyphInfo[i].cluster,
                                              glyphPos[i].x_offset / scaleVec.x, glyphPos[i].y_offset / scaleVec.y,
                                              glyphPos[i].x_advance / scaleVec.x, glyphPos[i].y_advance / scaleVec.y,
                                              this});
    }

    hb_buffer_destroy(buf);

    return result;
}

auto OMFont::metrics(bool rtl) -> glm::vec4
{
    auto font = static_cast<hb_font_t *>(hbFont);
    auto s = scale();
    hb_font_extents_t extents;
    hb_font_get_extents_for_direction(font, rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR, &extents);

    return {static_cast<float>(extents.ascender) / s.y, static_cast<float>(extents.descender) / s.y,
            static_cast<float>(extents.line_gap) / s.y, 0.0f};
}

static auto rawbits(float f) -> uint32_t
{
    return *reinterpret_cast<uint32_t *>(&f);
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

static auto compileOutline(const OMFontOutline &outline, glm::vec4 bbox) -> std::vector<uint32_t>
{
    std::vector<glm::vec2> bufferData = {};
    std::vector<glm::vec2> beginPoints = {};
    std::vector<int> curves = {};
    std::vector<uint32_t> finalData = {};

    int vtxCount = 0;
    glm::vec2 curr = {};
    for (auto &ot : outline.operations)
    {
        switch (ot.type)

        {
        case geom::Move:
            beginPoints.emplace_back(ot.target);
            break;
        case geom::Line:
            bufferData.emplace_back(ot.target);
            bufferData.emplace_back(INFINITY, INFINITY);
            ++vtxCount;
            break;
        case geom::Cubic:
            bufferData.emplace_back(ot.target);
            bufferData.emplace_back(approximateCubicToQuadratic(curr, ot.control1, ot.control2, ot.target));
            ++vtxCount;
            break;
        case geom::Quadratic:
            bufferData.emplace_back(ot.target);
            bufferData.emplace_back(ot.control1);
            ++vtxCount;
            break;
        case geom::Close:
            curves.push_back(vtxCount);
            vtxCount = 0;
            continue;
        }

        curr = ot.target;
    }
    // auto bbox = r.font->fetchBox(r.glyphId, false);
    finalData.push_back(rawbits(bbox.x));
    finalData.push_back(rawbits(bbox.y));
    finalData.push_back(rawbits(bbox.z));
    finalData.push_back(rawbits(bbox.w));
    finalData.push_back(rawbits(curves.size()));
    for (auto c : curves)
    {
        finalData.push_back(rawbits(c));
    }
    for (auto p : beginPoints)
    {
        finalData.push_back(rawbits(p.x));
        finalData.push_back(rawbits(p.y));
    }
    for (auto chunkData : bufferData)
    {
        finalData.push_back(rawbits(chunkData.x));
        finalData.push_back(rawbits(chunkData.y));
    }

    return finalData;
}

// new glyph structure
// [0] header, uint32_t, 0x4f4d4647
// [1] jump table
// uint32_t offset (for object table)
// [2] operations, varies
// uint32_t count
// for each operation:
// uint32_t transformOffset
// uint32_t flags ((clipCount & 0xffffff) | (type & 0xff) << 24)
// uint32_t clipIds[clipCount]
// type 0x00 (FillGlyph):
// uint32_t object
// uint32_t color
// uint32_t isforeground
// type 0x01 (FillColor):
// uint32_t color
// uint32_t isforeground
// type 0x02 (Image):
// uint32_t object
// float slant
// type 0x03 (LinearGradient):
// uint32_t object
// float x0, y0, x1, y1, x2, y2
// type 0x04 (SweepGradient):
// uint32_t object
// float x0, y0
// float startAngle, endAngle
// type 0x05 (RadialGradient):
// uint32_t object
// float x0, y0, x1, y1
// float r0x, r0y, r1x, r1y
// [3] object table
// uint32_t objectCounts
// uint32_t offsets[objectCounts]
void OMFont::buildGlyph(int charcode, bool uni)
{
    auto font = static_cast<hb_font_t *>(hbFont);

    hb_codepoint_t gly = charcode;
    if (uni)
    {
        hb_font_get_nominal_glyph(font, charcode, &gly);
    }
    auto sc = scale();
    OMFontGlyphDescription desc(sc);
    desc.parent = this;

    buildGlyphInternal(gly, &desc);

    std::vector<uint32_t> compiled;
    // [0] header, OMFG
    compiled.push_back(0x47464d4f);
    // [1] jump table, to be filled
    auto jtableIndex = compiled.size();
    compiled.push_back(0xffffffff);
    // [2] operations
    compiled.push_back(desc.commands.size());
    std::unordered_map<glm::mat3, std::vector<uint32_t>> transforms;
    for (const auto &cmd : desc.commands)
    {
        transforms[glm::inverse(cmd.transform)].push_back(compiled.size());
        compiled.push_back(0xffffffff);

        compiled.push_back((cmd.clips.size() & 0xffffff) | ((cmd.type & 0xff) << 24));
        for (auto c : cmd.clips)
        {
            compiled.push_back(c);
        }
        switch (cmd.type)
        {
        case FillGlyph:
            compiled.push_back(cmd.fillGlyph.object);
            compiled.push_back(cmd.fillGlyph.color);
            compiled.push_back(cmd.fillGlyph.isforeground);
            break;
        case FillColor:
            compiled.push_back(cmd.fillColor.color);
            compiled.push_back(cmd.fillColor.isforeground);
            break;
        case Image:
            compiled.push_back(cmd.image.object);
            compiled.push_back(rawbits(cmd.image.slant));
            break;
        case LinearGradient:
            compiled.push_back(cmd.linearGradient.object);
            compiled.push_back(rawbits(cmd.linearGradient.x0));
            compiled.push_back(rawbits(cmd.linearGradient.y0));
            compiled.push_back(rawbits(cmd.linearGradient.x1));
            compiled.push_back(rawbits(cmd.linearGradient.y1));
            compiled.push_back(rawbits(cmd.linearGradient.x2));
            compiled.push_back(rawbits(cmd.linearGradient.y2));
            break;
        case SweepGradient:
            compiled.push_back(cmd.sweepGradient.object);
            compiled.push_back(rawbits(cmd.sweepGradient.x0));
            compiled.push_back(rawbits(cmd.sweepGradient.y0));
            compiled.push_back(rawbits(cmd.sweepGradient.startAngle));
            compiled.push_back(rawbits(cmd.sweepGradient.endAngle));
            break;
        case RadialGradient:
            compiled.push_back(cmd.radialGradient.object);
            compiled.push_back(rawbits(cmd.radialGradient.x0));
            compiled.push_back(rawbits(cmd.radialGradient.y0));
            compiled.push_back(rawbits(cmd.radialGradient.x1));
            compiled.push_back(rawbits(cmd.radialGradient.y1));
            compiled.push_back(rawbits(cmd.radialGradient.r0x));
            compiled.push_back(rawbits(cmd.radialGradient.r0y));
            compiled.push_back(rawbits(cmd.radialGradient.r1x));
            compiled.push_back(rawbits(cmd.radialGradient.r1y));
            break;
        }
    }
    // [3] object table
    compiled[jtableIndex] = compiled.size();
    compiled.push_back(desc.objects.size());
    auto objmapIndex = compiled.size();
    for (int i = 0; i < desc.objects.size(); ++i)
    {
        compiled.push_back(0xffffffff);
    }

    for (int i = 0; i < desc.objects.size(); ++i)
    {
        compiled[objmapIndex + i] = compiled.size();
        auto rb = std::get_if<glm::vec4>(&desc.objects[i]);
        if (rb)
        {
            compiled.push_back(1);
            compiled.push_back(rawbits(rb->x));
            compiled.push_back(rawbits(rb->y));
            compiled.push_back(rawbits(rb->z));
            compiled.push_back(rawbits(rb->w));
            continue;
        }

        auto img = std::get_if<std::pair<glm::ivec2, std::vector<uint8_t>>>(&desc.objects[i]);
        if (img)
        {
            compiled.push_back(2);
            compiled.push_back(img->first.x);
            compiled.push_back(img->first.y);

            for (int i = 0; i < img->second.size() / 4; ++i)
            {
                compiled.push_back(static_cast<uint32_t>(img->second[i * 4]) << 24 |
                                   static_cast<uint32_t>(img->second[i * 4 + 1]) << 16 |
                                   static_cast<uint32_t>(img->second[i * 4 + 2]) << 8 |
                                   static_cast<uint32_t>(img->second[i * 4 + 3]));
            }

            continue;
        }

        auto clrstops = std::get_if<std::vector<OMFontgGlyphStopColor>>(&desc.objects[i]);
        if (clrstops)
        {
            compiled.push_back(3);
            compiled.push_back(clrstops->size());

            for (const auto &stop : *clrstops)
            {
                compiled.push_back(stop.color);
                compiled.push_back(rawbits(stop.offset));
                compiled.push_back(stop.isforeground);
            }
            continue;
        }

        auto outline = std::get_if<std::pair<glm::vec4, OMFontOutline>>(&desc.objects[i]);
        auto result = compileOutline(outline->second, outline->first);
        compiled.push_back(0);
        compiled.insert(compiled.end(), result.begin(), result.end());
    }

    for (const auto &p : transforms)
    {
        for (auto off : p.second)
        {
            compiled[off] = compiled.size();
        }

        compiled.push_back(rawbits(p.first[0][0]));
        compiled.push_back(rawbits(p.first[0][1]));
        compiled.push_back(rawbits(p.first[0][2]));
        compiled.push_back(rawbits(p.first[1][0]));
        compiled.push_back(rawbits(p.first[1][1]));
        compiled.push_back(rawbits(p.first[1][2]));
    }

    std::ofstream of("test.out");
    of.write(reinterpret_cast<char *>(compiled.data()), sizeof(uint32_t) * compiled.size());
    of.close();
}

static auto parseColorStops(hb_color_line_t *color_line) -> std::vector<OMFontgGlyphStopColor>
{
    unsigned int count;
    count = hb_color_line_get_color_stops(color_line, 0, &count, nullptr);
    std::vector<hb_color_stop_t> stops;
    stops.resize(count);
    hb_color_line_get_color_stops(color_line, 0, &count, stops.data());

    std::vector<OMFontgGlyphStopColor> stopsPacked;

    for (auto i = 0; i < count; ++i)
    {
        stopsPacked.push_back({stops[i].color, stops[i].is_foreground != 0, stops[i].offset});
    }

    return stopsPacked;
}

void OMFont::buildGlyphInternal(uint32_t gly, void *desc)
{
    auto font = static_cast<hb_font_t *>(hbFont);

    if (!paintfuncs)
    {
        paintfuncs = hb_paint_funcs_create();
        // transforms
        {
            hb_paint_funcs_set_push_transform_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, float xx, float yx, float xy, float yy, float dx,
                   float dy, void *user_data) {
                    glyphDesc(paint_data)
                        ->pushTransform(glm::mat3{
                            {xx, yx, dx / glyphDesc(paint_data)->scaling.x},
                            {xy, yy, dy / glyphDesc(paint_data)->scaling.y},
                            {0, 0, 1},
                        });
                },
                nullptr, nullptr);
            hb_paint_funcs_set_pop_transform_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) {
                    glyphDesc(paint_data)->popTransform();
                },
                nullptr, nullptr);
        }

        // clips
        {
            hb_paint_funcs_set_push_clip_glyph_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, hb_codepoint_t glyph, hb_font_t *font, void *user_data) {
                    auto outline =
                        reinterpret_cast<OMFont *>(glyphDesc(paint_data)->parent)->buildOutline(glyph, false);
                    glyphDesc(paint_data)
                        ->pushClip(glyphDesc(paint_data)
                                       ->pushObject(outline, reinterpret_cast<OMFont *>(glyphDesc(paint_data)->parent)
                                                                 ->fetchBox(glyph, false)));
                },
                nullptr, nullptr);
            hb_paint_funcs_set_push_clip_rectangle_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, float xmin, float ymin, float xmax, float ymax,
                   void *user_data) {
                    glyphDesc(paint_data)
                        ->pushClip(glyphDesc(paint_data)
                                       ->pushObject(glm::vec4{
                                           xmin / glyphDesc(paint_data)->scaling.x,
                                           ymin / glyphDesc(paint_data)->scaling.y,
                                           xmax / glyphDesc(paint_data)->scaling.x,
                                           ymax / glyphDesc(paint_data)->scaling.y,
                                       }));
                },
                nullptr, nullptr);
            hb_paint_funcs_set_push_clip_path_start_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, void **draw_data, void *user_data) {
                    glyphDesc(paint_data)->clipStorage->operations.clear();
                    *draw_data = glyphDesc(paint_data)->clipStorage;
                    return drawfuncs;
                },
                nullptr, nullptr);
            hb_paint_funcs_set_push_clip_path_end_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) {
                    glyphDesc(paint_data)
                        ->pushClip(
                            glyphDesc(paint_data)
                                ->pushObject(*glyphDesc(paint_data)->clipStorage, glm::vec4{0.0, 1.0, 0.0, 1.0}));
                },
                nullptr, nullptr);
            hb_paint_funcs_set_pop_clip_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) { glyphDesc(paint_data)->popClip(); },
                nullptr, nullptr);
        }

        // paint glyphs
        {
            hb_paint_funcs_set_color_glyph_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, hb_codepoint_t glyph, hb_font_t *font,
                   void *user_data) -> int {
                    reinterpret_cast<OMFont *>(glyphDesc(paint_data)->parent)->buildGlyphInternal(glyph, paint_data);
                    return 1;
                },
                nullptr, nullptr);
            hb_paint_funcs_set_fill_glyph_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, hb_codepoint_t glyph, hb_font_t *font,
                   hb_bool_t is_foreground, hb_color_t color, void *user_data) {
                    auto objid =
                        glyphDesc(paint_data)
                            ->pushObject(
                                reinterpret_cast<OMFont *>(glyphDesc(paint_data)->parent)->buildOutline(glyph, false),
                                reinterpret_cast<OMFont *>(glyphDesc(paint_data)->parent)->fetchBox(glyph, false));
                    OMFontGlyphCommand cmd;
                    cmd.type = FillGlyph;
                    cmd.fillGlyph.object = objid;
                    cmd.fillGlyph.isforeground = is_foreground;
                    cmd.fillGlyph.color = color;
                    glyphDesc(paint_data)->addCommand(cmd);
                },
                nullptr, nullptr);
        }

        hb_paint_funcs_set_color_func(
            paintfuncs,
            [](hb_paint_funcs_t *funcs, void *paint_data, hb_bool_t is_foreground, hb_color_t color, void *user_data) {
                OMFontGlyphCommand cmd;
                cmd.type = FillColor;
                cmd.fillColor.isforeground = is_foreground;
                cmd.fillColor.color = color;
                glyphDesc(paint_data)->addCommand(cmd);
            },
            nullptr, nullptr);

        hb_paint_funcs_set_image_func(
            paintfuncs,
            [](hb_paint_funcs_t *funcs, void *paint_data, hb_blob_t *image, unsigned int width, unsigned int height,
               hb_tag_t format, float slant, hb_glyph_extents_t *extents, void *user_data) -> int {
                unsigned int length;
                auto data = hb_blob_get_data(image, &length);

                specs::png::OMPngFile f;
                f.parse(std::make_shared<std::istringstream>(std::string(data, length)));
                auto raw = f.fetchData();

                auto objid = glyphDesc(paint_data)->pushObject(width, height, raw);

                OMFontGlyphCommand cmd;
                cmd.type = Image;
                cmd.image.object = objid;
                cmd.image.slant = slant;
                glyphDesc(paint_data)->addCommand(cmd);

                return 1;
            },
            nullptr, nullptr);
        hb_paint_funcs_set_linear_gradient_func(
            paintfuncs,
            [](hb_paint_funcs_t *funcs, void *paint_data, hb_color_line_t *color_line, float x0, float y0, float x1,
               float y1, float x2, float y2, void *user_data) {
                auto objid = glyphDesc(paint_data)->pushObject(parseColorStops(color_line));

                OMFontGlyphCommand cmd;
                cmd.type = LinearGradient;
                cmd.linearGradient.object = objid;
                cmd.linearGradient.x0 = x0 / glyphDesc(paint_data)->scaling.x;
                cmd.linearGradient.x1 = x1 / glyphDesc(paint_data)->scaling.x;
                cmd.linearGradient.x2 = x2 / glyphDesc(paint_data)->scaling.x;
                cmd.linearGradient.y0 = y0 / glyphDesc(paint_data)->scaling.y;
                cmd.linearGradient.y1 = y1 / glyphDesc(paint_data)->scaling.y;
                cmd.linearGradient.y2 = y2 / glyphDesc(paint_data)->scaling.y;
                glyphDesc(paint_data)->addCommand(cmd);
            },
            nullptr, nullptr);
        hb_paint_funcs_set_radial_gradient_func(
            paintfuncs,
            [](hb_paint_funcs_t *funcs, void *paint_data, hb_color_line_t *color_line, float x0, float y0, float r0,
               float x1, float y1, float r1, void *user_data) {
                auto objid = glyphDesc(paint_data)->pushObject(parseColorStops(color_line));

                OMFontGlyphCommand cmd;
                cmd.type = RadialGradient;
                cmd.radialGradient.object = objid;
                cmd.radialGradient.x0 = x0 / glyphDesc(paint_data)->scaling.x;
                cmd.radialGradient.x1 = x1 / glyphDesc(paint_data)->scaling.x;
                cmd.radialGradient.y0 = y0 / glyphDesc(paint_data)->scaling.y;
                cmd.radialGradient.y1 = y1 / glyphDesc(paint_data)->scaling.y;
                cmd.radialGradient.r0x = r0 / glyphDesc(paint_data)->scaling.x;
                cmd.radialGradient.r0y = r0 / glyphDesc(paint_data)->scaling.y;
                cmd.radialGradient.r1x = r1 / glyphDesc(paint_data)->scaling.x;
                cmd.radialGradient.r1y = r1 / glyphDesc(paint_data)->scaling.y;
                glyphDesc(paint_data)->addCommand(cmd);
            },
            nullptr, nullptr);
        hb_paint_funcs_set_sweep_gradient_func(
            paintfuncs,
            [](hb_paint_funcs_t *funcs, void *paint_data, hb_color_line_t *color_line, float x0, float y0,
               float start_angle, float end_angle, void *user_data) {
                auto objid = glyphDesc(paint_data)->pushObject(parseColorStops(color_line));

                OMFontGlyphCommand cmd;
                cmd.type = LinearGradient;
                cmd.sweepGradient.object = objid;
                cmd.sweepGradient.x0 = x0 / glyphDesc(paint_data)->scaling.x;
                cmd.sweepGradient.y0 = y0 / glyphDesc(paint_data)->scaling.y;
                cmd.sweepGradient.startAngle = start_angle;
                cmd.sweepGradient.endAngle = end_angle;
                glyphDesc(paint_data)->addCommand(cmd);
            },
            nullptr, nullptr);

        // groups, ignored
        {
            hb_paint_funcs_set_push_group_func(
                paintfuncs, [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) {}, nullptr, nullptr);
            hb_paint_funcs_set_push_group_for_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, hb_paint_composite_mode_t mode, void *user_data) {},
                nullptr, nullptr);
            hb_paint_funcs_set_pop_group_func(
                paintfuncs,
                [](hb_paint_funcs_t *funcs, void *paint_data, hb_paint_composite_mode_t mode, void *user_data) {},
                nullptr, nullptr);
        }
    }

    hb_font_paint_glyph(font, gly, paintfuncs, desc, 0, 0);
}

OMFont::~OMFont()
{
    hb_font_destroy(static_cast<hb_font_t *>(hbFont));
    hb_face_destroy(static_cast<hb_face_t *>(hbFace));
}

} // namespace openminecraft::geom
