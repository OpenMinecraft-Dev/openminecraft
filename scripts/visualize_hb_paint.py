#!/usr/bin/env python3
"""
visualize_hb_paint.py (v2 — 修复矩形边框)
从日志文件读取 HarfBuzz COLRv1 paint 回调输出并用 matplotlib 渲染。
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
# 颜色
# ============================================================
def hb_color_to_rgba(c):
    b = (c >> 24) & 0xFF
    g = (c >> 16) & 0xFF
    r = (c >> 8) & 0xFF
    a = c & 0xFF
    return (r / 255.0, g / 255.0, b / 255.0, a / 255.0)


# ============================================================
# 变换
# ============================================================
class Transform:
    def __init__(self, m=None):
        self.m = np.eye(3) if m is None else np.array(m, dtype=float)

    def compose(self, other):
        return Transform(self.m @ other.m)

    def apply(self, pts):
        pts = np.asarray(pts, dtype=float)
        out = np.empty_like(pts)
        out[:, 0] = self.m[0, 0] * pts[:, 0] + self.m[0, 1] * pts[:, 1] + self.m[0, 2]
        out[:, 1] = self.m[1, 0] * pts[:, 0] + self.m[1, 1] * pts[:, 1] + self.m[1, 2]
        return out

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


def parse_log(path):
    events = []
    current_gradient = None
    with open(path, 'r', encoding='utf-8') as f:
        for raw in f:
            line = raw.strip()
            if not line:
                continue
            body = line[7:].strip() if line.startswith('[glyph]') else line
            if not body:
                continue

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
                events.append(('push_clip_glyph', {'glyph': int(float(kv['glyph']))}))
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
                events.append(('fill_glyph', {}))
            elif body.startswith('color glyph'):
                events.append(('color_glyph', {}))

    return events


# ============================================================
# 颜色梯度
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
# Glyph 轮廓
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
            print(f"[warn] glyph {glyph_id} 超范围（max {len(order) - 1}）")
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
        print(f"[warn] fontTools 加载失败: {e}")

    try:
        import freetype
        face = freetype.Face(font_path)
        face.load_glyph(glyph_id, freetype.FT_LOAD_NO_SCALE)
        verts, codes = [], []
        face.glyph.outline.decompose(
            lambda p: (verts.append((p.x, p.y)), codes.append(Path.MOVETO)),
            lambda p: (verts.append((p.x, p.y)), codes.append(Path.LINETO)),
            lambda c, p: (verts.append((c.x, c.y)), codes.append(Path.CURVE3),
                          verts.append((p.x, p.y)), codes.append(Path.CURVE3)),
            lambda c1, c2, p: (verts.append((c1.x, c1.y)), codes.append(Path.CURVE4),
                                verts.append((c2.x, c2.y)), codes.append(Path.CURVE4),
                                verts.append((p.x, p.y)), codes.append(Path.CURVE4)),
        )
        return (np.array(verts, dtype=float), codes) if verts else None
    except ImportError:
        pass
    except Exception as e:
        print(f"[warn] freetype 加载失败: {e}")
    return None


# ============================================================
# Clip patch 构建
# ============================================================
def make_clip_patch(clip_stack, font_path, scale):
    """
    从 clip 栈中选出最有效的 clip 并构建 patch。
    优先级（越靠前越严格）：
      1. 最内层 glyph（字体可用时）
      2. 最内层 rect
    """
    if not clip_stack:
        return None

    # 1) 找最内层 glyph（仅当字体可用）
    if font_path is not None:
        for kind, cdata in reversed(clip_stack):
            if kind == 'glyph':
                outline = load_glyph_outline(font_path, cdata['glyph'])
                if outline is not None:
                    verts, codes = outline
                    em_verts = verts / np.array([scale[0], scale[1]])
                    world = cdata['transform'].apply(em_verts)
                    return PathPatch(Path(world, codes),
                                     facecolor='none', edgecolor='none')

    # 2) 找最内层 rect
    for kind, cdata in reversed(clip_stack):
        if kind == 'rect':
            xform = cdata['transform']
            corners = np.array([
                [cdata['xmin'], cdata['ymin']],
                [cdata['xmax'], cdata['ymin']],
                [cdata['xmax'], cdata['ymax']],
                [cdata['xmin'], cdata['ymax']],
            ])
            world = xform.apply(corners)
            return Polygon(world, closed=True,
                           facecolor='none', edgecolor='none')

    return None


# ============================================================
# 渲染 gradient
# ============================================================
def draw_gradient(ax, transform, ev, clip_stack, font_path, scale, z):
    if ev['kind'] == 'radial':
        x1, y1 = ev['x1'], ev['y1']
        r0, r1 = ev['r0'], ev['r1']
        stops = ev['stops']
        if not stops or r1 <= 0:
            return

        size = 256
        ext = max(r1, r0) * 1.05
        gx = np.linspace(-ext, ext, size) + x1
        gy = np.linspace(-ext, ext, size) + y1
        GX, GY = np.meshgrid(gx, gy)
        dist = np.sqrt((GX - x1) ** 2 + (GY - y1) ** 2)

        if r1 == r0:
            t = np.where(dist <= r1, 0.0, 1.0)
        else:
            t = np.clip((dist - r0) / (r1 - r0), 0.0, 1.0)
        rgb = eval_ramp(t, stops)

        # ✅ 关键修复：超出 r1 的部分完全透明
        # 这样 imshow 的矩形范围不会被"端点色"填满
        outside = dist > r1
        rgb[outside, 3] = 0.0

        extent = [x1 - ext, x1 + ext, y1 - ext, y1 + ext]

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
        pad = 0.05
        xmin = min(x0, x1, x2) - pad
        xmax = max(x0, x1, x2) + pad
        ymin = min(y0, y1, y2) - pad
        ymax = max(y0, y1, y2) + pad
        size = 256
        gx = np.linspace(xmin, xmax, size)
        gy = np.linspace(ymin, ymax, size)
        GX, GY = np.meshgrid(gx, gy)
        raw = ((GX - x0) * dx + (GY - y0) * dy) / d2
        t = np.clip(raw, 0.0, 1.0)
        rgb = eval_ramp(t, stops)

        # ✅ 超出 [0, 1] 的部分透明
        outside = (raw < 0.0) | (raw > 1.0)
        rgb[outside, 3] = 0.0

        extent = [xmin, xmax, ymin, ymax]
    else:
        return

    im = ax.imshow(rgb, extent=extent, origin='lower',
                   transform=transform.to_affine2d() + ax.transData,
                   interpolation='bilinear', zorder=z)

    # ✅ 应用 clip（多层栈中选最有效的）
    patch = make_clip_patch(clip_stack, font_path, scale)
    if patch is not None:
        ax.add_patch(patch)
        im.set_clip_path(patch)


# ============================================================
# 主渲染
# ============================================================
def render(events, ax, font_path=None):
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
            clip_stack.append(('rect', {**data, 'transform': transform_stack[-1]}))
        elif ev_type == 'push_clip_glyph':
            clip_stack.append(('glyph', {**data, 'transform': transform_stack[-1]}))
        elif ev_type == 'pop_clip':
            if clip_stack:
                clip_stack.pop()
        elif ev_type == 'radial_gradient':
            d = dict(data); d['kind'] = 'radial'
            d['stops'] = build_stops(data['stops'])
            draw_gradient(ax, transform_stack[-1], d, clip_stack,
                          font_path, scale, z)
            z += 1
        elif ev_type == 'linear_gradient':
            d = dict(data); d['kind'] = 'linear'
            d['stops'] = build_stops(data['stops'])
            draw_gradient(ax, transform_stack[-1], d, clip_stack,
                          font_path, scale, z)
            z += 1
        # fill_glyph / color_glyph：跳过


# ============================================================
# CLI
# ============================================================
def main():
    p = argparse.ArgumentParser(description='Render HarfBuzz COLRv1 paint log')
    p.add_argument('log')
    p.add_argument('--font')
    p.add_argument('--xlim', nargs=2, type=float, default=[-0.2, 1.4])
    p.add_argument('--ylim', nargs=2, type=float, default=[-0.3, 1.0])
    p.add_argument('--invert-y', action='store_true')
    p.add_argument('--save')
    p.add_argument('--dpi', type=int, default=120)
    args = p.parse_args()

    print(f"[info] reading: {args.log}")
    events = parse_log(args.log)
    print(f"[info] {len(events)} events:")
    for k, v in Counter(e[0] for e in events).items():
        print(f"  {k:18s} {v}")

    fig, ax = plt.subplots(figsize=(8, 8))
    render(events, ax, font_path=args.font)
    ax.set_aspect('equal')
    ax.set_xlim(args.xlim)
    ax.set_ylim(args.ylim)
    if args.invert_y:
        ax.invert_yaxis()
    ax.grid(True, alpha=0.3)
    ax.set_xlabel('x (em)')
    ax.set_ylabel('y (em)')
    plt.tight_layout()
    if args.save:
        plt.savefig(args.save, dpi=args.dpi, bbox_inches='tight')
        print(f"[saved] {args.save}")
    plt.show()


if __name__ == '__main__':
    main()