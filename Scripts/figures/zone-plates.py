"""Draws the figures of docs/elements/zone-plates.md: zone-plates-geometry (a sketch, the lines computed) and zone-plates-spots (traced).

zone-plates.csv holds the traced data. To trace it again, from the root of the repository, with rayx built in Release:

    g++ -std=c++20 -O2 -I Intern/rayx-lib/src -I Extern/glm Scripts/figures/zone-plates.cpp \\
        -L build/lib/release -lrayx -Wl,-rpath,build/lib/release -o /tmp/zone-plates
    /tmp/zone-plates > Scripts/figures/zone-plates.csv
"""
from figlib import *
from csvdata import rows


def geometry():
    """The lines of a zone plate are curves of equal path length source - plate - image. Every line drawn stands for many."""
    f = F('elements/zone-plates-geometry', 480, 300, 'a reflection zone plate images a source point onto an image point; its lines are arcs, of varying distance')
    o, w, l = (248, 205), 62, 125  # screen position of the origin, half width and half length of the plate
    at = lambda x, z: pr(o, (x, 0, z))
    alpha, beta, entrance, exit_ = math.radians(42), math.radians(30), 215, 230
    source = (0, entrance * math.sin(alpha), -entrance * math.cos(alpha)); image = (0, exit_ * math.sin(beta), exit_ * math.cos(beta))
    path = lambda x, z: math.dist((x, 0, z), source) + math.dist((x, 0, z), image)

    def half_width(length, z):
        """the x > 0 at which the path has this length, None if there is none on the plate"""
        if path(0, z) >= length or path(w, z) <= length: return None
        lo, hi = 0, w
        for _ in range(40):
            mid = (lo + hi) / 2
            if path(mid, z) < length: lo = mid
            else: hi = mid
        return lo

    f.poly([at(-w, -l), at(w, -l), at(w, l), at(-w, l)], 'ink', 1.5, close=True, fill='{grid}')
    steps = 1500; zs = [-l + 2 * l * i / steps for i in range(steps + 1)]
    shortest = min(path(0, z) for z in zs)
    for n in range(60):
        run = []
        for z in zs + [None]:
            x = half_width(shortest + 2 + 3.6 * n, z) if z is not None else None
            if x is not None: run.append((x, z)); continue
            if len(run) > 6:
                tip0, tip1 = run[0][0] < 8 and run[0][1] > -l, run[-1][0] < 8 and run[-1][1] < l
                run = run[:3] + run[3:-3:12] + run[-3:]
                right, left = [at(x, z) for x, z in run], [at(-x, z) for x, z in run]
                if tip0 and tip1: f.poly(right + left[::-1], 'mut', 1.1, close=True)
                elif tip0: f.poly(left[::-1] + right, 'mut', 1.1)
                elif tip1: f.poly(right + left[::-1], 'mut', 1.1)
                else: f.poly(right, 'mut', 1.1); f.poly(left, 'mut', 1.1)
            run = []

    s, i = pr(o, source), pr(o, image)
    for x, z in ((0, 0), (-38, -55), (38, 70)):
        f.line(*s, *at(x, z), 'a', 1.8); f.line(*at(x, z), *i, 'a', 1.8)
    f.dot(*s, 5, 'b'); f.text(s[0] + 12, s[1] + 2, 'source point')
    f.dot(*i, 5, 'b'); f.text(i[0] - 8, i[1] - 14, 'image point', 'ink', 'middle')
    axes(f, (395, 215), (48, 42, 48))
    f.save()


def spots():
    f = F('elements/zone-plates-spots', 480, 270, 'rays on a detector at the design image distance: 640 eV in one point, 630 and 650 eV in blurred spots above and below')
    x0, x1, y0, y1 = 70, 300, 20, 220
    X = lambda x: (x0 + x1) / 2 + x * (x1 - x0); Y = lambda z: (y0 + y1) / 2 - z * (y1 - y0)  # 1 mm fills the box
    f.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], 'ink', 1.2, close=True)
    for v in (-.4, -.2, 0, .2, .4):
        label = f'{v:g}'.replace('-', '−')
        f.line(x0 - 4, Y(v), x0, Y(v), 'ink', 1.2); f.text(x0 - 8, Y(v) + 5, label, 'ink', 'end', 13)
        f.line(X(v), y1, X(v), y1 + 4, 'ink', 1.2); f.text(X(v), y1 + 18, label, 'ink', 'middle', 13)
    data = rows('zone-plates.csv')
    for energy, c, note in ((630, 'a', ''), (650, 'c', ''), (640, 'b', ', design energy')):
        points = [(x, z) for e, x, z in data if e == energy]
        if energy == 640: f.dot(X(points[0][0]), Y(points[0][1]), 4, c)  # all rays in one point
        else:
            for x, z in points: f.dot(X(x), Y(z), 1.5, c)
        f.text(x1 + 14, Y(sum(z for _, z in points) / len(points)) + 5, f'{energy} eV{note}', c, b=True)
    f.text((x0 + x1) / 2, y1 + 38, 'x [mm]', 'ink', 'middle'); f.text(14, 14, 'z [mm]')
    f.save()


geometry(); spots()
