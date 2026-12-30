"""Draws the figures of docs/elements/crystals.md: crystals-geometry (a sketch) and crystals-rocking-curve (traced).

crystals.csv holds the traced data. To trace it again, from the root of the repository, with rayx built in Release:

    g++ -std=c++20 -O2 -I Intern/rayx-lib/src -I Extern/glm Scripts/figures/crystals.cpp \\
        -L build/lib/release -lrayx -Wl,-rpath,build/lib/release -o /tmp/crystals
    /tmp/crystals > Scripts/figures/crystals.csv
"""
from figlib import *
from csvdata import rows
from plotlib import Plot

def ticks(values): return [(v, f'{v:g}'.replace('-', '−')) for v in values]


def geometry():
    f = F('elements/crystals-geometry', 480, 240, 'side view of an asymmetrically cut crystal: the lattice planes rise along the beam by the offset angle, so the beam arrives at a smaller grazing angle to the surface than it leaves at')
    ox, oy, bottom = 240, 120, 205
    slope, theta = math.tan(math.radians(10)), math.radians(18)
    f.poly([(30, oy), (450, oy), (450, bottom), (30, bottom)], 'grid', 0.5, close=True, fill='{grid}'); f.line(30, oy, 450, oy, 'ink', 2)
    for k in range(-3, 9):
        plane = [(x, oy + 20 * k - (x - ox) * slope) for x in range(30, 451, 2)]
        plane = [p for p in plane if oy + 2 <= p[1] <= bottom]
        if len(plane) > 1: f.line(*plane[0], *plane[-1], 'mut', 1.2)
    f.line(ox, oy, ox + 190, oy - 190 * slope, 'mut', 1.2, dash='5 4'); f.text(364, 78, 'lattice planes', 'mut', sz=14)
    f.line(ox, oy, ox - 145, oy + 145 * slope, 'b', 1.4, dash='5 4')
    f.line(ox - 200 * math.cos(theta), oy - 200 * math.sin(theta), ox, oy, 'a', 2.4, arrow=True); f.text(60, 48, 'beam', 'a')
    out = math.radians(18 + 2 * 10)
    f.line(ox, oy, ox + 135 * math.cos(out), oy - 135 * math.sin(out), 'a', 2.4, arrow=True)
    f.poly(arc(ox, oy, 75, 180, 162), 'a', 1.6); f.text(143, 112, 'θ', 'a', b=True)
    f.poly(arc(ox, oy, 110, 0, 10), 'b', 1.6); f.text(356, 114, 'α', 'b', b=True)
    f.poly(arc(ox, oy, 130, 162, 190), 'ink', 1.6)
    f.add('<text x="76" y="110" fill="{ink}" font-size="15" font-weight="600">θ<tspan dy="4" font-size="13">B</tspan></text>')
    f.line(30, 222, 75, 222, 'ink', 1.8, arrow=True); f.text(81, 227, 'z', b=True); f.line(30, 222, 30, 212, 'ink', 1.8)
    f.save()


def rocking_curve():
    f = F('elements/crystals-rocking-curve', 480, 270, 'traced rocking curve of Si(111) at 10 keV: a plateau of 0.95, 29 urad wide, centred 25 urad above the Bragg angle')
    plot = Plot(f, -40, 100, 0, 1); X, Y = plot.x, plot.y
    plot.frame(ticks(range(-40, 101, 20)), ticks((0, .5, 1)), 'grazing angle − Bragg angle [µrad]', 'intensity after the crystal')
    data = rows('crystals.csv')
    f.line(X(0), Y(0), X(0), Y(1), 'mut', 1.4, dash='5 4'); f.text(X(0) - 6, Y(.8), 'Bragg angle', 'mut', 'end', 14)
    for column, c, y, label in ((2, 'b', .65, 'p polarization'), (1, 'a', .8, 's polarization')):
        f.poly([(X(r[0]), Y(r[column])) for r in data], c, 2)
        f.line(300, Y(y), 324, Y(y), c, 2.4); f.text(330, Y(y) + 5, label, c)
    f.save()


geometry(); rocking_curve()
