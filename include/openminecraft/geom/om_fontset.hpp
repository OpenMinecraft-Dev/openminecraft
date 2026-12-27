#ifndef OM_FONTSET_HPP
#define OM_FONTSET_HPP

#include "glm/ext/vector_float2.hpp"
#include "openminecraft/geom/om_font.hpp"
#include "openminecraft/log/om_log_common.hpp"
#include <string>
#include <vector>
#include <memory>
namespace openminecraft::geom
{
struct OMFontSetShapeResult
{
    OMFont *font;
    uint32_t fontId;
    uint32_t glyphId;
    glm::vec2 position;
    glm::vec2 size;
    // Byte range in the source string that produced this glyph.  HarfBuzz
    // clusters can cover several Unicode codepoints (ZWJ emoji, flags,
    // combining marks, ligatures), so editing must use these ranges instead
    // of assuming one glyph == one codepoint.
    uint32_t clusterBegin = 0;
    uint32_t clusterEnd = 0;
};
class OMFontSet
{
  public:
    OMFontSet() : logger("OMFontSet", this)
    {
    }
    ~OMFontSet() = default;

    auto shape(std::string s) -> std::vector<OMFontSetShapeResult>;

    // Sorted byte offsets of visual character clusters in s.  Starts with 0
    // and ends with s.size(); complex clusters contribute only their outer
    // boundaries, never boundaries inside the cluster.
    auto clusterBoundaries(const std::string &s) const -> std::vector<size_t>;

    // Pen advance width of the string (relative to the first glyph's ink),
    // including trailing spaces and advances that carry no visible ink.
    auto advance(std::string s) -> float;
    auto compile(OMFontSetShapeResult) -> std::vector<uint32_t>;
    auto bound(std::vector<OMFontSetShapeResult>) -> glm::vec2;

    std::vector<std::shared_ptr<OMFont>> fontList;

  private:
    log::OMLogger logger;
};
} // namespace openminecraft::geom

#endif
