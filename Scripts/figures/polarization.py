"""Draws guide/polarization-mirror, polarization-shifter, polarization-coherent, polarization-partial and
polarization-pixel.

The data is traced by polarization.cpp. To trace it again and draw the figures:

    python Scripts/figures/all.py polarization
"""
import math

from figlib import F, axes, mul, pr
from plotlib import Plot, read


def mirror():
    """s and p of the arriving and the reflected ray, in the mirror's frame"""
    f = F('guide/polarization-mirror', 480, 310,
          's is along local x for both rays, p lies in the plane of incidence and turns with the ray')
    o, theta = (235, 205), math.radians(32)
    c, s = math.cos(theta), math.sin(theta)
    f.poly([pr(o, v) for v in ((-125, 0, -150), (125, 0, -150), (125, 0, 150), (-125, 0, 150))], 'grid', 1.2, close=True,
           fill='{grid}" fill-opacity="0.45')
    f.poly([pr(o, v) for v in ((0, 0, -150), (0, 105, -150), (0, 105, 150), (0, 0, 150))], 'mut', 1, '3 4', close=True)

    def arrow(at, direction, color, name, dx, dy):
        end = pr(o, tuple(a + 48 * d for a, d in zip(at, direction)))
        f.line(*pr(o, at), *end, color, 2.4, arrow=True)
        f.text(end[0] + dx, end[1] + dy, name, b=True)

    arriving, leaving = (0, 170 * s, -170 * c), (0, 170 * s, 170 * c)
    f.line(*pr(o, arriving), *o, 'a', 2.6, arrow=True)
    f.line(*o, *pr(o, leaving), 'a', 2.6, arrow=True)
    arrow(mul(arriving, .62), (1, 0, 0), 'b', 's', 5, 6)
    arrow(mul(arriving, .62), (0, c, s), 'c', 'p', -15, 0)
    arrow(mul(leaving, .62), (1, 0, 0), 'b', 's', -4, 18)
    arrow(mul(leaving, .62), (0, c, -s), 'c', 'p', 7, 4)
    axes(f, (48, 86), (38, 42, 38))
    f.text(318, 276, 'surface, local xz plane', 'mut', sz=13)
    f.text(330, 60, 'plane of incidence', 'mut', sz=13)
    f.save()


def shifter():
    """the ellipse the field draws in time, at the source and after each of four mirrors"""
    f = F('guide/polarization-shifter', 480, 170, 'the polarization ellipse turns from a line into nearly a circle over four mirrors')
    for i, (re1, im1, re2, im2) in enumerate(read('shifter.txt')):
        e1, e2 = complex(re1, im1), complex(re2, im2)
        intensity = abs(e1)**2 + abs(e2)**2
        x, y, size = 48 + 96 * i, 78, 40 / math.sqrt(intensity)
        f.line(x - 42, y, x + 42, y, 'grid', 1)
        f.line(x, y - 42, x, y + 42, 'grid', 1)
        # the real part of E e^{-i omega t} over one period
        waves = [complex(math.cos(t), -math.sin(t)) for t in (2 * math.pi * k / 96 for k in range(97))]
        points = [(x + size * (e1 * w).real, y - size * (e2 * w).real) for w in waves]
        f.poly(points, 'a', 2.2)
        v = 2 * (e1.conjugate() * e2).imag / intensity
        if abs(v) > .1:  # an arrow head with the sense of rotation, at the largest x
            k = max(range(1, 96), key=lambda j: points[j][0])
            (x1, y1), (x2, y2), (px, py) = points[k - 1], points[k + 1], points[k]
            length = math.hypot(x2 - x1, y2 - y1)
            ux, uy = (x2 - x1) / length, (y2 - y1) / length
            f.poly([(px + 6 * ux, py + 6 * uy), (px - 5 * ux - 5 * uy, py - 5 * uy + 5 * ux), (px - 5 * ux + 5 * uy, py - 5 * uy - 5 * ux)],
                   'a', 0, close=True, fill='{a}')
        f.text(x, y + 62, f'mirror {i}' if i else 'source', a='middle', sz=14)
        f.text(x, y + 82, f'V/I {v:.2f}'.replace('-', '−'), 'mut', a='middle', sz=13)
    f.save()


def coherent():
    """Lloyd's mirror: the fields of the rays added up in each pixel, against their intensities"""
    f = F('guide/polarization-coherent', 480, 270, 'fringes in the squared sum of the fields, none in the sum of the squares')
    rows = read('coherent.txt')  # height, |sum E|^2 / N^2, sum |E|^2
    mean = sum(r[2] for r in rows) / len(rows)
    p = Plot(f, 0, .4, 0, 1.1, left=28)
    p.frame([(k / 10, f'{k / 10:.1f}') for k in range(5)], [(0, '0'), (1, '1')], 'height on the detector [mm]', 'intensity, relative')
    p.curve([(h, s / mean / 2) for h, _, s in rows], 'b')  # half of the fringes' maximum
    p.curve([(h, c) for h, c, _ in rows], 'a')
    for x, color, name in ((275, 'a', '|ΣE|²'), (370, 'b', 'Σ|E|²')):
        f.line(x, 14, x + 22, 14, color, 2.4)
        f.text(x + 27, 19, name, sz=14)
    f.save()


def partial():
    """Lloyd's mirror with a source of 12 waves: one sum per wave, against all of them in one sum"""
    f = F('guide/polarization-partial', 480, 270, 'with one sum per wave the fringes get weaker with the height, with one sum for all waves they stay strong')
    rows = read('partial.txt')  # height, one sum per wave, one sum for all
    p = Plot(f, 0, .4, 0, 1.5, left=34)
    p.frame([(k / 10, f'{k / 10:.1f}') for k in range(5)], [(0, '0'), (.5, '0.5'), (1, '1'), (1.5, '1.5')], 'height on the detector [mm]', 'intensity, relative')
    p.curve([(h, s) for h, _, s in rows], 'b')
    p.curve([(h, s) for h, s, _ in rows], 'a')
    for x, color, name in ((205, 'a', 'one sum per wave'), (355, 'b', 'one for all')):
        f.line(x, 14, x + 22, 14, color, 2.4)
        f.text(x + 27, 19, name, sz=14)
    f.save()


def pixel():
    """side view of a pixel: the way that brings a ray's phase from where it hits to the middle"""
    f = F('guide/polarization-pixel', 480, 230, 'a ray hits a pixel beside its middle; the path along its direction to the wavefront through the middle is added to its phase')
    y, left, right = 165, 70, 410
    middle, hit = (240, y), (345, y)
    angle = math.radians(52)
    d = (math.cos(angle), math.sin(angle))  # of the ray, y points down
    along = (middle[0] - hit[0]) * d[0]  # < 0: back towards the source
    foot = (hit[0] + along * d[0], hit[1] + along * d[1])
    f.line(30, y, 450, y, 'mut', 1.2)
    f.line(left, y, right, y, 'ink', 3)
    for x in (left, right): f.line(x, y - 9, x, y + 9, 'ink', 1.5)
    # the wavefront through the middle, perpendicular to the ray
    n = (d[1], -d[0])
    f.line(middle[0] - 18 * n[0], middle[1] - 18 * n[1], middle[0] + 128 * n[0], middle[1] + 128 * n[1], 'mut', 1.3, dash='4 4')
    f.line(hit[0] - 170 * d[0], hit[1] - 170 * d[1], *foot, 'a', 2.4)
    f.line(*foot, *hit, 'b', 3.4)
    f.dot(*middle, 5, 'ink'); f.dot(*hit, 5, 'a')
    f.text(middle[0], y + 24, 'middle', a='middle'); f.text(hit[0], y + 24, 'hit', 'a', a='middle')
    f.text((foot[0] + hit[0]) / 2 + 12, (foot[1] + hit[1]) / 2 - 2, 'path', 'b', b=True)
    f.text(middle[0] + 128 * n[0] + 6, middle[1] + 128 * n[1] + 4, 'wavefront', 'mut', sz=14)
    f.text((left + right) / 2, 222, 'one pixel, from the side', 'mut', a='middle', sz=14)
    f.save()


mirror()
shifter()
coherent()
partial()
pixel()
