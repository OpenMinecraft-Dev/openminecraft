#!/usr/bin/env python3
"""
visualize_hb_paint.py — HarfBuzz COLRv1 + CBDT 位图 emoji 渲染
支持事件：
- scale / push|pop transform / push|pop clip (rect|glyph)
- radial_gradient / linear_gradient (imshow)
- fill_glyph outline
- color (独立 PaintSolid：在当前 clip 区域内填充纯色)
- image (CBDT 位图 emoji，RGBA 原始数据)
"""
import re
import argparse
from collections import Counter

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon, PathPatch
from matplotlib.path import Path
from matplotlib.transforms import Affine2D


# ============================================================
# 颜色 / 变换
# ============================================================
def hb_color_to_rgba(c):
    b = (c >> 24) & 0xFF
    g = (c >> 16) & 0xFF
    r = (c >> 8) & 0xFF
    a = c & 0xFF
    return (r / 255.0, g / 255.0, b / 255.0, a / 255.0)


class Transform:
    def __init__(self, m=None):
        self.m = np.eye(3) if m is None else np.array(m, dtype=float)

    def compose(self, other):
        return Transform(self.m @ other.m)

    def apply(self, pts):
        pts = np.asarray(pts, dtype=float)
        single = pts.ndim == 1
        if single:
            pts = pts[None, :]
        out = np.empty_like(pts)
        out[:, 0] = self.m[0, 0] * pts[:, 0] + self.m[0, 1] * pts[:, 1] + self.m[0, 2]
        out[:, 1] = self.m[1, 0] * pts[:, 0] + self.m[1, 1] * pts[:, 1] + self.m[1, 2]
        return out[0] if single else out

    def to_affine2d(self):
        return Affine2D().from_values(
            self.m[0, 0], self.m[1, 0],
            self.m[0, 1], self.m[1, 1],
            self.m[0, 2], self.m[1, 2],
        )


# ============================================================
# 日志解析
# ============================================================
_KV = re.compile(r'(\w+)=([\-\d\.eE+]+)')


def _parse_image_bytes(line, width, height):
    text = line.strip()
    if text.startswith('[glyph]'):
        text = text[7:].strip()
    text = text.replace(',', ' ')
    try:
        vals = np.fromstring(text, sep=' ', dtype=np.float32)
    except Exception:
        vals = np.array([], dtype=np.float32)
    expected = width * height * 4
    if vals.size != expected:
        try:
            vals = np.array(text.split(), dtype=np.float32)
        except Exception:
            vals = np.array([], dtype=np.float32)
    if vals.size != expected:
        print(f"[warn] image data size: got {vals.size}, expected {expected}")
        return None
    return np.clip(vals, 0, 255).astype(np.uint8).reshape(height, width, 4)


def parse_log(path):
    events = []
    current_gradient = None
    outline_ctx = None

    def flush_outline():
        nonlocal outline_ctx
        if outline_ctx is not None:
            kind, ops, extra = outline_ctx
            if kind == 'fill' and ops:
                events.append(('fill_outline', {'ops': ops, 'color': extra}))
            elif kind == 'clip_glyph' and ops:
                extra['ops'] = ops
            outline_ctx = None

    with open(path, 'r', encoding='utf-8') as f:
        lines = f.readlines()

    i = 0
    while i < len(lines):
        raw = lines[i].strip()
        i += 1
        if not raw:
            continue
        body = raw[7:].strip() if raw.startswith('[glyph]') else raw
        if not body:
            continue

        if body.startswith('<outline>'):
            if outline_ctx is not None:
                _, ops, _ = outline_ctx
                kv = dict(_KV.findall(body))
                if ' move,' in body:
                    ops.append(('move', float(kv['x']), float(kv['y'])))
                elif ' line,' in body:
                    ops.append(('line', float(kv['x']), float(kv['y'])))
                elif ' quadratic,' in body:
                    ops.append(('quad', float(kv['x']), float(kv['y']),
                                float(kv['c1x']), float(kv['c1y'])))
                elif ' cubic,' in body:
                    ops.append(('cubic', float(kv['x']), float(kv['y']),
                                float(kv['c1x']), float(kv['c1y']),
                                float(kv['c2x']), float(kv['c2y'])))
                elif body.endswith('close'):
                    ops.append(('close',))
            continue

        flush_outline()

        if body.startswith('<colorstop>'):
            if current_gradient is not None:
                kv = dict(_KV.findall(body))
                current_gradient['stops'].append({
                    'is_foreground': int(float(kv['is_foreground'])),
                    'color': int(float(kv['color'])),
                    'offset': float(kv['offset']),
                })
            continue

        current_gradient = None

        if body.startswith('scale:'):
            p = body.split()
            events.append(('scale', {'x': float(p[1]), 'y': float(p[2])}))

        elif body.startswith('push transform'):
            braces = re.findall(r'\{([^}]*)\}', body)
            if len(braces) >= 3:
                m = np.array([[float(x) for x in b.split()] for b in braces[:3]])
                events.append(('push_transform', {'m': m}))

        elif body.startswith('pop transform'):
            events.append(('pop_transform', {}))

        elif body.startswith('push clip rectangle'):
            kv = dict(_KV.findall(body))
            events.append(('push_clip_rect', {
                'xmin': float(kv['xmin']), 'ymin': float(kv['ymin']),
                'xmax': float(kv['xmax']), 'ymax': float(kv['ymax']),
            }))

        elif body.startswith('push clip glyph'):
            kv = dict(_KV.findall(body))
            ev_data = {'glyph': int(float(kv['glyph'])), 'ops': None}
            events.append(('push_clip_glyph', ev_data))
            outline_ctx = ('clip_glyph', [], ev_data)

        elif body.startswith('pop clip'):
            events.append(('pop_clip', {}))

        elif body.startswith('radial gradient'):
            kv = dict(_KV.findall(body))
            ev = ('radial_gradient', {
                'x0': float(kv['x0']), 'y0': float(kv['y0']),
                'x1': float(kv['x1']), 'y1': float(kv['y1']),
                'r0': float(kv['r0x']), 'r1': float(kv['r1x']),
                'stops': [],
            })
            current_gradient = ev[1]
            events.append(ev)

        elif body.startswith('linear gradient'):
            kv = dict(_KV.findall(body))
            ev = ('linear_gradient', {
                'x0': float(kv['x0']), 'y0': float(kv['y0']),
                'x1': float(kv['x1']), 'y1': float(kv['y1']),
                'x2': float(kv['x2']), 'y2': float(kv['y2']),
                'stops': [],
            })
            current_gradient = ev[1]
            events.append(ev)

        elif body.startswith('fill glyph'):
            kv = dict(_KV.findall(body))
            is_fg = int(float(kv['is_foreground']))
            color = int(float(kv['color']))
            if is_fg:
                c = (0, 0, 0, 1)          # 前景色
            else:
                c = hb_color_to_rgba(color)
            outline_ctx = ('fill', [], c)

        elif body.startswith('color glyph'):
            outline_ctx = ('color', [], None)

        elif body.startswith('color,'):
            # ✅ 独立 PaintSolid：在当前 clip 区域内填纯色
            kv = dict(_KV.findall(body))
            is_fg = int(float(kv['is_foreground']))
            color = int(float(kv['color']))
            if is_fg and color == 0:
                c = (0, 0, 0, 0)
            elif is_fg:
                c = (0, 0, 0, 1)
            else:
                c = hb_color_to_rgba(color)
            events.append(('color', {'color': c}))

        elif body.startswith('image,'):
            kv = dict(_KV.findall(body))
            width = int(float(kv['width']))
            height = int(float(kv['height']))
            fmt = int(float(kv.get('format', 0)))

            img = None
            if i < len(lines):
                img = _parse_image_bytes(lines[i], width, height)
                i += 1
                if img is None:
                    print(f"[warn] image data line skipped (line {i})")

            events.append(('image', {
                'width': width, 'height': height,
                'format': fmt, 'data': img,
            }))

    flush_outline()
    return events


# ============================================================
# Stops / ramp
# ============================================================
def build_stops(raw):
    out = []
    for s in raw:
        col = (0.0, 0.0, 0.0, 1.0) if s['is_foreground'] else hb_color_to_rgba(s['color'])
        out.append((s['offset'], col))
    out.sort(key=lambda x: x[0])
    return out


def eval_ramp(t, stops, lut=256):
    if not stops:
        return np.zeros(t.shape + (4,))
    offs = [s[0] for s in stops]
    cols = [s[1] for s in stops]
    table = np.zeros((lut, 4))
    for i in range(lut):
        tt = i / (lut - 1)
        if tt <= offs[0]:
            table[i] = cols[0]
        elif tt >= offs[-1]:
            table[i] = cols[-1]
        else:
            for k in range(len(offs) - 1):
                if offs[k] <= tt <= offs[k + 1]:
                    u = (tt - offs[k]) / max(offs[k + 1] - offs[k], 1e-12)
                    table[i] = [cols[k][j] * (1 - u) + cols[k + 1][j] * u
                                for j in range(4)]
                    break
    idx = np.clip((t * (lut - 1)).astype(int), 0, lut - 1)
    return table[idx]


# ============================================================
# 公共：outline → Path
# ============================================================
def outline_to_path(ops, transform, scale):
    verts, codes = [], []
    last_move = None

    def to_world(px, py):
        em_p = np.array([px / scale[0], py / scale[1]])
        return transform.apply(em_p)

    for op in ops:
        if op[0] == 'move':
            w = to_world(op[1], op[2])
            verts.append((w[0], w[1])); codes.append(Path.MOVETO)
            last_move = (w[0], w[1])
        elif op[0] == 'line':
            w = to_world(op[1], op[2])
            verts.append((w[0], w[1])); codes.append(Path.LINETO)
        elif op[0] == 'quad':
            wc = to_world(op[3], op[4]); w = to_world(op[1], op[2])
            verts.append((wc[0], wc[1])); codes.append(Path.CURVE3)
            verts.append((w[0], w[1]));   codes.append(Path.CURVE3)
        elif op[0] == 'cubic':
            wc1 = to_world(op[3], op[4]); wc2 = to_world(op[5], op[6])
            w = to_world(op[1], op[2])
            verts.append((wc1[0], wc1[1])); codes.append(Path.CURVE4)
            verts.append((wc2[0], wc2[1])); codes.append(Path.CURVE4)
            verts.append((w[0], w[1]));     codes.append(Path.CURVE4)
        elif op[0] == 'close':
            if last_move is not None:
                verts.append(last_move); codes.append(Path.CLOSEPOLY)

    if not verts:
        return None
    return Path(np.array(verts), codes)


# ============================================================
# Glyph 轮廓加载（fallback）
# ============================================================
def load_glyph_outline(font_path, glyph_id):
    if font_path is None:
        return None
    try:
        from fontTools.ttLib import TTFont
        from fontTools.pens.recordingPen import RecordingPen
        font = TTFont(font_path)
        order = font.getGlyphOrder()
        if not (0 <= glyph_id < len(order)):
            return None
        pen = RecordingPen()
        font.getGlyphSet()[order[glyph_id]].draw(pen)
        verts, codes = [], []
        for op, args in pen.value:
            if op == 'moveTo':
                verts.append(args[0]); codes.append(Path.MOVETO)
            elif op == 'lineTo':
                verts.append(args[0]); codes.append(Path.LINETO)
            elif op == 'curveTo':
                for a in args:
                    verts.append(a); codes.append(Path.CURVE4)
            elif op == 'qCurveTo':
                if len(args) == 1:
                    verts.append(args[0]); codes.append(Path.LINETO)
                else:
                    for i in range(len(args) - 1):
                        ctrl = args[i]; nxt = args[i + 1]
                        if i < len(args) - 2:
                            mid = ((nxt[0] + ctrl[0]) / 2, (nxt[1] + ctrl[1]) / 2)
                            verts.append(ctrl); codes.append(Path.CURVE3)
                            verts.append(mid);  codes.append(Path.CURVE3)
                        else:
                            verts.append(ctrl); codes.append(Path.CURVE3)
                            verts.append(nxt);  codes.append(Path.CURVE3)
            elif op == 'closePath':
                if verts:
                    verts.append(verts[0]); codes.append(Path.CLOSEPOLY)
        return (np.array(verts, dtype=float), codes) if verts else None
    except ImportError:
        pass
    except Exception as e:
        print(f"[warn] fontTools: {e}")
    return None


# ============================================================
# Clip patch
# ============================================================
def make_clip_patch(clip_stack, scale, ax, current_transform, font_path=None):
    if not clip_stack:
        return None

    for kind, cdata, clip_xform in reversed(clip_stack):
        if kind == 'glyph':
            ops = cdata.get('ops')
            if ops:
                world_path = outline_to_path(ops, current_transform, scale)
                if world_path is not None:
                    patch = PathPatch(world_path, facecolor='none', edgecolor='none')
                    ax.add_patch(patch)
                    return patch
            if font_path is not None:
                result = load_glyph_outline(font_path, cdata['glyph'])
                if result:
                    verts, codes = result
                    em_verts = verts / np.array([scale[0], scale[1]])
                    wv = current_transform.apply(em_verts)
                    patch = PathPatch(Path(wv, codes), facecolor='none', edgecolor='none')
                    ax.add_patch(patch)
                    return patch

    for kind, cdata, clip_xform in reversed(clip_stack):
        if kind == 'rect':
            corners = np.array([
                [cdata['xmin'], cdata['ymin']],
                [cdata['xmax'], cdata['ymin']],
                [cdata['xmax'], cdata['ymax']],
                [cdata['xmin'], cdata['ymax']],
            ])
            world = clip_xform.apply(corners)
            patch = Polygon(world, closed=True, facecolor='none', edgecolor='none')
            ax.add_patch(patch)
            return patch

    return None


def _clip_bbox_local(clip_patch, transform):
    if clip_patch is None:
        return None
    if isinstance(clip_patch, PathPatch):
        verts = clip_patch.get_path().vertices
    elif isinstance(clip_patch, Polygon):
        verts = clip_patch.get_xy()
    else:
        return None
    if verts.size == 0:
        return None
    try:
        inv = np.linalg.inv(transform.m)
    except np.linalg.LinAlgError:
        return None
    inv_x = inv[0, 0] * verts[:, 0] + inv[0, 1] * verts[:, 1] + inv[0, 2]
    inv_y = inv[1, 0] * verts[:, 0] + inv[1, 1] * verts[:, 1] + inv[1, 2]
    vals = np.array([inv_x.min(), inv_x.max(), inv_y.min(), inv_y.max()])
    if not np.all(np.isfinite(vals)):
        return None
    return tuple(vals)


# ============================================================
# 渲染 gradient
# ============================================================
def draw_gradient(ax, transform, ev, clip_stack, scale, z,
                  resolution=256, font_path=None, transparent_beyond=False):
    clip_patch = make_clip_patch(clip_stack, scale, ax, transform, font_path)

    if ev['kind'] == 'radial':
        x1, y1 = ev['x1'], ev['y1']
        r0, r1 = ev['r0'], ev['r1']
        stops = ev['stops']
        if not stops or r1 <= 0:
            return

        box = _clip_bbox_local(clip_patch, transform) if clip_patch else None
        if box is not None:
            pad = 0.02
            xmin = min(box[0], x1 - r1) - pad
            xmax = max(box[1], x1 + r1) + pad
            ymin = min(box[2], y1 - r1) - pad
            ymax = max(box[3], y1 + r1) + pad
        else:
            ext = max(r1, r0) * 1.5
            xmin, xmax = x1 - ext, x1 + ext
            ymin, ymax = y1 - ext, y1 + ext

        size = resolution
        gx = np.linspace(xmin, xmax, size)
        gy = np.linspace(ymin, ymax, size)
        GX, GY = np.meshgrid(gx, gy)
        dist = np.sqrt((GX - x1) ** 2 + (GY - y1) ** 2)

        if r1 == r0:
            t = np.where(dist <= r1, 0.0, 1.0)
        else:
            t = np.clip((dist - r0) / (r1 - r0), 0.0, 1.0)
        rgb = eval_ramp(t, stops)
        if transparent_beyond:
            rgb[dist > r1, 3] = 0.0
        extent = [xmin, xmax, ymin, ymax]

    elif ev['kind'] == 'linear':
        x0, y0 = ev['x0'], ev['y0']
        x1, y1 = ev['x1'], ev['y1']
        x2, y2 = ev['x2'], ev['y2']
        stops = ev['stops']
        if not stops:
            return
        dx, dy = x1 - x0, y1 - y0
        d2 = dx * dx + dy * dy
        if d2 < 1e-12:
            return

        px, py = x2 - x0, y2 - y0
        corners = np.array([
            [x0 - px, y0 - py],
            [x0 + px, y0 + py],
            [x1 - px, y1 - py],
            [x1 + px, y1 + py],
        ])
        pad = 0.01
        xmin = corners[:, 0].min() - pad
        xmax = corners[:, 0].max() + pad
        ymin = corners[:, 1].min() - pad
        ymax = corners[:, 1].max() + pad

        size = resolution
        gx = np.linspace(xmin, xmax, size)
        gy = np.linspace(ymin, ymax, size)
        GX, GY = np.meshgrid(gx, gy)
        raw = ((GX - x0) * dx + (GY - y0) * dy) / d2
        t = np.clip(raw, 0.0, 1.0)
        rgb = eval_ramp(t, stops)
        if transparent_beyond:
            rgb[(raw < 0.0) | (raw > 1.0), 3] = 0.0
        extent = [xmin, xmax, ymin, ymax]
    else:
        return

    im = ax.imshow(rgb, extent=extent, origin='lower',
                   transform=transform.to_affine2d() + ax.transData,
                   interpolation='bilinear', zorder=z)
    if clip_patch is not None:
        im.set_clip_path(clip_patch)


# ============================================================
# 渲染 fill glyph outline
# ============================================================
def draw_fill_outline(ax, transform, data, clip_stack, scale, z,
                      font_path=None):
    ops = data['ops']
    color = data['color']
    if color is None or color[3] <= 0:
        return
    path = outline_to_path(ops, transform, scale)
    if path is None:
        return
    patch = PathPatch(path, facecolor=color, edgecolor='none', zorder=z)
    ax.add_patch(patch)
    cp = make_clip_patch(clip_stack, scale, ax, transform, font_path)
    if cp is not None:
        patch.set_clip_path(cp)


# ============================================================
# 渲染独立 color 事件（PaintSolid：在当前 clip 区域内填纯色）
# ============================================================
def draw_color(ax, transform, data, clip_stack, scale, z, font_path=None):
    color = data['color']
    if color is None or color[3] <= 0:
        return

    clip_patch = make_clip_patch(clip_stack, scale, ax, transform, font_path)
    if clip_patch is None:
        # 无 clip → 覆盖整个 em
        corners = np.array([[0, 0], [1, 0], [1, 1], [0, 1]], dtype=float)
        world = transform.apply(corners)
        patch = Polygon(world, closed=True,
                        facecolor=color, edgecolor='none', zorder=z)
        ax.add_patch(patch)
        return

    # 复用 clip 几何，clone 新建填充 patch（clip_patch 本身 facecolor=none）
    if isinstance(clip_patch, PathPatch):
        path = clip_patch.get_path()
        patch = PathPatch(path, facecolor=color, edgecolor='none', zorder=z)
        ax.add_patch(patch)
    elif isinstance(clip_patch, Polygon):
        xy = clip_patch.get_xy()
        patch = Polygon(xy, closed=True,
                        facecolor=color, edgecolor='none', zorder=z)
        ax.add_patch(patch)


# ============================================================
# 渲染 CBDT 位图 image
# ============================================================
def draw_image(ax, transform, data, scale, z, image_em_box=None):
    width = data['width']
    height = data['height']
    img = data['data']
    if img is None:
        print("[warn] image data is None, skip")
        return None

    if image_em_box is None:
        if width >= height:
            w_em = 1.0
            h_em = 1.0 * height / width
            x0 = 0.0
            y0 = (1.0 - h_em) / 2
        else:
            h_em = 1.0
            w_em = 1.0 * width / height
            x0 = (1.0 - w_em) / 2
            y0 = 0.0
    else:
        x0, y0, w_em, h_em = image_em_box

    img_f = img.astype(np.float32) / 255.0
    img_f = np.flipud(img_f)

    extent = [x0, x0 + w_em, y0, y0 + h_em]
    im = ax.imshow(img_f, extent=extent, origin='lower',
                   transform=transform.to_affine2d() + ax.transData,
                   interpolation='bilinear', zorder=z)
    return im


# ============================================================
# 主渲染
# ============================================================
def render(events, ax, font_path=None, resolution=256,
           transparent_beyond=False, image_em_box=None):
    transform_stack = [Transform()]
    clip_stack = []
    scale = (1024.0, 1024.0)
    z = 1

    for ev_type, data in events:
        if ev_type == 'scale':
            scale = (data['x'], data['y'])
        elif ev_type == 'push_transform':
            transform_stack.append(transform_stack[-1].compose(Transform(data['m'])))
        elif ev_type == 'pop_transform':
            if len(transform_stack) > 1:
                transform_stack.pop()
        elif ev_type == 'push_clip_rect':
            clip_stack.append(('rect', data, transform_stack[-1]))
        elif ev_type == 'push_clip_glyph':
            clip_stack.append(('glyph', data, transform_stack[-1]))
        elif ev_type == 'pop_clip':
            if clip_stack:
                clip_stack.pop()
        elif ev_type == 'radial_gradient':
            d = dict(data); d['kind'] = 'radial'
            d['stops'] = build_stops(data['stops'])
            draw_gradient(ax, transform_stack[-1], d, clip_stack,
                          scale, z, resolution, font_path, transparent_beyond)
            z += 1
        elif ev_type == 'linear_gradient':
            d = dict(data); d['kind'] = 'linear'
            d['stops'] = build_stops(data['stops'])
            draw_gradient(ax, transform_stack[-1], d, clip_stack,
                          scale, z, resolution, font_path, transparent_beyond)
            z += 1
        elif ev_type == 'fill_outline':
            draw_fill_outline(ax, transform_stack[-1], data, clip_stack,
                              scale, z, font_path)
            z += 1
        elif ev_type == 'color':
            draw_color(ax, transform_stack[-1], data, clip_stack,
                       scale, z, font_path)
            z += 1
        elif ev_type == 'image':
            draw_image(ax, transform_stack[-1], data, scale, z,
                       image_em_box=image_em_box)
            z += 1


# ============================================================
# CLI
# ============================================================
def main():
    p = argparse.ArgumentParser()
    p.add_argument('log')
    p.add_argument('--font', help='字体文件（仅当 clip glyph 缺 <outline> 时用）')
    p.add_argument('--resolution', type=int, default=256)
    p.add_argument('--xlim', nargs=2, type=float, default=[-0.2, 1.4])
    p.add_argument('--ylim', nargs=2, type=float, default=[-0.3, 1.0])
    p.add_argument('--invert-y', action='store_true')
    p.add_argument('--axes', action='store_true')
    p.add_argument('--transparent-beyond', action='store_true')
    p.add_argument('--image-em-box', nargs=4, type=float,
                   metavar=('X0', 'Y0', 'W', 'H'))
    p.add_argument('--save')
    p.add_argument('--dpi', type=int, default=120)
    args = p.parse_args()

    print(f"[info] reading: {args.log}")
    events = parse_log(args.log)
    print(f"[info] {len(events)} events:")
    for k, v in Counter(e[0] for e in events).items():
        print(f"  {k:18s} {v}")

    fig, ax = plt.subplots(figsize=(8, 8))
    render(events, ax, font_path=args.font, resolution=args.resolution,
           transparent_beyond=args.transparent_beyond,
           image_em_box=tuple(args.image_em_box) if args.image_em_box else None)

    ax.set_aspect('equal')
    ax.set_xlim(args.xlim)
    ax.set_ylim(args.ylim)
    if args.invert_y:
        ax.invert_yaxis()
    if args.axes:
        ax.grid(True, alpha=0.3)
        ax.set_xlabel('x (em)')
        ax.set_ylabel('y (em)')
    else:
        ax.axis('off')
    plt.tight_layout()

    if args.save:
        plt.savefig(args.save, dpi=args.dpi, bbox_inches='tight')
        print(f"[saved] {args.save}")
    plt.show()


if __name__ == '__main__':
    main()