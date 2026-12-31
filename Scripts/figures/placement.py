"""Draws the figures of docs/guide/placement.md, beam.md and poses.md.

Where the objects are and how the beam runs is computed by placement.cpp, with rayx, and kept in placement.csv. To compute it again and draw
the figures:

    python Scripts/figures/all.py placement
"""
from csvdata import rows
from figlib import *

DATA = rows('placement.csv')
# width and length of what placement.cpp places
MIRROR, DETECTOR, SLIT, OPENING = (50, 110), (70, 70), (80, 60), (36, 10)

add = lambda *v: tuple(map(sum, zip(*v)))
sub = lambda a, b: add(a, mul(b, -1))
dot = lambda a, b: sum(map(lambda p, q: p * q, a, b))
norm = lambda v: mul(v, 1 / math.sqrt(dot(v, v)))


def panel(figure, name):
    """the objects by name, each as (position, x, y, z), the points of the beam, and its direction behind the last one"""
    objects, beam, end = {}, [], None
    for row in DATA:
        if row[:2] != (figure, name): continue
        if row[2] == 'object': objects[row[3]] = tuple(row[k:k + 3] for k in (4, 7, 10, 13))
        if row[2] == 'beam': beam.append(row[3:])
        if row[2] == 'end': end = row[3:]
    return objects, beam, end


class View:
    """draws in three dimensions: the point `center` of the beamline is at `origin` of the figure"""
    def __init__(self, f, origin, center=(0, 0, 100), scale=1.0): self.f, self.o, self.c, self.s = f, origin, center, scale

    def at(self, p): return pr(self.o, sub(p, self.c), self.s)

    def line(self, p, q, *args, **options): self.f.line(*self.at(p), *self.at(q), *args, **options)

    def text(self, p, text, dx, dy, *args, **options):
        x, y = self.at(p)
        self.f.text(x + dx, y + dy, text, *args, **options)

    def rectangle(self, frame, size, c='ink', w=1.8, fill='{grid}" fill-opacity="0.6', dash=None, x0=0, z0=0):
        """in the local xz plane, `size` wide and long, its middle at x0, z0"""
        p, x, _, z = frame
        corner = lambda a, b: self.at(add(p, mul(x, x0 + a * size[0] / 2), mul(z, z0 + b * size[1] / 2)))
        self.f.poly([corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1)], c, w, dash, True, fill)

    def axis(self, frame, name, length, dx, dy, c='ink', w=1.8):
        end = add(frame[0], mul(frame['xyz'.index(name) + 1], length))
        self.line(frame[0], end, c, w, arrow=True)
        self.text(end, name, dx, dy, c, 'middle', b=True)

    def turn(self, center, start, end, radius, c='b'):
        """an arc with an arrow, from the direction `start` to `end`"""
        angle = math.acos(max(-1, min(1, dot(start, end))))
        across = norm(sub(end, mul(start, dot(start, end))))
        at = lambda t: self.at(add(center, mul(start, radius * math.cos(t)), mul(across, radius * math.sin(t))))
        self.f.poly([at(angle * .8 * k / 20) for k in range(21)], c, 2.2)
        self.f.line(*at(angle * .7), *at(angle), c, 2.2, arrow=True)


def start():
    """the frames of a source and an element that are not turned: the same axes, but another meaning"""
    f = F('guide/placement-start', 480, 232, 'left, a source: it emits along its z axis. Right, an element: its surface is its xz plane, its normal is y, so the beam along z runs along the surface')
    for x, title, note in ((120, 'source', 'emits along its z'), (360, 'element', 'its surface is its xz plane')):
        f.text(x, 20, title, a='middle', b=True)
        f.text(x, 222, note, 'mut', 'middle', 14)
    frame = ((0, 0, 100), (1, 0, 0), (0, 1, 0), (0, 0, 1))
    v = View(f, (130, 118))
    v.axis(frame, 'x', 76, 9, 8); v.axis(frame, 'y', 70, 12, 6)
    for a, b in ((-.2, 0), (.2, 0), (0, -.2), (0, .2)): v.line(frame[0], add(frame[0], mul(norm((a, b, 1)), 100)), 'a', 1.6, arrow=True)
    v.line(frame[0], (0, 0, 222), 'a', 2.4, arrow=True)
    v.text((0, 0, 222), 'z', -14, 14, b=True)
    f.dot(*v.at(frame[0]), 6, 'ink')
    v = View(f, (368, 118))
    v.line((0, 0, -10), (0, 0, 40), 'a', 2.4)
    v.rectangle(frame, (76, 120))
    v.line((0, 0, 40), (0, 0, 222), 'a', 2.4, arrow=True)
    v.axis(frame, 'x', 76, 9, 8); v.axis(frame, 'y', 70, 12, 6)
    v.text((0, 0, 222), 'z', -14, 14, b=True)
    v.text((0, 70, 100), 'normal', -10, 8, 'mut', 'end', sz=14)
    v.text((0, 0, -10), 'beam', 0, -8, 'a', 'middle', b=True)
    f.save()


def angles():
    """the three angles one after the other: the axis that is turned about in orange, dashed the element before"""
    f = F('guide/placement-angles', 480, 474, 'an element without angles, then turned about the beam by direction, about its own x axis by grazing, and about its own y axis by spin')
    before = None
    for k, (title, note) in enumerate((('no angles', 'the axes of the beam'), ('1. direction', 'about z, the beam'),
                                       ('2. grazing', 'about its own x'), ('3. spin', 'about its own y, the normal'))):
        frame = panel('angles', k)[0]['object']
        x, y = 120 + 240 * (k % 2), 236 * (k // 2)
        f.text(x, y + 20, title, a='middle', b=True)
        f.text(x, y + 38, note, 'mut', 'middle', 14)
        v = View(f, (x, y + 134))
        v.line((0, 0, -20), (0, 0, 100), 'a', 2.2)
        v.line((0, 0, 100), (0, 0, 212), 'a', 1.6, dash='4 4')
        if before: v.rectangle(before, (56, 80), 'mut', 1.3, 'none', '4 4')
        v.rectangle(frame, (56, 80))
        turned = {1: 'z', 2: 'x', 3: 'y'}.get(k)
        length = dict(x=72, y=66, z=82)
        for name in 'xyz':
            end = View(f, (0, 0), (0, 0, 0)).at(frame['xyz'.index(name) + 1])
            d = math.hypot(*end)
            dx, dy = (-6, -10) if name == 'z' and k < 2 else (12 * end[0] / d, 12 * end[1] / d + 5)  # beside the beam
            v.axis(frame, name, length[name], dx, dy, 'b' if name == turned else 'ink', 2.6 if name == turned else 1.8)
        if k == 1: v.turn(frame[0], before[2], frame[2], 56)
        if k == 2: v.turn(frame[0], before[3], frame[3], 70)
        if k == 3: v.turn(frame[0], before[3], frame[3], 70)
        f.dot(*v.at(frame[0]), 3.5, 'ink')
        before = frame
    f.save()


def directions():
    """the angle `direction`, seen against the beam"""
    f = F('guide/placement-directions', 480, 236, 'seen against the beam, which comes out of the page: up is 0 degrees, left 90, down 180 and right minus 90')
    o, r = (240, 118), 70
    f.poly(arc(*o, r, 0, 360), 'grid', 1.6, close=True)
    for name, value, degrees, dx, dy, anchor in (('Up', '0°', 90, 0, -10, 'middle'), ('Left', '90°', 180, -10, 0, 'end'),
                                                 ('Down', '180°', 270, 0, 20, 'middle'), ('Right', '−90°', 0, 10, 0, 'start')):
        x, y = arc(*o, r, degrees, degrees)[0]
        f.line(*arc(*o, 14, degrees, degrees)[0], x, y, 'ink', 1.8, arrow=True)
        if anchor == 'middle': f.text(x, y + dy, f'{name}, {value}', a='middle', b=True)
        else:
            f.text(x + dx, y - 2, name, a=anchor, b=True)
            f.text(x + dx, y + 16, value, a=anchor, b=True)
    f.text(o[0] + r + 60, o[1] + 7, '+x', 'mut'); f.text(o[0] + 48, o[1] - r - 10, '+y', 'mut')
    f.poly(arc(*o, 46, 96, 168), 'b', 2.4)
    f.line(*arc(*o, 46, 160, 160)[0], *arc(*o, 46, 174, 174)[0], 'b', 2.4, arrow=True)
    f.poly(arc(*o, 8, 0, 360), 'a', 2.2, close=True); f.dot(*o, 3.2, 'a')
    f.text(o[0] + 14, o[1] + 24, 'beam', 'a', b=True)
    f.save()


def pair(name, alt, figure, panels, draw, height=226):
    """two panels beside each other: `panels` are (name in the data, title, note)"""
    f = F(f'guide/placement-{name}', 480, height, alt)
    for k, (key, title, note) in enumerate(panels):
        x = 120 + 240 * k
        f.text(x, 20, title, a='middle', b=True)
        f.text(x, 38, note, 'mut', 'middle', 14)
        objects, beam, end = panel(figure, key)
        draw(View(f, (x + 4, height / 2 + 26)), objects['object'], end, key)
    f.save()


BEFORE, BEHIND, AT = (0, 0, -30), (0, 0, 218), (0, 0, 100)


def mirror(v, frame, end, key):
    normal = frame[2]
    v.line(AT, BEHIND, 'mut', 1.2, dash='4 4')
    v.rectangle(frame, MIRROR)
    v.line(BEFORE, AT, 'a', 2.4)
    v.line(AT, add(AT, mul(end, 118)), 'a', 2.4, arrow=True)
    v.line(AT, add(AT, mul(normal, 62)), 'ink', 1.8, arrow=True)
    v.text(add(AT, mul(normal, 62)), 'y', *((10, 2) if key == 'up' else (12, 6)), b=True)
    # theta between the surface and the beam that goes on straight
    z, forward = frame[3], (0, 0, 1)
    v.f.poly([v.at(add(AT, mul(norm(add(mul(forward, 1 - t / 12), mul(z, t / 12))), 92))) for t in range(13)], 'b', 2)
    v.text(add(AT, mul(norm(add(forward, z)), 104)), 'θ', *((-4, 6) if key == 'up' else (-6, 18)), 'b', 'middle', b=True)
    v.f.dot(*v.at(AT), 3.5, 'ink')


def detector(v, frame, end, key):
    across = key == 'across'
    v.line(BEFORE, AT, 'a', 2.4)
    v.rectangle(frame, DETECTOR)
    if across: v.f.dot(*v.at(AT), 4.5, 'a')
    else: v.line(BEFORE, BEHIND, 'a', 2.4, arrow=True)
    v.axis(frame, 'x', 66, 9, 8)
    v.axis(frame, 'z' if across else 'y', 66, 11, 6)


def slit(v, frame, end, key):
    w, h = OPENING
    v.line(BEFORE, AT, 'a', 2.4)
    (W, H), side, top = SLIT, (SLIT[0] - w) / 2, (SLIT[1] - h) / 2
    p, x, _, z = frame
    outline = [v.at(add(p, mul(x, a * W / 2), mul(z, b * H / 2))) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    hole = [v.at(add(p, mul(x, a * w / 2), mul(z, b * h / 2))) for a, b in ((-1, -1), (-1, 1), (1, 1), (1, -1))]
    path = ''.join('M' + 'L'.join(f'{a:.1f} {b:.1f}' for a, b in points) + 'Z' for points in (outline, hole))
    v.f.add(f'<path d="{path}" fill="{{grid}}" fill-opacity="0.8" stroke="{{ink}}" stroke-width="1.8" stroke-linejoin="round"/>')
    v.line(AT, BEHIND, 'a', 2.4, arrow=True)
    for name, half, dx, dy in (('x', W / 2, 9, 8), ('z', H / 2, 11 if key == 'up' else -2, 6 if key == 'up' else -6)):
        axis = frame['xyz'.index(name) + 1]
        v.line(add(p, mul(axis, half)), add(p, mul(axis, half + 34)), 'ink', 1.8, arrow=True)
        v.text(add(p, mul(axis, half + 34)), name, dx, dy, 'ink', 'middle', b=True)


def source(v, frame, end, key):
    p, x, y, z = frame
    v.line(BEFORE, BEHIND, 'mut', 1.2, dash='4 4')
    v.axis(frame, 'x', 62, 9, 8); v.axis(frame, 'y', 60, 12, 6)
    for a, b in ((-.2, 0), (.2, 0), (0, -.2), (0, .2)): v.line(p, add(p, mul(norm(add(z, mul(x, a), mul(y, b))), 92)), 'a', 1.6, arrow=True)
    v.line(p, add(p, mul(z, 112)), 'a', 2.4, arrow=True)
    v.text(add(p, mul(z, 112)), 'z', -10, 12 if key == 'along' else 2, b=True)
    v.f.dot(*v.at(p), 6, 'ink')


def steps():
    """a beamline that grows, one object after the other, with the beam as traceBeam finds it"""
    f = F('guide/beam-steps', 480, 372, 'four steps: the beam of the source alone, then with a first mirror that deflects it up, a second one that deflects it to the left, and a detector across the beam')
    sizes = dict(m1=MIRROR, m2=MIRROR, detector=DETECTOR)
    for k, (title, note) in enumerate((('1. source', ''), ('2. m1', 'deflects up'), ('3. m2', 'deflects left'), ('4. detector', 'across the beam'))):
        x, y = 240 * (k % 2), 188 * (k // 2)
        f.text(x + 14, y + 20, title, b=True)
        f.text(x + 14, y + 38, note, 'mut', sz=14)
        objects, beam, end = panel('steps', k + 1)
        v = View(f, (x + 224, y + 92), (0, 0, 0), .62)
        for name, frame in objects.items():
            if name in sizes: v.rectangle(frame, sizes[name], w=2.2 if name == list(objects)[-1] else 1.3)
        for a, b in zip(beam, beam[1:]): v.line(a, b, 'a', 2.4)
        if k < 3: v.line(beam[-1], add(beam[-1], mul(end, (300, 170, 130)[k])), 'a', 2, dash='5 4', arrow=True)
        else: f.dot(*v.at(beam[-1]), 4.5, 'a')
        f.dot(*v.at((0, 0, 0)), 5, 'ink')
    f.save()


def pose_angles():
    """roll, pitch and yaw about the fixed axes, each from one axis to another"""
    f = F('guide/poses-angles', 480, 236, 'roll turns x to y, pitch turns z to y and yaw turns z to x')
    o = (232, 128)
    axes(f, o, (150, 104, 190))
    at = lambda a, b, r, t: pr(o, add(mul(a, r * math.cos(t)), mul(b, r * math.sin(t))))
    x, y, z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
    for a, b, r, name, dx, dy, anchor in ((x, y, 84, 'roll', 10, 0, 'start'), (z, y, 84, 'pitch', -10, 0, 'end'), (z, x, 104, 'yaw', 0, 22, 'middle')):
        f.poly([at(a, b, r, math.radians(8 + 66 * k / 20)) for k in range(21)], 'b', 2.4)
        f.line(*at(a, b, r, math.radians(66)), *at(a, b, r, math.radians(82)), 'b', 2.4, arrow=True)
        p = at(a, b, r, math.radians(45))
        f.text(p[0] + dx, p[1] + dy, name, 'b', anchor, b=True)
    f.dot(*o, 4, 'ink')
    f.save()


def columns():
    f = F('guide/poses-columns', 480, 270, 'an element in the global frame: its local x, y, z axes are the first three columns of its transform, its position the fourth')
    G = (352, 86)
    axes(f, G, (92, 66, 60), ('x', 'y', '')); p = pr(G, (0, 0, 60)); f.text(p[0] + 4, p[1] + 18, 'z', b=True)
    f.dot(*G, 4, 'ink'); f.text(G[0] - 12, G[1] - 62, 'global', 'mut', 'end')
    c, s = math.cos(math.radians(7)), math.sin(math.radians(7))
    v = View(f, G, (0, 0, 0))
    frame = ((0, 0, 250), (1, 0, 0), (0, c, -s), (0, s, c))
    o = v.at(frame[0])
    f.line(*G, *o, 'mut', 1.4, dash='5 4')
    v.rectangle(frame, (84, 124), 'mut', 1.2)
    for axis, name, length, dx, dy, anchor in ((1, 'column 0', 92, 8, 6, 'start'), (2, 'column 1', 88, -8, 0, 'end'), (3, 'column 2', 118, -6, 20, 'middle')):
        p = v.at(add(frame[0], mul(frame[axis], length)))
        f.line(*o, *p, 'a', 2.2, arrow=True); f.text(p[0] + dx, p[1] + dy, name, 'a', anchor, 14, b=True)
    f.dot(*o, 4.5, 'b'); f.text(o[0] + 4, o[1] + 62, 'column 3: position', 'b', sz=14, b=True); f.line(o[0] + 22, o[1] + 48, o[0] + 3, o[1] + 8, 'b', 1.2)
    f.save()


start()
angles()
directions()
pair('mirror', 'a mirror that deflects the beam up, and one that deflects it to the right, both at the grazing angle theta', 'mirror',
     (('up', 'after(d, Up, θ)', 'deflects up'), ('right', 'after(d, Right, θ)', 'deflects right')), mirror)
pair('detector', 'without angles a detector lies along the beam, which passes its edge; at 90 degrees it stands across the beam and is hit', 'detector',
     (('without', 'after(d)', 'the beam passes'), ('across', 'after(d, Up, 90°)', 'the beam hits it')), detector)
pair('slit', 'a slit across the beam, and one that is turned about the beam by 30 degrees to the left', 'slit',
     (('up', 'after(d, Up, 90°)', 'z is up'), ('turned', 'after(d, 30°, 90°)', 'turned to the left')), slit)
pair('source', 'a source without angles emits along the beam, one at 30 degrees is tilted up', 'source',
     (('along', 'after(d)', 'emits along the beam'), ('tilted', 'after(d, Up, 30°)', 'tilted up')), source)
steps()
pose_angles()
columns()
