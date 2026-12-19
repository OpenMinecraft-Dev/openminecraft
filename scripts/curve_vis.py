#!/usr/bin/env python3
"""
curve_vis.py — 可视化 OMFontSet::compile() 输出的字形二进制

bbox 布局（由 shader 的 bb.xz / bb.yw 反推）:
    bbox = (xmin, xmax, ymin, ymax)

shader 中 textUv.y = bb.z + (1 - inPosition.y) * (bb.w - bb.z) 表明
glyph 数据是 y 向下的（vmin 在视觉顶部），因此 matplotlib 需翻转 y 轴。
"""
import argparse
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle


def read_glyph_data(filepath):
    with open(filepath, 'rb') as f:
        data = f.read()
    if len(data) % 4 != 0:
        raise ValueError(f"文件大小 {len(data)} 不是 4 的倍数")
    floats = np.frombuffer(data, dtype='<f4').astype(np.float64)
    if len(floats) < 5:
        raise ValueError(f"数据太短：{len(floats)} floats")

    bbox = floats[0:4]                                  # (xmin, xmax, ymin, ymax)
    n_curves = int(round(floats[4]))
    curve_counts = np.round(floats[5:5 + n_curves]).astype(np.int64)

    bp_start = 5 + n_curves
    bp_end = bp_start + 2 * n_curves
    begin_points = floats[bp_start:bp_end].reshape(-1, 2)

    total_segments = int(curve_counts.sum())
    cd_start = bp_end
    cd_end = cd_start + total_segments * 4
    curve_data = floats[cd_start:cd_end].reshape(-1, 4)

    return bbox, n_curves, curve_counts, begin_points, curve_data


def sample_quadratic(p0, p1, p2, precision):
    t = np.linspace(0.0, 1.0, precision + 1)[:, None]
    return (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2


def sample_line(p0, p1, precision):
    if precision <= 1:
        return np.array([p0, p1])
    t = np.linspace(0.0, 1.0, precision + 1)[:, None]
    return (1 - t) * p0 + t * p1


def visualize(filepath,
              precision=16,
              show_bbox=True,
              show_control=False,
              color_lines='steelblue',
              color_beziers='crimson',
              y_flip=True,          # ← shader 约定：glyph 数据 y 向下
              save=None,
              dpi=120):
    bbox, n_curves, curve_counts, begin_points, curve_data = read_glyph_data(filepath)

    # 按 shader 的 bb.xz / bb.yw 布局解释
    xmin, xmax, ymin, ymax = bbox

    fig, ax = plt.subplots(figsize=(8, 8))

    seg_idx = 0
    n_lines = 0
    n_beziers = 0

    for i in range(n_curves):
        curr = begin_points[i].copy()
        count = int(curve_counts[i])

        for _ in range(count):
            target = curve_data[seg_idx, 0:2]
            control = curve_data[seg_idx, 2:4]
            seg_idx += 1

            if np.isinf(control[0]) or np.isinf(control[1]):
                pts = sample_line(curr, target, precision)
                ax.plot(pts[:, 0], pts[:, 1],
                        color=color_lines, linewidth=1.2, solid_capstyle='round')
                n_lines += 1
            else:
                pts = sample_quadratic(curr, control, target, precision)
                ax.plot(pts[:, 0], pts[:, 1],
                        color=color_beziers, linewidth=1.2, solid_capstyle='round')
                if show_control:
                    ax.plot([curr[0], control[0], target[0]],
                            [curr[1], control[1], target[1]],
                            '--', color='green', linewidth=0.5, alpha=0.5)
                    ax.plot(control[0], control[1], '^',
                            color='green', markersize=4, alpha=0.8)
                n_beziers += 1

            curr = target.copy()

    # bbox 绘制：布局为 (xmin, xmax, ymin, ymax)
    if show_bbox:
        rect = Rectangle((xmin, ymin),
                         xmax - xmin, ymax - ymin,
                         linewidth=1.2, edgecolor='red', facecolor='none',
                         linestyle='--', alpha=0.7)
        ax.add_patch(rect)
        ax.text(xmin, ymin, f' ({xmin:.3g},{ymin:.3g})',
                color='red', fontsize=8, va='top', ha='left')
        ax.text(xmax, ymax, f' ({xmax:.3g},{ymax:.3g}) ',
                color='red', fontsize=8, va='bottom', ha='right')

    ax.set_aspect('equal')
    ax.set_xlabel('x  (font units)')
    ax.set_ylabel('y  (font units)')

    # shader 用 (1 - inPosition.y) 采样 v，说明 glyph 数据 y 向下
    # 因此画图时翻转 y 轴，字形才能正立显示
    if y_flip:
        ax.invert_yaxis()

    ax.set_title(
        f'Glyph outline  |  {n_curves} curves  '
        f'({n_lines} line, {n_beziers} bezier)  |  precision={precision}'
    )
    ax.grid(True, alpha=0.3)
    plt.tight_layout()

    if save:
        plt.savefig(save, dpi=dpi, bbox_inches='tight')
        print(f'[saved] {save}')
    plt.show()


def main():
    p = argparse.ArgumentParser(description='可视化 OMFontSet::compile() 输出的字形二进制')
    p.add_argument('file', help='二进制字形文件')
    p.add_argument('-p', '--precision', type=int, default=16,
                   help='贝塞尔采样分段数（默认 16）')
    p.add_argument('--no-bbox', action='store_true', help='不画 bbox')
    p.add_argument('--control', action='store_true', help='显示贝塞尔控制点')
    p.add_argument('--no-y-flip', action='store_true',
                   help='不翻转 y 轴（若 glyph 数据本身是 y 向上）', default=True)
    p.add_argument('--save', type=str, help='保存到文件')
    args = p.parse_args()

    visualize(args.file,
              precision=args.precision,
              show_bbox=not args.no_bbox,
              show_control=args.control,
              y_flip=not args.no_y_flip,
              save=args.save)


if __name__ == '__main__':
    main()