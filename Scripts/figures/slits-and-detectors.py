"""Draws the figures of docs/elements/slits-and-detectors.md: slits-and-detectors-front (a sketch), -rectangle (traced).

slits-and-detectors.csv holds the traced data. To trace it again, from the root of the repository, with rayx built in Release:

    g++ -std=c++20 -O2 -I Intern/rayx-lib/src -I Extern/glm Scripts/figures/slits-and-detectors.cpp \\
        -L build/lib/release -lrayx -Wl,-rpath,build/lib/release -o /tmp/slits-and-detectors
    /tmp/slits-and-detectors > Scripts/figures/slits-and-detectors.csv
"""
from figlib import *
from csvdata import rows
from plotlib import Plot

def ticks(values): return [(v, f'{v:g}'.replace('-', '−')) for v in values]

DATA = rows('slits-and-detectors.csv')


def front():
    f = F('elements/slits-and-detectors-front', 480, 250, 'front view of a slit: the blade absorbs, the opening lets rays pass, a beamstop in the opening absorbs; rays outside the blade miss the slit')
    cx, cy = 150, 125
    def rect(w, h, fill): f.poly([(cx - w / 2, cy - h / 2), (cx + w / 2, cy - h / 2), (cx + w / 2, cy + h / 2), (cx - w / 2, cy + h / 2)], 'ink', 1.5, close=True, fill=fill)
    rect(220, 190, '{grid}'); rect(130, 100, '{bg}'); f.poly(arc(cx, cy, 17, 0, 360, 60), 'ink', 1.5, close=True, fill='{grid}')
    f.line(cx, cy, cx + 52, cy, 'ink', 1.8, arrow=True); f.text(cx + 44, cy - 8, 'x', b=True)
    f.line(cx, cy, cx, cy - 42, 'ink', 1.8, arrow=True); f.text(cx + 8, cy - 34, 'z', b=True)
    def label(x, y, ytext, title, effect):
        f.line(282, ytext - 5, x, y, 'mut', 1); f.dot(x, y, 3, 'mut'); f.text(288, ytext, title, b=True); f.text(288, ytext + 18, effect, 'mut', sz=14)
    label(235, 40, 45, 'area: the blade', 'absorbs')
    label(203, 95, 100, 'slitArea: the opening', 'lets pass, diffracts')
    label(cx + 9, cy + 7, 155, 'beamstopArea', 'absorbs, optional')
    f.text(288, 210, 'outside the area', b=True); f.text(288, 228, 'the ray misses', 'mut', sz=14)
    f.save()


def rectangle():
    f = F('elements/slits-and-detectors-rectangle', 480, 270, 'angular distribution behind a rectangular opening, traced, follows sinc squared, up to 5 wavelengths over width')
    plot = Plot(f, -5.5, 5.5, 0, 1); X, Y = plot.x, plot.y
    plot.frame(ticks(range(-5, 6)), ticks((0, .5, 1)), 'deflection [λ / width]', 'rays per angle')
    # normalized so that the formula is 1 at 0: rays beyond 5 lambda / width are never drawn, the others are 1 / 0.98 more
    for _, u, share in [r for r in DATA if r[0] == 'rectangle' and r[2] > .004]: f.line(X(u), Y(0), X(u), Y(share * .98), 'a', 1.9)
    sinc2 = lambda u: 1 if u == 0 else (math.sin(math.pi * u) / (math.pi * u)) ** 2
    f.poly([(X(k / 40), Y(sinc2(k / 40))) for k in range(-200, 201)], 'b', 1.8)
    f.line(330, Y(.8), 354, Y(.8), 'a', 8); f.text(362, Y(.8) + 5, 'traced', 'a')
    f.line(330, Y(.65), 354, Y(.65), 'b', 2.2); f.text(362, Y(.65) + 5, 'sinc²', 'b')
    f.save()


front(); rectangle()
