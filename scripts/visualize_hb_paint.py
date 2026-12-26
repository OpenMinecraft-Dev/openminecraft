#!/usr/bin/env python3
"""
visualize_omfg.py — OMFG 二进制格式 glyph 渲染

新增：
  --foreground R G B A    自定义前景色（默认黑 (0,0,0,1)）
  is_foreground=1 时用此颜色替换原色（FillGlyph / FillColor / stops 全部生效）
  --fg-zero-skip          is_foreground=1 且 color=0 时视为透明占位（跳过）
"""
import argparse
import struct

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon, PathPatch
from matplotlib.path import Path
from matplotlib.transforms import Affine2D


# ============================================================
# 基础工具
# ============================================================
def u32_to_f32(v):
    return struct.unpack('<f', struct.pack('<I', v & 0xffffffff))[0]


def hb_color_to_rgba(c):
    """hb_color_t = HB_COLOR(b, g, r, a)"""
    b = (c >> 24) & 0xFF
    g = (c >> 16) & 0xFF
    r = (c >> 8) & 0xFF
    a = c & 0xFF
    return (r / 255.0, g / 255.0, b / 255.0, a / 255.0)


def apply_mat3(m, pts):
    pts = np.asarray(pts, dtype=float)
    single = pts.ndim == 1
    if single:
        pts = pts[None, :]
    out = np.empty_like(pts)
    out[:, 0] = m[0, 0] * pts[:, 0] + m[0, 1] * pts[:, 1] + m[0, 2]
    out[:, 1] = m[1, 0] * pts[:, 0] + m[1, 1] * pts[:, 1] + m[1, 2]
    return out[0] if single else out


def mat3_to_affine2d(m):
    return Affine2D().from_values(
        m[0, 0], m[1, 0],
        m[0, 1], m[1, 1],
        m[0, 2], m[1, 2],
    )


# ============================================================
# foreground 颜色解析（核心新逻辑）
# ============================================================
class ForegroundResolver:
    """处理 is_foreground=1 的颜色替换"""

    def __init__(self, foreground=(0.0, 0.0, 0.0, 1.0), zero_skip=False):
        self.fg = tuple(foreground)
        self.zero_skip = zero_skip

    def resolve(self, is_fg, raw_color):
        """
        is_fg=1 → 用自定义前景色
        is_fg=0 → hb_color_to_rgba(raw_color)
        zero_skip=True 且 is_fg=1 且 raw_color=0 → 返回 None（透明占位）
        """
        if is_fg:
            if self.zero_skip and raw_color == 0:
                return None
            return self.fg
        return hb_color_to_rgba(raw_color)


# ============================================================
# OMFG 解析
# ============================================================
class OMFGFile:
    def __init__(self, path):
        with open(path, 'rb') as f:
            raw = f.read()
        self.data = np.frombuffer(raw, dtype=np.uint32)
        self.len = len(self.data)
        self._parse()

    def u32(self, at):
        return int(self.data[at])

    def f32(self, at):
        return u32_to_f32(int(self.data[at]))

    def _parse(self):
        magic = self.u32(0)
        if magic != 0x47464d4f:
            raise ValueError(f"bad magic: {hex(magic)}")

        self.jtable_offset = self.u32(1)
        self.bbox = [self.f32(2), self.f32(3), self.f32(4), self.f32(5)]
        self.cmd_count = self.u32(6)

        self.commands = []
        pos = 7
        for _ in range(self.cmd_count):
            transform_offset = self.u32(pos); pos += 1
            flags = self.u32(pos); pos += 1
            clip_count = flags & 0xffffff
            cmd_type = (flags >> 24) & 0xff
            clip_ids = [self.u32(pos + i) for i in range(clip_count)]
            pos += clip_count

            d, consumed = self._parse_cmd_data(cmd_type, pos)
            pos += consumed

            self.commands.append({
                'transform_offset': transform_offset,
                'type': cmd_type, 'clips': clip_ids, 'data': d,
            })

        obj_table_start = self.jtable_offset
        obj_count = self.u32(obj_table_start)
        obj_offsets = [self.u32(obj_table_start + 1 + i) for i in range(obj_count)]
        self.objects = [self._parse_object(off) for off in obj_offsets]

        # transforms 存的是 M_inv（world → local），6 float column-major
        self.transforms = {}
        for cmd in self.commands:
            off = cmd['transform_offset']
            if off in self.transforms:
                continue
            if not (0 <= off <= self.len - 6):
                continue
            vals = [self.f32(off + i) for i in range(6)]
            M_inv = np.array([
                [vals[0], vals[1], vals[2]],
                [vals[3], vals[4], vals[5]],
                [0.0, 0.0, 1.0],
            ])
            try:
                M = np.linalg.inv(M_inv)
            except np.linalg.LinAlgError:
                M = np.eye(3)
                print(f"[warn] singular transform at offset {off}, fallback identity")
            self.transforms[off] = M

    def _parse_cmd_data(self, cmd_type, pos):
        if cmd_type == 0:  # FillGlyph
            return {
                'object': self.u32(pos), 'color': self.u32(pos + 1),
                'is_fg': self.u32(pos + 2),
            }, 3
        if cmd_type == 1:  # FillColor
            return {
                'color': self.u32(pos), 'is_fg': self.u32(pos + 1),
            }, 2
        if cmd_type == 2:  # Image
            return {
                'object': self.u32(pos), 'slant': self.f32(pos + 1),
            }, 2
        if cmd_type == 3:  # LinearGradient
            return {
                'object': self.u32(pos),
                'x0': self.f32(pos + 1), 'y0': self.f32(pos + 2),
                'x1': self.f32(pos + 3), 'y1': self.f32(pos + 4),
                'x2': self.f32(pos + 5), 'y2': self.f32(pos + 6),
            }, 7
        if cmd_type == 4:  # SweepGradient
            return {
                'object': self.u32(pos),
                'x0': self.f32(pos + 1), 'y0': self.f32(pos + 2),
                'start_angle': self.f32(pos + 3),
                'end_angle': self.f32(pos + 4),
            }, 5
        if cmd_type == 5:  # RadialGradient
            return {
                'object': self.u32(pos),
                'x0': self.f32(pos + 1), 'y0': self.f32(pos + 2),
                'x1': self.f32(pos + 3), 'y1': self.f32(pos + 4),
                'r0x': self.f32(pos + 5), 'r0y': self.f32(pos + 6),
                'r1x': self.f32(pos + 7), 'r1y': self.f32(pos + 8),
            }, 9
        print(f"[warn] unknown command type {cmd_type}")
        return {}, 0

    def _parse_object(self, off):
        tag = self.u32(off)

        if tag == 0:  # outline
            pos = off + 1
            bbox = [self.f32(pos + i) for i in range(4)]; pos += 4

            # u32 读 curve_count / curves[]
            curve_count = self.u32(pos); pos += 1
            curves = [self.u32(pos + i) for i in range(curve_count)]
            pos += curve_count

            begin_points = []
            for _ in range(curve_count):
                begin_points.append((self.f32(pos), self.f32(pos + 1)))
                pos += 2

            total_segs = sum(curves)
            segments = []
            for _ in range(total_segs):
                if pos + 4 > self.len:
                    break
                tx, ty = self.f32(pos), self.f32(pos + 1)
                cx, cy = self.f32(pos + 2), self.f32(pos + 3)
                pos += 4
                segments.append(((tx, ty), (cx, cy)))

            return {'type': 'outline', 'bbox': bbox, 'curves': curves,
                    'begin_points': begin_points, 'segments': segments}

        if tag == 1:  # rect
            return {'type': 'rect',
                    'bbox': [self.f32(off + 1 + i) for i in range(4)]}

        if tag == 2:  # image
            width = self.u32(off + 1)
            height = self.u32(off + 2)
            pos = off + 3
            n = width * height
            pixels = self.data[pos:pos + n]
            img = np.zeros((height, width, 4), dtype=np.uint8)
            for i in range(min(n, len(pixels))):
                v = int(pixels[i])
                img[i // width, i % width] = [
                    (v >> 24) & 0xFF, (v >> 16) & 0xFF,
                    (v >> 8) & 0xFF, v & 0xFF,
                ]
            return {'type': 'image', 'width': width, 'height': height,
                    'pixels': img}

        if tag == 3:  # stops
            count = self.u32(off + 1)
            pos = off + 2
            stops = []
            for _ in range(count):
                stops.append({
                    'color': self.u32(pos),
                    'offset': self.f32(pos + 1),
                    'is_fg': self.u32(pos + 2),
                })
                pos += 3
            return {'type': 'stops', 'stops': stops}

        return {'type': 'unknown', 'tag': tag}


# ============================================================
# outline → matplotlib Path
# ============================================================
def outline_to_path(outline, m):
    verts, codes = [], []
    seg_idx = 0

    for ci, curve_len in enumerate(outline['curves']):
        if ci >= len(outline['begin_points']):
            break
        begin = outline['begin_points'][ci]
        curr = np.array(begin, dtype=float)
        first_vert = True

        for _ in range(curve_len):
            if seg_idx >= len(outline['segments']):
                break
            (tx, ty), (cx, cy) = outline['segments'][seg_idx]
            seg_idx += 1
            target = np.array([tx, ty])
            control = np.array([cx, cy])

            if first_vert:
                w = apply_mat3(m, curr)
                verts.append((w[0], w[1])); codes.append(Path.MOVETO)
                first_vert = False

            if np.isinf(cx) or np.isinf(cy):
                w = apply_mat3(m, target)
                verts.append((w[0], w[1])); codes.append(Path.LINETO)
            else:
                wc = apply_mat3(m, control)
                wt = apply_mat3(m, target)
                verts.append((wc[0], wc[1])); codes.append(Path.CURVE3)
                verts.append((wt[0], wt[1])); codes.append(Path.CURVE3)

            curr = target

        if verts and not first_vert:
            w = apply_mat3(m, begin)
            verts.append((w[0], w[1])); codes.append(Path.CLOSEPOLY)

    if not verts:
        return None
    return Path(np.array(verts), codes)


def make_clip_patch(clip_ids, objects, m, ax):
    if not clip_ids:
        return None
    obj_id = clip_ids[-1]
    if obj_id >= len(objects):
        return None
    obj = objects[obj_id]

    if obj['type'] == 'outline':
        path = outline_to_path(obj, m)
        if path is not None:
            patch = PathPatch(path, facecolor='none', edgecolor='none')
            ax.add_patch(patch)
            return patch
    elif obj['type'] == 'rect':
        b = obj['bbox']
        corners = np.array([
            [b[0], b[1]], [b[2], b[1]],    # (xmin,ymin) (xmax,ymin)
            [b[2], b[3]], [b[0], b[3]],    # (xmax,ymax) (xmin,ymax)
        ])
        world = apply_mat3(m, corners)
        patch = Polygon(world, closed=True,
                        facecolor='none', edgecolor='none')
        ax.add_patch(patch)
        return patch
    return None


# ============================================================
# stops / ramp（含 foreground 支持）
# ============================================================
def build_stops(stops, fg_resolver):
    """应用 foreground 替换（is_fg=1 的 stop 用 foreground 颜色）"""
    out = []
    for s in stops:
        col = fg_resolver.resolve(s['is_fg'], s['color'])
        if col is None:
            continue
        out.append((s['offset'], col))
    out.sort(key=lambda x: x[0])
    return out


def eval_ramp(t, stops, lut=256):
    if not stops:
        return np.zeros(np.shape(t) + (4,))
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
# 渲染
# ============================================================
def render(omfg, ax, fg_resolver, resolution=256, transparent_beyond=False):
    objects = omfg.objects
    transforms = omfg.transforms
    z = 1
    i = 0
    for cmd in omfg.commands:
        i = i + 1
        if i > 1:
            break
        m = transforms.get(cmd['transform_offset'], np.eye(3))
        clip_patch = make_clip_patch(cmd['clips'], objects, m, ax)
        t = cmd['type']
        d = cmd['data']

        print("Command", ["FillGlyph", "FillColor", "Image", "LinearGradient", "SweepGradient", "RadialGradient"][t])
        print("Clips", cmd["clips"])

        # ---------- FillGlyph ----------
        if t == 0:
            oid = d['object']
            if oid >= len(objects):
                continue
            obj = objects[oid]
            if obj['type'] != 'outline':
                continue

            # ✅ 用 foreground resolver
            color = fg_resolver.resolve(d['is_fg'], d['color'])
            if color is None or color[3] <= 0:
                continue

            path = outline_to_path(obj, m)
            if path is None:
                continue
            p = PathPatch(path, facecolor=color, edgecolor='none', zorder=z)
            ax.add_patch(p)
            if clip_patch is not None:
                p.set_clip_path(clip_patch)
            z += 1

        # ---------- FillColor ----------
        elif t == 1:
            # ✅ 用 foreground resolver
            color = fg_resolver.resolve(d['is_fg'], d['color'])
            if color is None or color[3] <= 0:
                continue

            if clip_patch is None:
                corners = np.array([[0, 0], [1, 0], [1, 1], [0, 1]], dtype=float)
                world = apply_mat3(m, corners)
                p = Polygon(world, closed=True, facecolor=color,
                            edgecolor='none', zorder=z)
            elif isinstance(clip_patch, PathPatch):
                p = PathPatch(clip_patch.get_path(), facecolor=color,
                              edgecolor='none', zorder=z)
            else:
                p = Polygon(clip_patch.get_xy(), closed=True, facecolor=color,
                            edgecolor='none', zorder=z)
            ax.add_patch(p)
            z += 1

        # ---------- Image ----------
        elif t == 2:
            oid = d['object']
            if oid >= len(objects):
                continue
            obj = objects[oid]
            if obj['type'] != 'image':
                continue
            img = obj['pixels'].astype(np.float32) / 255.0
            img = np.flipud(img)
            w, h = obj['width'], obj['height']
            if w >= h:
                w_em, h_em = 1.0, h / w
                x0, y0 = 0.0, (1.0 - h_em) / 2
            else:
                w_em, h_em = w / h, 1.0
                x0, y0 = (1.0 - w_em) / 2, 0.0
            extent = [x0, x0 + w_em, y0, y0 + h_em]
            im = ax.imshow(img, extent=extent, origin='lower',
                           transform=mat3_to_affine2d(m) + ax.transData,
                           interpolation='bilinear', zorder=z)
            if clip_patch is not None:
                im.set_clip_path(clip_patch)
            z += 1

        # ---------- LinearGradient ----------
        elif t == 3:
            oid = d['object']
            if oid >= len(objects):
                continue
            obj = objects[oid]
            if obj['type'] != 'stops':
                continue
            # ✅ stops 也应用 foreground 替换
            stops = build_stops(obj['stops'], fg_resolver)
            if not stops:
                continue
            x0, y0 = d['x0'], d['y0']
            x1, y1 = d['x1'], d['y1']
            x2, y2 = d['x2'], d['y2']
            dx, dy = x1 - x0, y1 - y0
            d2 = dx * dx + dy * dy
            if d2 < 1e-12:
                continue
            px, py = x2 - x0, y2 - y0
            corners = np.array([
                [x0 - px, y0 - py], [x0 + px, y0 + py],
                [x1 - px, y1 - py], [x1 + px, y1 + py],
            ])
            pad = 0.01
            xmin = corners[:, 0].min() - pad
            xmax = corners[:, 0].max() + pad
            ymin = corners[:, 1].min() - pad
            ymax = corners[:, 1].max() + pad

            gx = np.linspace(xmin, xmax, resolution)
            gy = np.linspace(ymin, ymax, resolution)
            GX, GY = np.meshgrid(gx, gy)
            raw = ((GX - x0) * dx + (GY - y0) * dy) / d2
            tc = np.clip(raw, 0.0, 1.0)
            rgb = eval_ramp(tc, stops)
            if transparent_beyond:
                rgb[(raw < 0.0) | (raw > 1.0), 3] = 0.0
            im = ax.imshow(rgb, extent=[xmin, xmax, ymin, ymax], origin='lower',
                           transform=mat3_to_affine2d(m) + ax.transData,
                           interpolation='bilinear', zorder=z)
            if clip_patch is not None:
                im.set_clip_path(clip_patch)
            z += 1

        # ---------- SweepGradient ----------
        elif t == 4:
            oid = d['object']
            if oid >= len(objects):
                continue
            obj = objects[oid]
            if obj['type'] != 'stops':
                continue
            stops = build_stops(obj['stops'], fg_resolver)
            if not stops:
                continue
            x0, y0 = d['x0'], d['y0']
            sa, ea = d['start_angle'], d['end_angle']
            if abs(ea - sa) < 1e-9:
                continue
            radius = 1.0
            gx = np.linspace(x0 - radius, x0 + radius, resolution)
            gy = np.linspace(y0 - radius, y0 + radius, resolution)
            GX, GY = np.meshgrid(gx, gy)
            dist = np.sqrt((GX - x0) ** 2 + (GY - y0) ** 2)
            ang = np.arctan2(GY - y0, GX - x0)
            tc = np.clip((ang - sa) / (ea - sa), 0.0, 1.0)
            rgb = eval_ramp(tc, stops)
            rgb[dist > radius, 3] = 0.0
            im = ax.imshow(rgb, extent=[x0 - radius, x0 + radius,
                                        y0 - radius, y0 + radius], origin='lower',
                           transform=mat3_to_affine2d(m) + ax.transData,
                           interpolation='bilinear', zorder=z)
            if clip_patch is not None:
                im.set_clip_path(clip_patch)
            z += 1

        # ---------- RadialGradient ----------
        elif t == 5:
            oid = d['object']
            if oid >= len(objects):
                continue
            obj = objects[oid]
            if obj['type'] != 'stops':
                continue
            stops = build_stops(obj['stops'], fg_resolver)
            if not stops:
                continue
            x1, y1 = d['x1'], d['y1']
            r0 = d['r0x']
            r1 = d['r1x']
            if r1 <= 0:
                continue

            ext = max(r1, r0) * 1.5
            xmin, xmax = x1 - ext, x1 + ext
            ymin, ymax = y1 - ext, y1 + ext
            if clip_patch is not None:
                try:
                    inv = np.linalg.inv(m)
                    verts = (clip_patch.get_path().vertices
                             if isinstance(clip_patch, PathPatch)
                             else clip_patch.get_xy())
                    if len(verts) > 0:
                        ix = inv[0, 0] * verts[:, 0] + inv[0, 1] * verts[:, 1] + inv[0, 2]
                        iy = inv[1, 0] * verts[:, 0] + inv[1, 1] * verts[:, 1] + inv[1, 2]
                        pad = 0.02
                        xmin = min(xmin, ix.min() - pad)
                        xmax = max(xmax, ix.max() + pad)
                        ymin = min(ymin, iy.min() - pad)
                        ymax = max(ymax, iy.max() + pad)
                except np.linalg.LinAlgError:
                    pass

            gx = np.linspace(xmin, xmax, resolution)
            gy = np.linspace(ymin, ymax, resolution)
            GX, GY = np.meshgrid(gx, gy)
            dist = np.sqrt((GX - x1) ** 2 + (GY - y1) ** 2)
            if r1 == r0:
                tc = np.where(dist <= r1, 0.0, 1.0)
            else:
                tc = np.clip((dist - r0) / (r1 - r0), 0.0, 1.0)
            rgb = eval_ramp(tc, stops)
            if transparent_beyond:
                rgb[dist > r1, 3] = 0.0
            im = ax.imshow(rgb, extent=[xmin, xmax, ymin, ymax], origin='lower',
                           transform=mat3_to_affine2d(m) + ax.transData,
                           interpolation='bilinear', zorder=z)
            if clip_patch is not None:
                im.set_clip_path(clip_patch)
            z += 1


# ============================================================
# CLI
# ============================================================
def main():
    p = argparse.ArgumentParser(description='Render OMFG glyph binary')
    p.add_argument('file', help='OMFG binary')
    p.add_argument('--resolution', type=int, default=256)
    p.add_argument('--xlim', nargs=2, type=float, default=None)
    p.add_argument('--ylim', nargs=2, type=float, default=None)
    p.add_argument('--invert-y', action='store_true')
    p.add_argument('--axes', action='store_true')
    p.add_argument('--transparent-beyond', action='store_true')

    # ✅ 新增：foreground 颜色与处理选项
    p.add_argument('--foreground', nargs=4, type=float,
                   metavar=('R', 'G', 'B', 'A'), default=[0.0, 0.0, 0.0, 1.0],
                   help='自定义前景色（0~1），is_foreground=1 时使用。默认黑')
    p.add_argument('--fg-zero-skip', action='store_true',
                   help='is_foreground=1 且 color=0 时视为透明占位（跳过渲染）。'
                        '用于兼容 CBDT 字体中的占位矩形')

    p.add_argument('--debug', action='store_true')
    p.add_argument('--save')
    p.add_argument('--dpi', type=int, default=120)
    args = p.parse_args()

    fg_resolver = ForegroundResolver(
        foreground=tuple(args.foreground),
        zero_skip=args.fg_zero_skip,
    )

    print(f"[info] parsing: {args.file}")
    omfg = OMFGFile(args.file)
    print(f"  bbox      = {omfg.bbox}")
    print(f"  commands  = {omfg.cmd_count}")
    print(f"  objects   = {len(omfg.objects)}")
    print(f"  transforms= {len(omfg.transforms)} (unique)")
    print(f"  foreground= {fg_resolver.fg} "
          f"(zero_skip={fg_resolver.zero_skip})")

    if args.debug:
        for i, c in enumerate(omfg.commands):
            print(f"  cmd[{i}] type={c['type']} clips={c['clips']} "
                  f"xform_off={c['transform_offset']} data={c['data']}")
        for i, o in enumerate(omfg.objects):
            if o['type'] == 'outline':
                print(f"  obj[{i}] outline  bbox={o['bbox']} "
                      f"curves={o['curves']} segs={len(o['segments'])}")
            elif o['type'] == 'rect':
                print(f"  obj[{i}] rect     bbox={o['bbox']}")
            elif o['type'] == 'image':
                print(f"  obj[{i}] image    {o['width']}x{o['height']}")
            elif o['type'] == 'stops':
                fg_count = sum(1 for s in o['stops'] if s['is_fg'])
                print(f"  obj[{i}] stops    {len(o['stops'])} "
                      f"(is_fg={fg_count})")
            else:
                print(f"  obj[{i}] {o['type']}")

    fig, ax = plt.subplots(figsize=(8, 8))
    render(omfg, ax, fg_resolver,
           resolution=args.resolution,
           transparent_beyond=args.transparent_beyond)

    ax.set_aspect('equal')
    if args.xlim:
        ax.set_xlim(args.xlim)
    else:
        b = omfg.bbox; pad = 0.1
        ax.set_xlim(b[0] - pad, b[1] + pad)
    if args.ylim:
        ax.set_ylim(args.ylim)
    else:
        b = omfg.bbox; pad = 0.1
        ax.set_ylim(b[2] - pad, b[3] + pad)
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