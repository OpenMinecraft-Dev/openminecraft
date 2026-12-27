#ifndef OMFG_GLSL
#define OMFG_GLSL

// ============================================================
// Data structures
// ============================================================
struct OMFGMetadata
{
    uint magic;
    uint objectTableOffset;
    vec4 bbox; // [xmin, xmax, ymin, ymax]
    uint commandCount;
};

struct OMFGCommand
{
    int transformOffset; // texel -> 6-float M_inv
    uint type;           // 0..5; 0xff means invalid / end of stream
    uint clipCount;      // number of clip ids
    int clipBaseOffset;  // texel offset of clipIds[]
    int payloadOffset;   // texel offset of payload
    int nextOffset;      // texel offset of next command; >= endOffset means end
};

struct OMFGOutlineHeader
{
    vec4 bbox;      // [xmin, xmax, ymin, ymax]
    int curveCount; // number of subpaths (contours)
    int curvesBase; // texel offset of curves[]
    int beginBase;  // texel offset of beginPoints[]
    int segBase;    // texel offset of segments[]
    int totalSegs;  // total number of segments across all subpaths
    int endOffset;  // end texel of the whole outline object
};

struct OMFGImageHeader
{
    int width;
    int height;
    int pixelsBase; // texel offset of pixels[]
    int endOffset;  // end texel of the image object
};

struct OMFGStopsHeader
{
    int count;      // number of color stops
    int stopsBase;  // texel offset of stops[]
    int endOffset;  // end texel of the stops object
    int extentType; // 0 for pad, 1 for repeat, 2 for reflect
};

struct OMFGStop
{
    uint color; // hb_color_t = HB_COLOR(b, g, r, a)
    float offset;
    uint isForeground;
};

// ============================================================
// Header / Metadata
// ============================================================
OMFGMetadata omfg_parseMetadata(in samplerBuffer gbuf, int glyphStartTexel)
{
    OMFGMetadata m;
    m.magic = floatBitsToUint(texelFetch(gbuf, glyphStartTexel + 0).r);
    m.objectTableOffset = floatBitsToUint(texelFetch(gbuf, glyphStartTexel + 1).r);
    m.bbox = vec4(texelFetch(gbuf, glyphStartTexel + 2).r, texelFetch(gbuf, glyphStartTexel + 3).r,
                  texelFetch(gbuf, glyphStartTexel + 4).r, texelFetch(gbuf, glyphStartTexel + 5).r);
    m.commandCount = floatBitsToUint(texelFetch(gbuf, glyphStartTexel + 6).r);
    return m;
}

// Command region start (relative to glyph start). Commands are always at texel 7.
int omfg_commandStart(int glyphStartTexel)
{
    return glyphStartTexel + 7;
}
int omfg_commandEnd(in OMFGMetadata meta, int glyphStartTexel)
{
    return glyphStartTexel + int(meta.objectTableOffset);
}

// ============================================================
// Object table
// ============================================================
// Returns the texel offset of an object. Returns 0xffffffff on failure.
uint omfg_parseObjectOffset(in samplerBuffer gbuf, int glyphStartTexel, uint objectTableOffset, int objid)
{
    // Lower bound check: objid < 0 must fail without relying on
    // int->uint implicit conversion (whose behaviour varies by driver).
    if (objid < 0)
        return 0xffffffffu;

    int baseOffset = glyphStartTexel + int(objectTableOffset);
    uint count = floatBitsToUint(texelFetch(gbuf, baseOffset).r);

    // objid is known to be >= 0 now, so the uint cast is safe.
    if (uint(objid) >= count)
        return 0xffffffffu;

    return uint(glyphStartTexel) + floatBitsToUint(texelFetch(gbuf, baseOffset + 1 + objid).r);
}

// ============================================================
// Command iteration
// ============================================================
// Reads one command at 'offset' and fills 'cmd'.
// Returns the texel offset of the next command, or 0xffffffffu when the
// stream ends (in which case cmd.type is set to 0xff).
uint omfg_iterateCommand(in samplerBuffer gbuf, int offset, int endOffset, out OMFGCommand cmd)
{
    if (offset < 0 || offset >= endOffset)
    {
        cmd.transformOffset = 0;
        cmd.type = 0xffu;
        cmd.clipCount = 0u;
        cmd.clipBaseOffset = offset;
        cmd.payloadOffset = offset;
        cmd.nextOffset = offset;
        return 0xffffffffu;
    }

    cmd.transformOffset = int(floatBitsToUint(texelFetch(gbuf, offset + 0).r));

    // flags: low 24 bits = clipCount, high 8 bits = command type
    uint flags = floatBitsToUint(texelFetch(gbuf, offset + 1).r);
    cmd.type = (flags >> 24) & 0xffu;
    cmd.clipCount = flags & 0xffffffu;

    cmd.clipBaseOffset = offset + 2;
    cmd.payloadOffset = offset + 2 + int(cmd.clipCount);

    // Per-type payload size in texels:
    //   0: FillGlyph      -> object, color, isForeground       (3)
    //   1: FillColor      -> color, isForeground               (2)
    //   2: Image          -> object, slant                     (2)
    //   3: LinearGradient -> object, x0..y2                    (7)
    //   4: SweepGradient  -> object, x0, y0, startA, endA      (5)
    //   5: RadialGradient -> object, x0..y1, r0x..r1y          (9)
    //   6: PushGroup      -> mode                              (1)
    //   7: PopGroup       -> (none)                            (0)
    int payloadSize = 0;
    if (cmd.type == 0u)
        payloadSize = 3;
    else if (cmd.type == 1u)
        payloadSize = 2;
    else if (cmd.type == 2u)
        payloadSize = 2;
    else if (cmd.type == 3u)
        payloadSize = 7;
    else if (cmd.type == 4u)
        payloadSize = 5;
    else if (cmd.type == 5u)
        payloadSize = 9;
    else if (cmd.type == 6u)
        payloadSize = 1;

    cmd.nextOffset = cmd.payloadOffset + payloadSize;

    if (cmd.nextOffset >= endOffset)
        return 0xffffffffu;
    return uint(cmd.nextOffset);
}

struct OMFGCommandArgLinearGradient
{
    int object;
    float x0, y0, x1, y1, x2, y2;
};

struct OMFGCommandArgFillGlyph
{
    int object;
    uint color;
    uint isForeground;
};

struct OMFGCommandArgRadialGradient
{
    int object;
    float x0, y0, x1, y1;
    float r0x, r0y;
    float r1x, r1y;
};

struct OMFGCommandArgFillColor
{
    uint color;
    uint isForeground;
};

int omfg_parseCmdArgi(in samplerBuffer gbuf, OMFGCommand cmd, int off)
{
    return floatBitsToInt(texelFetch(gbuf, cmd.payloadOffset + off).r);
}
uint omfg_parseCmdArgui(in samplerBuffer gbuf, OMFGCommand cmd, int off)
{
    return floatBitsToUint(texelFetch(gbuf, cmd.payloadOffset + off).r);
}
float omfg_parseCmdArgf(in samplerBuffer gbuf, OMFGCommand cmd, int off)
{
    return texelFetch(gbuf, cmd.payloadOffset + off).r;
}

OMFGCommandArgFillColor omfg_parseCmdArgFillColor(in samplerBuffer gbuf, OMFGCommand cmd)
{
    OMFGCommandArgFillColor args;
    args.color = omfg_parseCmdArgui(gbuf, cmd, 0);
    args.isForeground = omfg_parseCmdArgui(gbuf, cmd, 1);
    return args;
}

OMFGCommandArgFillGlyph omfg_parseCmdArgFillGlyph(in samplerBuffer gbuf, OMFGCommand cmd)
{
    OMFGCommandArgFillGlyph args;
    args.object = omfg_parseCmdArgi(gbuf, cmd, 0);
    args.color = omfg_parseCmdArgui(gbuf, cmd, 1);
    args.isForeground = omfg_parseCmdArgui(gbuf, cmd, 2);
    return args;
}

OMFGCommandArgRadialGradient omfg_parseCmdArgRadialGradient(in samplerBuffer gbuf, OMFGCommand cmd)
{
    OMFGCommandArgRadialGradient args;
    args.object = omfg_parseCmdArgi(gbuf, cmd, 0);
    args.x0 = omfg_parseCmdArgf(gbuf, cmd, 1);
    args.y0 = omfg_parseCmdArgf(gbuf, cmd, 2);
    args.x1 = omfg_parseCmdArgf(gbuf, cmd, 3);
    args.y1 = omfg_parseCmdArgf(gbuf, cmd, 4);
    args.r0x = omfg_parseCmdArgf(gbuf, cmd, 5);
    args.r0y = omfg_parseCmdArgf(gbuf, cmd, 6);
    args.r1x = omfg_parseCmdArgf(gbuf, cmd, 7);
    args.r1y = omfg_parseCmdArgf(gbuf, cmd, 8);

    return args;
}

OMFGCommandArgLinearGradient omfg_parseCmdArgLinearGradient(in samplerBuffer gbuf, OMFGCommand cmd)
{
    OMFGCommandArgLinearGradient args;
    args.object = omfg_parseCmdArgi(gbuf, cmd, 0);
    args.x0 = omfg_parseCmdArgf(gbuf, cmd, 1);
    args.y0 = omfg_parseCmdArgf(gbuf, cmd, 2);
    args.x1 = omfg_parseCmdArgf(gbuf, cmd, 3);
    args.y1 = omfg_parseCmdArgf(gbuf, cmd, 4);
    args.x2 = omfg_parseCmdArgf(gbuf, cmd, 5);
    args.y2 = omfg_parseCmdArgf(gbuf, cmd, 6);

    return args;
}

int omfg_objectType(in samplerBuffer gbuf, int objOffset)
{
    return floatBitsToInt(texelFetch(gbuf, objOffset).r);
}

// ============================================================
// Clip ids iteration
// ============================================================
// Iterates the clipIds[] array of one command.
// Returns false when idx is out of range.
bool omfg_iterateClipId(in samplerBuffer gbuf, int clipBaseOffset, int idx, int clipCount, out uint clipId)
{
    if (idx < 0 || idx >= clipCount)
    {
        clipId = 0xffffffffu;
        return false;
    }
    clipId = floatBitsToUint(texelFetch(gbuf, clipBaseOffset + idx).r);
    return true;
}

// ============================================================
// Object: Rect (tag 1)
// ============================================================
// Layout: tag(1) + bbox[4]
// NOTE: rect bbox order is [xmin, ymin, xmax, ymax], which is DIFFERENT
// from the glyph/outline bbox order ([xmin, xmax, ymin, ymax]).
// This reflects the HarfBuzz push_clip_rectangle callback native order.
vec4 omfg_parseRect(in samplerBuffer gbuf, int objOffset)
{
    return vec4(texelFetch(gbuf, objOffset + 1).r, texelFetch(gbuf, objOffset + 2).r, texelFetch(gbuf, objOffset + 3).r,
                texelFetch(gbuf, objOffset + 4).r);
}

// ============================================================
// Object: Outline (tag 0)
// ============================================================
// Layout: tag(1) + bbox[4] + curveCount(1) + curves[curveCount]
//         + beginPoints[curveCount * 2] + segments[totalSegs * 4]
OMFGOutlineHeader omfg_parseOutline(in samplerBuffer gbuf, int objOffset)
{
    OMFGOutlineHeader o;
    o.bbox = vec4(texelFetch(gbuf, objOffset + 1).r, texelFetch(gbuf, objOffset + 2).r,
                  texelFetch(gbuf, objOffset + 3).r, texelFetch(gbuf, objOffset + 4).r);
    o.curveCount = int(floatBitsToUint(texelFetch(gbuf, objOffset + 5).r));
    o.curvesBase = objOffset + 6;
    o.beginBase = o.curvesBase + o.curveCount;
    o.segBase = o.beginBase + o.curveCount * 2;

    // Sum curve segment counts to get totalSegs.
    // Dynamic loop bound is legal in GLSL ES 3.0 and GL 3.3+.
    int total = 0;
    for (int i = 0; i < o.curveCount; i++)
    {
        total += int(floatBitsToUint(texelFetch(gbuf, o.curvesBase + i).r));
    }
    o.totalSegs = total;
    o.endOffset = o.segBase + total * 4;
    return o;
}

// ---- curves[] iteration ----
// Each element is one uint: the segment count of that subpath.
bool omfg_iterateCurve(in samplerBuffer gbuf, int curvesBase, int idx, int curveCount, out int segCount)
{
    if (idx < 0 || idx >= curveCount)
    {
        segCount = 0;
        return false;
    }
    segCount = int(floatBitsToUint(texelFetch(gbuf, curvesBase + idx).r));
    return true;
}

// ---- beginPoints[] iteration ----
// Each element is 2 floats: (x, y) start point of that subpath.
bool omfg_iterateBeginPoint(in samplerBuffer gbuf, int beginBase, int idx, int curveCount, out vec2 begin)
{
    if (idx < 0 || idx >= curveCount)
    {
        begin = vec2(0.0);
        return false;
    }
    int o = beginBase + idx * 2;
    begin = vec2(texelFetch(gbuf, o).r, texelFetch(gbuf, o + 1).r);
    return true;
}

// ---- segments[] iteration ----
// Each element is 4 floats: (tx, ty, cx, cy).
// A control point of (INF, INF) means a straight LineTo.
// Otherwise the segment is a Quadratic Bézier (one control point).
// Cubic Béziers are pre-converted to quadratics at compile time.
bool omfg_iterateSegment(in samplerBuffer gbuf, int segBase, int idx, int totalSegs, out vec2 target, out vec2 control)
{
    if (idx < 0 || idx >= totalSegs)
    {
        target = vec2(0.0);
        control = vec2(0.0);
        return false;
    }
    int o = segBase + idx * 4;
    target = vec2(texelFetch(gbuf, o + 0).r, texelFetch(gbuf, o + 1).r);
    control = vec2(texelFetch(gbuf, o + 2).r, texelFetch(gbuf, o + 3).r);
    return true;
}

// ============================================================
// Object: Image (tag 2)
// ============================================================
// Layout: tag(1) + width(1) + height(1) + pixels[width * height] (RGBA8 packed)
OMFGImageHeader omfg_parseImage(in samplerBuffer gbuf, int objOffset)
{
    OMFGImageHeader h;
    h.width = int(floatBitsToUint(texelFetch(gbuf, objOffset + 1).r));
    h.height = int(floatBitsToUint(texelFetch(gbuf, objOffset + 2).r));
    h.pixelsBase = objOffset + 3;
    h.endOffset = h.pixelsBase + h.width * h.height;
    return h;
}

// ---- pixels[] fetch ----
// Fetches one pixel by 2D coordinate (x, y) in image space.
// Each pixel is stored as one uint32 with packed RGBA8:
//   byte 3 (MSB) = R, byte 2 = G, byte 1 = B, byte 0 (LSB) = A.
// Returns vec4 in [0, 1]. Returns false when (x, y) is out of range.
//
// This is a random-access fetch (not sequential iteration), so the
// function is named `fetch` to reflect its semantics. Internally the
// linear index is computed as `y * width + x`.
//
// `width` and `height` come from OMFGImageHeader.
bool omfg_fetchImagePixel(in samplerBuffer gbuf, int pixelsBase, int width, int height, int x, int y, out vec4 rgba)
{
    if (x < 0 || x >= width || y < 0 || y >= height)
    {
        rgba = vec4(0.0);
        return false;
    }

    int idx = y * width + x;
    uint raw = floatBitsToUint(texelFetch(gbuf, pixelsBase + idx).r);

    rgba = vec4(float((raw >> 24) & 0xffu) / 255.0, float((raw >> 16) & 0xffu) / 255.0,
                float((raw >> 8) & 0xffu) / 255.0, float(raw & 0xffu) / 255.0);
    return true;
}

vec4 omfg_sampleImage(in samplerBuffer gbuf, int pixelsBase, int width, int height, vec2 uv)
{
    if (width <= 0 || height <= 0)
        return vec4(0.0);

    vec2 p = uv * vec2(float(width), float(height)) - vec2(0.5);

    p = clamp(p, vec2(0.0), vec2(float(width - 1), float(height - 1)));

    vec2 base = floor(p);
    vec2 f = p - base;

    int x0 = int(base.x);
    int y0 = int(base.y);

    vec4 c00, c10, c01, c11;
    omfg_fetchImagePixel(gbuf, pixelsBase, width, height, x0, y0, c00);
    omfg_fetchImagePixel(gbuf, pixelsBase, width, height, x0 + 1, y0, c10);
    omfg_fetchImagePixel(gbuf, pixelsBase, width, height, x0, y0 + 1, c01);
    omfg_fetchImagePixel(gbuf, pixelsBase, width, height, x0 + 1, y0 + 1, c11);

    vec4 topRow = mix(c00, c10, f.x);
    vec4 botRow = mix(c01, c11, f.x);
    return mix(topRow, botRow, f.y);
}

// ============================================================
// Object: Stops (tag 3)
// ============================================================
// Layout: tag(1) + count(1) + stops[count * 3]
// Each stop takes 3 texels: color (u32), offset (f32), isForeground (u32).
OMFGStopsHeader omfg_parseStops(in samplerBuffer gbuf, int objOffset)
{
    OMFGStopsHeader h;
    h.count = int(floatBitsToUint(texelFetch(gbuf, objOffset + 1).r)) & 0x3fffffff;
    h.extentType = int(floatBitsToUint(texelFetch(gbuf, objOffset + 1).r)) >> 30;
    h.stopsBase = objOffset + 2;
    h.endOffset = h.stopsBase + h.count * 3;
    return h;
}

// ---- stops[] iteration ----
bool omfg_iterateStop(in samplerBuffer gbuf, int stopsBase, int idx, int count, out OMFGStop stop)
{
    if (idx < 0 || idx >= count)
    {
        stop.color = 0u;
        stop.offset = 0.0;
        stop.isForeground = 0u;
        return false;
    }
    int o = stopsBase + idx * 3;
    stop.color = floatBitsToUint(texelFetch(gbuf, o + 0).r);
    stop.offset = texelFetch(gbuf, o + 1).r;
    stop.isForeground = floatBitsToUint(texelFetch(gbuf, o + 2).r);
    return true;
}

// ============================================================
// Transform
// ============================================================
// Reads a 6-float transform matrix from transformOffset.
// Storage order is [xx, yx, dx, xy, yy, dy].
//
// Returns a column-major mat3 representing M_inv (world -> local):
//
//     M_inv = | xx  xy  dx |
//             | yx  yy  dy |
//             |  0   0   1 |
//
// This is the INVERSE of the cumulative local->world transform, so that
// shader code can sample SDF / gradient at the correct local coordinate:
//     vec2 local_p = (M_inv * vec3(world_p, 1.0)).xy;
mat3 omfg_parseTransform(in samplerBuffer gbuf, int glyphStartTexel, int transformOffset)
{
    // Transform offsets in the command table are relative to the glyph start.
    int base = glyphStartTexel + transformOffset;
    float xx = texelFetch(gbuf, base + 0).r;
    float yx = texelFetch(gbuf, base + 1).r;
    float dx = texelFetch(gbuf, base + 2).r;
    float xy = texelFetch(gbuf, base + 3).r;
    float yy = texelFetch(gbuf, base + 4).r;
    float dy = texelFetch(gbuf, base + 5).r;

    // mat3() takes column-major args:
    //   col0 = (xx, yx, 0)
    //   col1 = (xy, yy, 0)
    //   col2 = (dx, dy, 1)
    // so that M_inv * vec3(w.x, w.y, 1) yields
    //   (xx*w.x + xy*w.y + dx,  yx*w.x + yy*w.y + dy,  1)
    return mat3(xx, yx, 0.0, xy, yy, 0.0, dx, dy, 1.0);
}

// Applies M_inv to a world-space point, yielding local-space coordinates.
vec2 omfg_applyInverse(mat3 M_inv, vec2 world_p)
{
    return (M_inv * vec3(world_p, 1.0)).xy;
}

// Decodes hb_color_t (0xAABBGGRR = HB_COLOR(b, g, r, a)) to vec4 RGBA.
// When isForeground=1, substitutes the caller's foreground RGB while
// keeping the alpha channel encoded in the low byte of 'color'.
vec4 omfg_resolveColor(uint color, uint isForeground, vec4 foreground)
{
    if (isForeground != 0u)
    {
        return foreground;
    }
    return vec4(pow(float((color >> 8) & 0xffu) / 255.0, 2.2),  // R
                pow(float((color >> 16) & 0xffu) / 255.0, 2.2), // G
                pow(float((color >> 24) & 0xffu) / 255.0, 2.2), // B
                pow(float(color & 0xffu) / 255.0, 2.2)          // A
    );
}

const int comp_clear = 0;
const int comp_src = 1;
const int comp_dest = 2;
const int comp_src_over = 3;
const int comp_dest_over = 4;
const int comp_src_in = 5;
const int comp_dest_in = 6;
const int comp_src_out = 7;
const int comp_dest_out = 8;
const int comp_src_atop = 9;
const int comp_dest_atop = 10;
const int comp_xor = 11;
const int comp_plus = 12;
const int comp_screen = 13;
const int comp_overlay = 14;
const int comp_darken = 15;
const int comp_lighten = 16;
const int comp_color_dodge = 17;
const int comp_color_burn = 18;
const int comp_hard_light = 19;
const int comp_soft_light = 20;
const int comp_difference = 21;
const int comp_exclusion = 22;
const int comp_multiply = 23;
const int comp_hsl_hue = 24;
const int comp_hsl_sat = 25;
const int comp_hsl_color = 26;
const int comp_hsl_lum = 27;

#endif