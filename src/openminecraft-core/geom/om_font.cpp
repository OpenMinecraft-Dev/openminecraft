#include "openminecraft/geom/om_font.hpp"
#include "glm/ext/vector_float2.hpp"
#include "glm/ext/vector_float4.hpp"
#include "harfbuzz/hb.h"
#include "openminecraft/geom/om_font_outline.hpp"
#include "openminecraft/compiler/om_compiler_utils.hpp"
#include "openminecraft/specs/png/om_png.hpp"

#include <iostream>
#include <memory>
#include <sstream>
#include <vector>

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

static void acceptOutlineMoveTo(hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float x, float y,
                                void *user_data)
{
    static_cast<OMFontOutline *>(drawdata)->moveTo({x, y});
}

static void acceptOutlineLineTo(hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float x, float y,
                                void *user_data)
{
    static_cast<OMFontOutline *>(drawdata)->lineTo({x, y});
}

static void acceptOutlineQuadraticTo(hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float cx, float cy,
                                     float x, float y, void *user_data)
{
    static_cast<OMFontOutline *>(drawdata)->quadraticTo({x, y}, {cx, cy});
}

static void acceptOutlineCubicTo(hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, float cx1, float cy1,
                                 float cx2, float cy2, float x, float y, void *user_data)
{
    static_cast<OMFontOutline *>(drawdata)->cubicTo({x, y}, {cx1, cy1}, {cx2, cy2});
}

static void acceptOutlineClosePath(hb_draw_funcs_t *, void *drawdata, hb_draw_state_t *state, void *user_data)
{
    static_cast<OMFontOutline *>(drawdata)->closePath();
}

hb_draw_funcs_t *drawfuncs = nullptr;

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

        hb_draw_funcs_set_move_to_func(drawfuncs, acceptOutlineMoveTo, nullptr, nullptr);
        hb_draw_funcs_set_line_to_func(drawfuncs, acceptOutlineLineTo, nullptr, nullptr);
        hb_draw_funcs_set_quadratic_to_func(drawfuncs, acceptOutlineQuadraticTo, nullptr, nullptr);
        hb_draw_funcs_set_cubic_to_func(drawfuncs, acceptOutlineCubicTo, nullptr, nullptr);
        hb_draw_funcs_set_close_path_func(drawfuncs, acceptOutlineClosePath, nullptr, nullptr);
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

static void outputOutline(OMFontOutline outline)
{
    for (const auto &op : outline.operations)
    {
        switch (op.type)
        {
        case Move:
            std::cout << "[glyph] <outline> move, x=" << op.target.x << ", y=" << op.target.y << std::endl;
            break;
        case Line:
            std::cout << "[glyph] <outline> line, x=" << op.target.x << ", y=" << op.target.y << std::endl;
            break;
        case Quadratic:
            std::cout << "[glyph] <outline> quadratic, x=" << op.target.x << ", y=" << op.target.y
                      << ", c1x=" << op.control1.x << ", c1y=" << op.control1.y << std::endl;
            break;
        case Cubic:
            std::cout << "[glyph] <outline> cubic, x=" << op.target.x << ", y=" << op.target.y
                      << ", c1x=" << op.control1.x << ", c1y=" << op.control1.y << ", c2x=" << op.control2.x
                      << ", c2y=" << op.control2.y << std::endl;
            break;
        case Close:
            std::cout << "[glyph] <outline> close" << std::endl;
            break;
        }
    }
}

void OMFont::buildGlyph(int charcode, bool uni)
{
    auto font = static_cast<hb_font_t *>(hbFont);

    hb_codepoint_t gly = charcode;
    if (uni)
    {
        hb_font_get_nominal_glyph(font, charcode, &gly);
    }

    auto sc = scale();
    std::cout << "[glyph] scale: " << sc.x << " " << sc.y << std::endl;

    auto pfuncs = hb_paint_funcs_create();
    hb_paint_funcs_set_push_transform_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, float xx, float yx, float xy, float yy, float dx, float dy,
           void *user_data) {
            std::cout << "[glyph] push transform ";
            std::cout << "{" << xx << " " << xy << " " << dx / reinterpret_cast<glm::vec2 *>(user_data)->x << "} ";
            std::cout << "{" << yx << " " << yy << " " << dy / reinterpret_cast<glm::vec2 *>(user_data)->y << "} ";
            std::cout << "{0 0 1}" << std::endl;
        },
        &sc, nullptr);
    hb_paint_funcs_set_pop_transform_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) {
            std::cout << "[glyph] pop transform" << std::endl;
        },
        nullptr, nullptr);
    hb_paint_funcs_set_color_glyph_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_codepoint_t glyph, hb_font_t *font, void *user_data) -> int {
            std::cout << "[glyph] color glyph, glyph=" << glyph << std::endl;
            outputOutline(reinterpret_cast<OMFont *>(user_data)->buildOutline(glyph, false));
            return 0;
        },
        this, nullptr);
    hb_paint_funcs_set_fill_glyph_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_codepoint_t glyph, hb_font_t *font, hb_bool_t is_foreground,
           hb_color_t color, void *user_data) {
            std::cout << "[glyph] fill glyph, is_foreground=" << (int)is_foreground << ", color=" << color
                      << ", glyph=" << glyph << std::endl;
            outputOutline(reinterpret_cast<OMFont *>(user_data)->buildOutline(glyph, false));
        },
        this, nullptr);
    hb_paint_funcs_set_push_clip_glyph_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_codepoint_t glyph, hb_font_t *font, void *user_data) {
            std::cout << "[glyph] push clip glyph, glyph=" << glyph << std::endl;
            outputOutline(reinterpret_cast<OMFont *>(user_data)->buildOutline(glyph, false));
        },
        this, nullptr);
    hb_paint_funcs_set_push_clip_rectangle_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, float xmin, float ymin, float xmax, float ymax, void *user_data) {
            std::cout << "[glyph] push clip rectangle, xmin=" << xmin / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", ymin=" << ymin / reinterpret_cast<glm::vec2 *>(user_data)->y
                      << ", xmax=" << xmax / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", ymax=" << ymax / reinterpret_cast<glm::vec2 *>(user_data)->y << std::endl;
        },
        &sc, nullptr);
    // hb_paint_funcs_set_push_clip_path_start_func
    // hb_paint_funcs_set_push_clip_path_end_func
    hb_paint_funcs_set_pop_clip_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) {
            std::cout << "[glyph] pop clip" << std::endl;
        },
        nullptr, nullptr);
    hb_paint_funcs_set_color_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_bool_t is_foreground, hb_color_t color, void *user_data) {
            std::cout << "[glyph] color, is_foreground=" << (int)is_foreground << ", color=" << color << std::endl;
        },
        nullptr, nullptr);
    hb_paint_funcs_set_image_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_blob_t *image, unsigned int width, unsigned int height,
           hb_tag_t format, float slant, hb_glyph_extents_t *extents, void *user_data) -> int {
            std::cout << "[glyph] image, width=" << width << ", height=" << height << ", format=" << format
                      << std::endl;
            specs::png::OMPngFile f;
            unsigned int length;
            auto data = hb_blob_get_data(image, &length);

            f.parse(std::make_shared<std::istringstream>(std::string(data, length)));
            auto raw = f.fetchData();

            for (auto i = 0; i < f.getWidth() * f.getHeight() * 4; i++)
            {
                std::cout << (int)reinterpret_cast<unsigned char *>(raw)[i] << " ";
            }
            std::cout << std::endl;

            return 0;
        },
        nullptr, nullptr);
    hb_paint_funcs_set_linear_gradient_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_color_line_t *color_line, float x0, float y0, float x1,
           float y1, float x2, float y2, void *user_data) {
            std::cout << "[glyph] linear gradient, x0=" << x0 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", y0=" << y0 / reinterpret_cast<glm::vec2 *>(user_data)->y
                      << ", x1=" << x1 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", y1=" << y1 / reinterpret_cast<glm::vec2 *>(user_data)->y
                      << ", x2=" << x2 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", y2=" << y2 / reinterpret_cast<glm::vec2 *>(user_data)->y << std::endl;
            unsigned int count;
            hb_color_line_get_color_stops(color_line, 0, &count, nullptr);
            std::vector<hb_color_stop_t> stops;
            stops.resize(count);
            hb_color_line_get_color_stops(color_line, 0, &count, stops.data());
            for (auto i = 0; i < count; ++i)
            {
                std::cout << "is_foreground=" << static_cast<int>(stops[i].is_foreground)
                          << ", color=" << stops[i].color << ", offset=" << stops[i].offset << std::endl;
            }
        },
        &sc, nullptr);
    hb_paint_funcs_set_radial_gradient_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_color_line_t *color_line, float x0, float y0, float r0,
           float x1, float y1, float r1, void *user_data) {
            std::cout << "[glyph] radial gradient, x0=" << x0 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", y0=" << y0 / reinterpret_cast<glm::vec2 *>(user_data)->y
                      << ", x1=" << x1 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", y1=" << y1 / reinterpret_cast<glm::vec2 *>(user_data)->y
                      << ", r0x=" << r0 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", r0y=" << r0 / reinterpret_cast<glm::vec2 *>(user_data)->y
                      << ", r1x=" << r1 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", r1y=" << r1 / reinterpret_cast<glm::vec2 *>(user_data)->y << std::endl;
            unsigned int count;
            hb_color_line_get_color_stops(color_line, 0, &count, nullptr);
            std::vector<hb_color_stop_t> stops;
            stops.resize(count);
            hb_color_line_get_color_stops(color_line, 0, &count, stops.data());
            for (auto i = 0; i < count; ++i)
            {
                std::cout << "[glyph] <colorstop> is_foreground=" << static_cast<int>(stops[i].is_foreground)
                          << ", color=" << stops[i].color << ", offset=" << stops[i].offset << std::endl;
            }
        },
        &sc, nullptr);
    hb_paint_funcs_set_sweep_gradient_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_color_line_t *color_line, float x0, float y0,
           float start_angle, float end_angle, void *user_data) {
            std::cout << "[glyph] sweep gradient, x0=" << x0 / reinterpret_cast<glm::vec2 *>(user_data)->x
                      << ", y0=" << y0 / reinterpret_cast<glm::vec2 *>(user_data)->y << ", start_angle=" << start_angle
                      << ", end_angle=" << end_angle << std::endl;
            unsigned int count;
            hb_color_line_get_color_stops(color_line, 0, &count, nullptr);
            std::vector<hb_color_stop_t> stops;
            stops.resize(count);
            hb_color_line_get_color_stops(color_line, 0, &count, stops.data());
            for (auto i = 0; i < count; ++i)
            {
                std::cout << "[glyph] <colorstop> is_foreground=" << static_cast<int>(stops[i].is_foreground)
                          << ", color=" << stops[i].color << ", offset=" << stops[i].offset << std::endl;
            }
        },
        &sc, nullptr);
    hb_paint_funcs_set_push_group_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, void *user_data) {
            std::cout << "[glyph] push group" << std::endl;
        },
        nullptr, nullptr);
    hb_paint_funcs_set_push_group_for_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_paint_composite_mode_t mode, void *user_data) {
            std::cout << "[glyph] push group for, mode=" << mode << std::endl;
        },
        nullptr, nullptr);
    hb_paint_funcs_set_pop_group_func(
        pfuncs,
        [](hb_paint_funcs_t *funcs, void *paint_data, hb_paint_composite_mode_t mode, void *user_data) {
            std::cout << "[glyph] pop group, mode=" << mode << std::endl;
        },
        nullptr, nullptr);

    hb_font_paint_glyph(font, gly, pfuncs, nullptr, 0, 123456);
    hb_paint_funcs_destroy(pfuncs);
}

OMFont::~OMFont()
{
    hb_font_destroy(static_cast<hb_font_t *>(hbFont));
    hb_face_destroy(static_cast<hb_face_t *>(hbFace));
}

} // namespace openminecraft::geom
