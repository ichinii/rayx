"""Draws the figures of docs/guide/index.md, tracing.md, results.md and recipes.md, from traced data, but for the sketch recipes-losses.

The data is traced by guide.cpp and kept in guide.csv. To trace it again and draw the figures:

    python Scripts/figures/all.py guide
"""
from csvdata import rows
from figlib import *
from plotlib import Plot

DATA = rows('guide.csv')


def paths(figure):
    """the events of each ray in order, as (object_id, (x, y, z), (direction y, direction z)) in global coordinates"""
    result = {}
    for name, path, obj, _, x, y, z, dy, dz in (r for r in DATA if r[0] == figure):
        result.setdefault(int(path), []).append((int(obj), (x, y, z), (dy, dz)))
    return result


def index_events():
    """a small beamline in three dimensions, one ray with its events numbered"""
    f = F('guide/index-events', 480, 262, 'a source, a mirror and a detector; one ray with its events 0 at the source, 1 at the mirror and 2 at the detector')
    grazing, o = math.radians(20), (400, 72)
    at = lambda p: pr(o, p, 1.12)

    def surface(center, along, width, length):
        """outline of an element whose local x is the global one"""
        corners = [(sx * width / 2, *(c + sz * length / 2 * a for c, a in zip(center[1:], along[1:]))) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        f.poly([at(p) for p in corners], 'ink', 1.8, close=True)

    mirror = (0, 0, 200)
    detector = (0, 190 * math.sin(2 * grazing), 200 + 190 * math.cos(2 * grazing))
    surface(mirror, (0, -math.sin(grazing), math.cos(grazing)), 60, 120)
    surface(detector, (0, math.cos(2 * grazing), -math.sin(2 * grazing)), 80, 80)

    events = [at(position) for _, position, _ in paths('index')[0]]
    for a, b in zip(events, events[1:]): f.line(*a, *b, 'a', 2.2)
    for n, (x, y) in enumerate(events):
        f.dot(x, y, 11, 'b')
        f.text(x, y + 5, str(n), 'bg', 'middle', 14, b=True)

    for (x, y), dx, dy, anchor, name, obj in ((o, 0, -40, 'middle', 'source', 0), (at(mirror), 38, 48, 'start', 'mirror', 1),
                                              (at(detector), -20, 82, 'middle', 'detector', 2)):
        f.text(x + dx, y + dy, name, a=anchor, b=True)
        f.text(x + dx, y + dy + 18, f'object {obj}', 'mut', anchor, 14)
    axes(f, (385, 215), (45, 45, 50))
    f.save()


def tracing_modes():
    """the same four rays in both modes, seen from the side"""
    f = F('guide/tracing-modes', 480, 470, 'four rays through two facing mirrors: in sequential mode each ray must hit both mirrors once, in non-sequential mode it bounces as often as the geometry says')
    scale, color = 2.2, ('c', 'c', 'a', 'b')
    x = lambda z: 88 + z * scale
    for figure, title, subtitle, indent, middle in (('sequential', 'Sequential', 'source, M1, M2, detector, in this order', 100, 150),
                                                    ('nonsequential', 'Non-sequential', 'always the nearest element ahead', 136, 372)):
        y = lambda v: middle - v * scale
        f.text(14, middle - 120, title, b=True)
        f.text(14 + indent, middle - 120, subtitle, 'mut', sz=14)
        for mirror in (-10, 10): f.line(x(0), y(mirror), x(100), y(mirror), 'ink', 3)
        f.line(x(150), y(-42), x(150), y(42), 'ink', 3)
        f.text(x(50), y(10) - 9, 'M2', a='middle', b=True)
        f.text(x(24), y(-10) + 20, 'M1', a='middle', b=True)
        f.text(x(150), y(42) - 8, 'detector', a='middle', b=True)
        for ray, events in paths(figure).items():
            points = [(x(p[2]), y(p[1])) for _, p, _ in events]
            for a, b in zip(points, points[1:]): f.line(*a, *b, color[ray], 2)
            for p in points[1:]: f.dot(*p, 3.5, color[ray])
            if figure == 'sequential' and events[-1][0] != 3:  # misses the next element: where it would go on
                dy, dz = events[-1][2]
                ex, ey = points[-1][0] + 28 * dz, points[-1][1] - 28 * dy
                f.line(*points[-1], ex, ey, color[ray], 2, dash='3 4')
                f.line(ex - 5, ey - 5, ex + 5, ey + 5, color[ray], 2.2)
                f.line(ex - 5, ey + 5, ex + 5, ey - 5, color[ray], 2.2)
        f.dot(x(-20), y(0), 5, 'ink')
        f.text(x(-20) - 6, y(0) - 12, 'source', a='middle', b=True)
    f.line(24, 452, 24, 416, 'ink', 1.8, arrow=True); f.text(32, 424, 'y', b=True)
    f.line(24, 452, 60, 452, 'ink', 1.8, arrow=True); f.text(66, 457, 'z', b=True)
    f.save()


def results_detector():
    """the hits of a beam on a detector, with the detector's local axes"""
    f = F('guide/results-detector', 480, 270, 'a detector in three dimensions: its local x and z axes span its surface, y is the normal towards the beam, every hit has y = 0')
    o = (190, 145)
    at = lambda x, y, z: pr(o, (x, z, -y), 70)  # the detector's local y is the global -z, its local z the global y
    f.poly([at(x, 0, z) for x, z in ((-1.5, -1.35), (1.5, -1.35), (1.5, 1.35), (-1.5, 1.35))], 'ink', 1.8, close=True)
    for _, x, z in (r for r in DATA if r[0] == 'detector'):
        if abs(x) < 1.45 and abs(z) < 1.3: f.dot(*at(x, 0, z), 1.7, 'a')
    for end, name, dx, dy in ((at(2, 0, 0), 'x', 9, 8), (at(0, 0, 1.85), 'z', 10, 6)):
        f.line(*o, *end, 'ink', 1.9, arrow=True)
        f.text(end[0] + dx, end[1] + dy, name, b=True)
    start, edge = at(0, 2.7, 0), at(0, 1.92, 0)  # dashed where it is behind the detector
    f.line(*start, *edge, 'b', 2.4)
    f.line(*edge, *at(0, .1, 0), 'b', 2.2, dash='4 4', arrow=True)
    f.text(start[0] - 4, start[1] - 10, 'beam', 'b', 'middle', b=True)
    for y, name, text in ((40, 'x', 'position_x'), (64, 'z', 'position_z'), (88, 'y', 'the normal,'), (106, '', '0 for every hit')):
        f.text(338, y, name, b=True)
        f.text(354, y, text, 'mut', sz=14)
    f.save()


def recipes_monochromator():
    """transmission of the monochromator against the energy, for two widths of the exit slit"""
    f = F('guide/recipes-monochromator', 480, 290, 'transmission of a monochromator against the photon energy, for exit slits of 20 and 100 micrometres')
    p = Plot(f, 399.7, 400.3, 0, .5)
    p.frame([(v, f'{v:g}') for v in (399.7, 399.85, 400, 400.15, 400.3)], [(k / 10, f'{10 * k} %') for k in range(6)], 'photon energy [eV]', 'transmission')
    for slit, color in ((.1, 'a'), (.02, 'b')):
        p.curve([(energy, t) for name, s, energy, t in (r for r in DATA if r[0] == 'monochromator') if s == slit], color)
    p.label(400.145, .3, '100 µm slit', c='a', b=True)
    p.label(400.0, .42, '20 µm slit', c='b', a='middle', b=True)
    f.save()


def recipes_focus():
    """spot size against the distance behind the toroid, at its design angle and turned by 0.1 degrees"""
    f = F('guide/recipes-focus', 480, 300, 'rms spot size in x and z against the distance behind the mirror, at the design angle of 2 degrees and at 2.1 degrees')
    p = Plot(f, 700, 1300, 0, .25)
    p.frame([(v, str(v)) for v in (700, 850, 1000, 1150, 1300)], [(k / 20, f'{k / 20:g}') for k in range(6)], 'distance behind the mirror [mm]', 'rms spot size [mm]')
    data = {angle: [r[2:] for r in DATA if r[0] == 'focus' and r[1] == angle] for angle in (2.0, 2.1)}
    f.poly([(p.x(d), p.y((x + z) / 2)) for d, x, z in data[2.0]], 'mut', 1.6, dash='4 4')
    for k, color in ((1, 'a'), (2, 'b')):
        p.curve([(r[0], r[k]) for r in data[2.1]], color)
        smallest = min(data[2.1], key=lambda r: r[k])
        f.dot(p.x(smallest[0]), p.y(smallest[k]), 4.5, color)
    p.label(1165, .205, 'x, at 2.1°', c='a', a='end', b=True)
    p.label(835, .205, 'z, at 2.1°', c='b', b=True)
    p.label(1000, .115, 'dashed: both', c='mut', a='middle', sz=14)
    p.label(1000, .095, 'at 2.0°', c='mut', a='middle', sz=14)
    f.save()


def recipes_kb():
    """a traced cone of rays, focused upwards and sideways by two elliptic cylinders"""
    f = F('guide/recipes-kb', 480, 226, 'a cone of rays hits a mirror that is bent along the beam and deflects it upwards, then a second one that deflects it sideways, and meets in one point')
    o, grazing = (440, 92), math.radians(15)
    p1, gap, q2 = 170, 210, 170  # as in guide.cpp
    at = lambda p: pr(o, p, 1.06)
    add = lambda *v: tuple(map(sum, zip(*v)))
    cross = lambda a, b: (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    c, s = math.cos(grazing), math.sin(grazing)

    def height(z, p, q):
        """y of the ellipse with the arms p and q, by bisection"""
        low, high = -1.0, 60.0
        for _ in range(50):
            y = (low + high) / 2
            inside = math.hypot(z + p * c, y - p * s) + math.hypot(z - q * c, y - q * s) < p + q
            low, high = (low, y) if inside else (y, high)
        return low

    def mirror(position, beam, toward, p, q, z0, z1, width):
        y = add(mul(toward, c), mul(beam, -s))
        z = add(mul(beam, c), mul(toward, s))
        x = cross(y, z)
        point = lambda side, t: at(add(position, mul(x, side * width / 2), mul(y, height(t, p, q)), mul(z, t)))
        steps = [z0 + (z1 - z0) * k / 20 for k in range(21)]
        f.poly([point(-1, t) for t in steps] + [point(1, t) for t in reversed(steps)], 'ink', 1.8, close=True, fill='{grid}" fill-opacity="0.55')

    first, forward = (0, 0, p1), (0, 0, 1)
    up = (0, math.sin(2 * grazing), math.cos(2 * grazing))
    second = add(first, mul(up, gap))
    left = (-math.sin(2 * grazing), *mul(up[1:], math.cos(2 * grazing)))
    focus = add(second, mul(left, q2))

    mirror(first, forward, (0, 1, 0), p1, gap + q2, -44, 62, 46)
    # the second mirror faces away from the viewer: it covers the rays, which show through
    for events in paths('kb').values():
        points = [at(position) for _, position, _ in events]
        for a, b in zip(points, points[1:]): f.line(*a, *b, 'a', 1.3)
    mirror(second, up, (-1, 0, 0), p1 + gap, q2, -56, 62, 56)

    for p in (o, at(focus)): f.dot(*p, 4.5, 'b')
    (x1, y1), (x2, y2), (x3, y3) = at(first), at(second), at(focus)
    f.text(o[0], o[1] - 14, 'source', 'b', 'middle', b=True)
    f.text(x3 + 4, y3 - 14, 'focus', 'b', 'middle', b=True)
    f.text(x1, y1 + 44, 'first mirror', a='middle', b=True)
    f.text(x1, y1 + 62, 'focuses along y', 'mut', 'middle', 14)
    f.text(x2, y2 - 72, 'second mirror', a='middle', b=True)
    f.text(x2, y2 - 54, 'focuses along x', 'mut', 'middle', 14)
    axes(f, (62, 188), (36, 36, 40))
    f.save()


def recipes_losses():
    """side view: the outer rays of a beam miss the mirror and are lost, the others go on with a lower intensity"""
    f = F('guide/recipes-losses', 480, 190, 'a beam that is longer than the mirror: the outer rays miss it and are lost, the others are reflected and go on with a lower intensity')
    grazing, center, half = math.radians(17), (236, 108), 74
    c, s = math.cos(grazing), math.sin(grazing)
    for k in range(-3, 4):
        x = center[0] + 36 * k
        start = (x - 125 * c, center[1] - 125 * s)
        if abs(x - center[0]) <= half:
            f.line(*start, x, center[1], 'a', 3)
            f.line(x, center[1], x + 140 * c, center[1] - 140 * s, 'a', 1.3, arrow=True)
        else:
            f.line(*start, x, center[1], 'b', 3)
            f.line(x, center[1], x + 40 * c, center[1] + 40 * s, 'b', 1.6, '4 4')
    f.line(center[0] - half, center[1] + 2, center[0] + half, center[1] + 2, 'ink', 5)
    f.text(center[0], center[1] + 25, 'mirror', a='middle', b=True)
    f.text(center[0], 166, 'misses the mirror: the ray is lost', 'b', 'middle', 14, b=True)
    f.text(464, 28, 'reflected: the ray goes on,', 'a', 'end', 14, b=True)
    f.text(464, 46, 'its |E|² is lower', 'a', 'end', 14, b=True)
    f.line(24, 176, 24, 142, 'ink', 1.8, arrow=True)
    f.line(24, 176, 58, 176, 'ink', 1.8, arrow=True)
    f.text(32, 150, 'y', b=True)
    f.text(64, 181, 'z', b=True)
    f.save()


index_events()
tracing_modes()
results_detector()
recipes_monochromator()
recipes_focus()
recipes_kb()
recipes_losses()
