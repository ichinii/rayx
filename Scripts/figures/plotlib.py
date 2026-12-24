"""Helpers for the figures of mirrors, foils, materials and polarization: a plot with axes, and a stack of layers."""
import math
import sys

from figlib import F, arc

PERCENT = [(k / 5, f'{20 * k} %') for k in range(6)]


def read(name):
    """the rows of numbers a data program wrote to the directory given on the command line"""
    if len(sys.argv) != 2: sys.exit(f'usage: python {sys.argv[0]} <directory the data program wrote to>')
    with open(f'{sys.argv[1]}/{name}') as f: return [tuple(map(float, line.split())) for line in f]


class Plot:
    """the plot area of a figure, linear or logarithmic: maps values to pixels"""

    def __init__(s, f, x0, x1, y0, y1, left=52, logx=False, logy=False):
        s.f, s.L, s.R, s.T, s.B = f, left, f.w - 16, 34, f.h - 44
        s.fx, s.fy = (math.log10 if log else float for log in (logx, logy))
        s.x0, s.x1, s.y0, s.y1 = s.fx(x0), s.fx(x1), s.fy(y0), s.fy(y1)

    def x(s, v): return s.L + (s.fx(v) - s.x0) / (s.x1 - s.x0) * (s.R - s.L)
    def y(s, v): return s.B - (s.fy(v) - s.y0) / (s.y1 - s.y0) * (s.B - s.T)

    def frame(s, xticks, yticks, xlabel, ylabel):
        """ticks are pairs of value and text"""
        for v, t in yticks:
            s.f.line(s.L, s.y(v), s.R, s.y(v), 'grid', 1)
            s.f.text(s.L - 7, s.y(v) + 5, t, 'mut', 'end', 13)
        for v, t in xticks:
            s.f.line(s.x(v), s.B, s.x(v), s.B + 5, 'mut', 1)
            s.f.text(s.x(v), s.B + 19, t, 'mut', 'middle', 13)
        s.f.line(s.L, s.B, s.R, s.B, 'mut', 1.2)
        s.f.text((s.L + s.R) / 2, s.f.h - 5, xlabel, a='middle', sz=14)
        s.f.text(max(4, s.L - 44), 17, ylabel, sz=14)

    def curve(s, points, color): s.f.poly([(s.x(a), s.y(b)) for a, b in points], color)
    def label(s, x, y, t, **style): s.f.text(s.x(x), s.y(y), t, **style)


def stack(name, alt, foil):
    """side view of a substrate with two layers: a mirror, or a foil that the ray passes"""
    f = F(name, 480, 290, alt)
    x0, x1, layer = 20, 330, 32 if foil else 24
    y = [100, 100 + layer, 100 + 2 * layer, 214 if foil else 250]
    for k, color in enumerate(('a', 'b', 'mut')):
        f.add(f'<rect x="{x0}" y="{y[k]}" width="{x1 - x0}" height="{y[k + 1] - y[k]}" fill="{{{color}}}" opacity="0.22"/>')
    f.line(x0, y[0], x1, y[0])
    f.line(x0, y[1], x1, y[1], 'mut', 1)
    f.line(x0, y[2], x1, y[2], 'mut', 1)

    lx = x1 + 10
    f.text(lx, y[0] - 12, 'vacuum', 'mut', sz=14)
    f.text(lx, y[0] + layer / 2 + 5, 'coating[0]', sz=14)
    f.text(lx, y[1] + layer / 2 + 5, 'coating[1]', sz=14)

    hit, theta = 95 if foil else 110, math.radians(32)
    c, s = math.cos(theta), math.sin(theta)
    f.line(hit - 98 * c, y[0] - 98 * s, hit, y[0], 'a', 2.4, arrow=True)
    f.poly(arc(hit, y[0], 46, 148, 180, 12), 'ink', 1.3)
    f.text(hit - 66, y[0] - 9, 'θ', i=True)
    if foil:
        f.line(x0, y[3], x1, y[3])
        f.text(lx, y[2] + 22, 'substrate, of', sz=14)
        f.text(lx, y[2] + 40, 'substrateThickness', sz=14)
        f.text(lx, y[3] + 22, 'vacuum', 'mut', sz=14)
        f.line(hit, y[0], hit + 268 * c, y[0] + 268 * s, 'a', 2.4, arrow=True)
        f.line(hit, y[0], hit + 110 * c, y[0] - 110 * s, 'mut', 1.6, '5 5')
        f.text(hit + 110 * c + 6, y[0] - 110 * s - 2, 'reflected part: lost', 'mut', sz=13)
        ox, oy = 34, 278
    else:
        f.text(lx, y[2] + 40, 'substrate,', sz=14)
        f.text(lx, y[2] + 58, 'infinitely thick', sz=14)
        f.line(hit, y[0], hit + 130 * c, y[0] - 130 * s, 'a', 2.4, arrow=True)
        # n < 1 for x-rays: in the layers the light runs flatter than outside
        for depth in (layer, 2 * layer):
            dx = depth / math.tan(math.radians(26))
            f.poly([(hit, y[0]), (hit + dx, y[0] + depth), (hit + 2 * dx, y[0])], 'mut', 1.2, '4 4')
        ox, oy = 400, 58
    f.line(ox, oy, ox, oy - 36, 'ink', 1.8, arrow=True)
    f.line(ox, oy, ox + 36, oy, 'ink', 1.8, arrow=True)
    f.text(ox + 8, oy - 28, 'y', b=True)
    f.text(ox + 42, oy + 5, 'z', b=True)
    f.save()
