"""Draws the figures of docs/elements/gratings.md: gratings-geometry (a sketch), gratings-orders and gratings-focus (traced).

gratings.csv holds the traced data. To trace it again, from the root of the repository, with rayx built in Release:

    g++ -std=c++20 -O2 -I Intern/rayx-lib/src -I Extern/glm Scripts/figures/gratings.cpp \\
        -L build/lib/release -lrayx -Wl,-rpath,build/lib/release -o /tmp/gratings
    /tmp/gratings > Scripts/figures/gratings.csv
"""
from figlib import *
from csvdata import rows
from plotlib import Plot

def ticks(values): return [(v, f'{v:g}'.replace('-', '−')) for v in values]

DATA = rows('gratings.csv')


def geometry():
    f = F('elements/gratings-geometry', 480, 280, 'a grating in its local frame: the lines run along x, their density varies along z, the beam arrives from -z')
    o, w, l = (262, 165), 95, 165  # screen position of the origin, half width and half length of the plate
    at = lambda x, z: pr(o, (x, 0, z))
    f.poly([at(-w, -l), at(w, -l), at(w, l), at(-w, l)], 'ink', 1.5, close=True, fill='{grid}')
    z = -l + 18
    while z < l - 3:
        f.line(*at(-w, z), *at(w, z), 'mut', 1.2)
        z += 24 / (1 + 0.0085 * (z + l))
    alpha, beta = .55, .95
    start = pr(o, mul((0, math.sin(alpha), -math.cos(alpha)), 185))
    end = pr(o, mul((0, math.sin(beta), math.cos(beta)), 165))
    f.line(*start, *o, 'a', 2.4, arrow=True); f.line(*o, *end, 'a', 2.4, arrow=True)
    axes(f, o, (150, 85, 215))
    f.text(start[0] + 8, start[1] - 4, 'beam', 'a'); f.text(end[0] - 4, end[1] - 9, 'diffracted', 'a', 'middle')
    x, y = at(w, l)
    f.text(x + 24, y + 6, 'lines along x,'); f.text(x + 24, y + 24, 'density varies along z')
    f.save()


def orders():
    f = F('elements/gratings-orders', 480, 230, 'side view: a beam at grazing angle 0.1 rad is diffracted into orders -1, 0, 1 and 2; positive orders leave the surface more steeply')
    o, stretch = (170, 185), 5
    f.line(20, 185, 460, 185, 'ink', 2); f.poly([(20, 186), (460, 186), (460, 196), (20, 196)], 'grid', 0.5, close=True, fill='{grid}')
    def at(angle, r, side=1):
        a = math.atan(stretch * math.tan(angle)); return o[0] + side * r * math.cos(a), o[1] - r * math.sin(a)
    x, y = at(.1, 165, -1)
    f.line(x, y, *o, 'ink', 2.4, arrow=True); f.text(x - 2, y - 10, 'beam, α = 0.1 rad')
    label = {-1: '−1', 0: '0, specular', 1: '+1', 2: '+2'}
    for name, order, angle, *_ in DATA:
        if name != 'orders': continue
        x, y = at(angle, 245); c = 'a' if order else 'mut'
        f.line(*o, x, y, c, 2.4, arrow=True); f.text(x + 8, y + 5, label[order], c, b=True)
    f.line(30, 215, 75, 215, 'ink', 1.8, arrow=True); f.text(81, 220, 'z', b=True)
    f.text(100, 220, f'heights stretched {stretch} times', 'mut', sz=13)
    f.save()


def focus():
    f = F('elements/gratings-focus', 480, 270, 'beam size behind a grating: along x the focus stays at 2 m, along z it moves to 8.2 m')
    plot = Plot(f, 0, 10, 0, 400); X, Y = plot.x, plot.y
    plot.frame(ticks(range(0, 11, 2)), ticks((0, 200, 400)), 'distance behind the grating [m]', 'beam size, rms [µm]')
    data = [r[1:] for r in DATA if r[0] == 'focus']
    f.poly([(X(d), Y(x)) for d, x, z in data if x <= 400], 'a', 2.4)
    f.poly([(X(d), Y(z)) for d, x, z in data], 'b', 2.4)
    f.text(X(5.2), Y(330), 'along x', 'a', 'end', b=True); f.text(X(7.1), Y(75), 'along z', 'b', b=True)
    f.save()


geometry(); orders(); focus()
