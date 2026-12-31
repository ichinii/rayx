"""Figures of docs/development/wavefront.md, from traced data, but for the sketch wavefront-queues.

The events come out of a trace in the order in which they lay in the device's buffers. So wavefront.cpp traces ten rays, and the
figures show their buffers. To trace them again and draw the figures:

    python Scripts/figures/all.py wavefront
"""
from csvdata import rows
from figlib import *
from plotlib import Plot

DATA = rows('wavefront.csv')
SOURCE, M1, M2, SLIT, DETECTOR = range(5)
ABSORBED = 4
COLOR = {SOURCE: 'mut', M1: 'a', M2: 'a', SLIT: 'b', DETECTOR: 'c'}  # one color per kernel
KERNEL = (('a', 'mirror'), ('b', 'slit'), ('c', 'detector'))
W, H = 38, 28  # of a slot


def events(mode):
    """the rows of a trace, one after the other: lists of (path_id, object_id, event_type, y, z) in the order of their slots"""
    result, seen = [], {}
    for _, path, obj, kind, y, z in (r for r in DATA if r[0] == mode):
        row = seen[path] = seen.get(path, -1) + 1
        if row == len(result): result.append([])
        result[row].append((int(path), int(obj), int(kind), y, z))
    return result


NONSEQUENTIAL, SEQUENTIAL = events('nonsequential'), events('sequential')


def slot(f, x, y, text, color, w=W):
    box(f, x + 1.5, y, w - 3, H, color, f'{{{color}}}')
    f.text(x + w / 2, y + 19, str(text), 'bg', 'middle', 14, b=True)


def legend(f, x, y, items):
    for color, text in items:
        box(f, x, y - 11, 13, 13, color, f'{{{color}}}')
        f.text(x + 19, y, text, 'mut', sz=13)
        x += 34 + 7 * len(text)


def cross(f, x, y): f.line(x - 4, y - 4, x + 4, y + 4, 'mut', 1.8); f.line(x - 4, y + 4, x + 4, y - 4, 'mut', 1.8)


def rays():
    """the scene and the paths, one of them highlighted"""
    f = F('development/wavefront-rays', 480, 272, 'ten numbered rays from a point source, between two facing mirrors, then a slit and a detector')
    X, Y = lambda z: 106 + z * 2.2, lambda y: 132 - y * 6.2
    paths = {}
    for row in NONSEQUENTIAL:
        for path, obj, kind, y, z in row: paths.setdefault(path, []).append((X(z), Y(y), COLOR[obj]))
    for path in sorted(paths, key=lambda p: p == 2):
        for (x0, y0, _), (x1, y1, _) in zip(paths[path], paths[path][1:]): f.line(x0, y0, x1, y1, *(('ink', 2.6) if path == 2 else ('mut', 1)))
    for y, name, below in ((-10, 'M1', 36), (10, 'M2', -26)):
        f.line(X(0), Y(y), X(100), Y(y), 'a', 4)
        f.text(X(92), Y(y) + below, name, 'a', 'middle', b=True)
    for lo, hi in ((-15, -6), (6, 15)): f.line(X(125), Y(lo), X(125), Y(hi), 'b', 4)
    f.line(X(150), Y(-14), X(150), Y(14), 'c', 4)
    f.text(X(125) + 4, Y(15) - 10, 'slit', 'b', 'end', b=True)
    f.text(X(150) - 24, Y(15) - 10, 'detector', 'c', b=True)
    for points in paths.values():
        for x, y, color in points[1:]: f.dot(x, y, 4, color)
    for path, obj, _, y, z in NONSEQUENTIAL[1]:
        if obj == SLIT: f.text(X(z) - 14, Y(y) - 6, str(path), 'ink', 'middle', 14, b=True)
        else: f.text(X(z), Y(y) + (19 if obj == M1 else -9), str(path), 'ink', 'middle', 14, b=True)
    f.dot(X(-20), Y(0), 6, 'ink')
    f.text(X(-20) - 10, Y(0) + 5, 'source', a='end', b=True)
    f.text(14, 262, 'numbered at their first hit; ray 2 is highlighted', 'mut', sz=13)
    f.save()


def rows_of_slots():
    """each row with its slots, and where the ray of each slot comes from"""
    step, left = 76, 94
    f = F('development/wavefront-rows', 480, 30 + step * len(NONSEQUENTIAL), 'five rows of events. In each, the rays are grouped by the element they hit, and rays that ended have no slot in the next row')
    X, Y = lambda i: left + i * W, lambda k: 14 + k * step
    for k, row in enumerate(NONSEQUENTIAL):
        before = {} if k == 0 else {path: i for i, (path, *_) in enumerate(NONSEQUENTIAL[k - 1])}
        after = {path for path, *_ in NONSEQUENTIAL[k + 1]} if k + 1 < len(NONSEQUENTIAL) else set()
        for i, (path, obj, kind, *_) in enumerate(row):
            if k > 0: f.line(X(before[path]) + W / 2, Y(k - 1) + H, X(i) + W / 2, Y(k), COLOR[obj], 2.6 if path == 2 else 1.3)
            if path not in after:
                f.line(X(i) + W / 2, Y(k) + H, X(i) + W / 2, Y(k) + H + 9, 'mut', 1.3)
                cross(f, X(i) + W / 2, Y(k) + H + 13)
    for k, row in enumerate(NONSEQUENTIAL):
        f.text(14, Y(k) + 13, f'row {k}', b=True)
        f.text(14, Y(k) + 30, f'state {"AB"[k % 2]}', 'mut', sz=13)
        for i, (path, obj, *_) in enumerate(row): slot(f, X(i), Y(k), path, COLOR[obj])
        for i in range(len(row), len(NONSEQUENTIAL[0])): box(f, X(i) + 1.5, Y(k), W - 3, H, 'grid')
        for mirror, name in ((M1, 'M1'), (M2, 'M2')):
            group = [i for i, (_, obj, *_) in enumerate(row) if obj == mirror]
            if not group: continue
            f.line(X(group[0]) + 3, Y(k) - 5, X(group[-1] + 1) - 3, Y(k) - 5, 'a', 1.6)
            middle = X((group[0] + group[-1] + 1) / 2)
            f.add(f'<rect x="{middle - 13:.1f}" y="{Y(k) - 21:.1f}" width="26" height="15" fill="{{bg}}"/>')
            f.text(middle, Y(k) - 9, name, 'a', 'middle', 13, b=True)
    y = f.h - 14
    f.text(14, y, 'shaded by the kernel', 'mut', sz=13)
    legend(f, 146, y, KERNEL)
    cross(f, 388, y - 4)
    f.text(398, y, 'the ray ends', 'mut', sz=13)
    f.save()


def grouping():
    """the counting sort between two rows, as HitGrouper does it, but with blocks of five rays"""
    BLOCK, row, new = 5, NONSEQUENTIAL[1], NONSEQUENTIAL[2]
    target = {path: obj for path, obj, *_ in new}
    hits = [target.get(path) for path, *_ in row]
    groups = [DETECTOR, SLIT, M1, M2]  # in the order of model_core::Behavior: the elements of a behavior lie side by side
    blocks = range(-(-len(hits) // BLOCK))
    counts = [[sum(hit == group for hit in hits[b * BLOCK:(b + 1) * BLOCK]) for b in blocks] for group in groups]
    flat = [n for line in counts for n in line]
    starts = [[sum(flat[:g * len(blocks) + b]) for b in blocks] for g in range(len(groups))]
    source_slots, counters = [None] * sum(flat), [line[:] for line in starts]
    for i, hit in enumerate(hits):
        if hit is None: continue
        g, b = groups.index(hit), i // BLOCK
        source_slots[counters[g][b]] = i
        counters[g][b] += 1
    # the trace is the proof: these are the rays of the next row, in this order
    assert [row[i][0] for i in source_slots] == [path for path, *_ in new]

    names = {DETECTOR: 'detector', SLIT: 'slit', M1: 'M1', M2: 'M2'}
    f = F('development/wavefront-grouping', 480, 392, 'counting the hits per element and block, scanning the counters, and entering each ray at its counter')
    left = 94
    X = lambda i: left + i * W
    f.text(14, 20, 'the hits of row 1', b=True)
    f.text(14, 44, 'slot', 'mut', sz=13)
    f.text(14, 71, 'hits next', 'mut', sz=13)
    for i, hit in enumerate(hits):
        f.text(X(i) + W / 2, 44, str(i), 'mut', 'middle', 13)
        slot(f, X(i), 52, {DETECTOR: 'D', SLIT: 'slit'}.get(hit, names[hit]), COLOR[hit])
    for b in blocks:
        f.line(X(b * BLOCK) + 4, 88, X((b + 1) * BLOCK) - 4, 88, 'ink', 1.6)
        f.text(X((b + 0.5) * BLOCK), 104, f'block {b}', 'ink', 'middle', 13)

    for x0, title, table in ((94, '1  count', counts), (322, '2  scan', starts)):
        f.text(x0, 138, title, b=True)
        for b in blocks: f.text(x0 + b * 48 + 24, 158, f'block {b}', 'mut', 'middle', 13)
        for g, line in enumerate(table):
            for b, value in enumerate(line):
                box(f, x0 + b * 48 + 2, 166 + g * 30, 44, 26, COLOR[groups[g]])
                f.text(x0 + b * 48 + 24, 184 + g * 30, str(value), 'ink', 'middle', 14)
    for g, group in enumerate(groups): f.text(14, 184 + g * 30, names[group], COLOR[group], sz=14, b=True)
    f.line(204, 224, 308, 224, 'ink', 1.8, arrow=True)
    f.text(256, 212, 'sum of all', 'mut', 'middle', 13)
    f.text(256, 244, 'before it', 'mut', 'middle', 13)

    f.text(14, 312, '3  enter', b=True)
    f.text(94, 312, 'each slot of row 2 learns the slot its ray is in', 'mut', sz=13)
    f.text(14, 349, 'sourceSlots', 'mut', sz=13)
    for i, source in enumerate(source_slots): slot(f, X(i), 330, source, COLOR[hits[source]])
    f.text(14, 378, 'groupStarts', 'mut', sz=13)
    for g, start in enumerate([line[0] for line in starts] + [sum(flat)]):
        x = X(start) + (0 if g < len(groups) else -2)
        f.line(x, 326, x, 366, 'ink', 1.4)
        f.text(x, 380, str(start), 'ink', 'middle', 14, b=True)
    f.save()


def sequential():
    """the rows of a sequential trace with their gaps, and what the host keeps of them"""
    step, left, n = 44, 94, len(SEQUENTIAL[0])
    f = F('development/wavefront-sequential', 480, 336, 'five rows of events in which every ray keeps its slot. The host leaves out the empty slots')
    X, Y = lambda i: left + i * W, lambda k: 10 + k * step
    for k, (row, name) in enumerate(zip(SEQUENTIAL, ('source', 'M1', 'M2', 'slit', 'detector'))):
        f.text(14, Y(k) + 19, name, b=True)
        hit = {path: obj for path, obj, *_ in row}
        after = {path for path, *_ in SEQUENTIAL[k + 1]} if k + 1 < len(SEQUENTIAL) else set()
        for i in range(n):
            if i not in hit: box(f, X(i) + 1.5, Y(k), W - 3, H, 'grid')
            else:
                if i in after: f.line(X(i) + W / 2, Y(k) + H, X(i) + W / 2, Y(k + 1), 'mut', 1.3)
                slot(f, X(i), Y(k), i, COLOR[hit[i]])
    f.line(240, 228, 240, 254, 'ink', 1.8, arrow=True)
    f.text(252, 246, 'RowCollector, on the host', sz=14)
    dense = [(path, obj) for row in SEQUENTIAL for path, obj, *_ in row]
    w = 452 / len(dense)
    for i, (path, obj) in enumerate(dense): slot(f, 14 + i * w, 266, path, COLOR[obj], w)
    f.text(14, 316, 'the rows as they arrive in Rays, by path_id', 'mut', sz=13)
    f.save()


def threads():
    """how many threads the shading of each bounce launches, of 10000 rays"""
    counts = {(int(k), int(obj)): int(n) for _, k, obj, n in (r for r in DATA if r[0] == 'threads')}
    total, last = counts[0, SOURCE], max(k for k, _ in counts)
    f = F('development/wavefront-threads', 480, 268, 'the number of rays that hit something falls from bounce to bounce, and with it the number of threads')
    plot = Plot(f, 0.4, last + 0.6, 0, total, left=62)
    plot.frame([(k, str(k)) for k in range(1, last + 1)], [(v, f'{v:,}') for v in range(0, total + 1, 2500)], 'bounce', 'threads')
    for k in range(1, last + 1):
        x0, x1, base = plot.x(k - 0.36), plot.x(k + 0.36), 0
        for objects, color in (((M1, M2), 'a'), ((SLIT,), 'b'), ((DETECTOR,), 'c')):
            n = sum(counts.get((k, obj), 0) for obj in objects)
            if n == 0: continue
            top, bottom = plot.y(base + n), plot.y(base)
            f.add(f'<rect x="{x0:.1f}" y="{top:.1f}" width="{x1 - x0:.1f}" height="{bottom - top:.1f}" fill="{{{color}}}"/>')
            base += n
        if base < total: f.poly([(x0, plot.y(base) - 2), (x0, plot.y(total)), (x1, plot.y(total)), (x1, plot.y(base) - 2)], 'mut', 1.2, '4 4')
    legend(f, 200, 16, KERNEL)
    f.save()


def queues():
    """a sketch, not to scale: what the host, the tracing and the copying do at the same time"""
    f = F('development/wavefront-queues', 480, 448, 'time runs down in three lanes: the host enqueues the next bounce, the trace queue shades and searches hits, the copy queue copies the row before')
    HOST, TRACE, COPY = (14, 126), (206, 124), (384, 82)  # x, width
    for (x, w), title in ((HOST, 'host'), (TRACE, 'trace queue'), (COPY, 'copy queue')): f.text(x + w / 2, 20, title, a='middle', b=True)

    def task(lane, y, h, text, state=None):
        """work of a queue. Filled: on a row, in state A or B"""
        x, w = lane
        color = {None: 'mut', 'A': 'ink', 'B': 'mut'}[state]
        box(f, x, y, w, h - 2, color, f'{{{color}}}' if state else 'none')
        f.text(x + w / 2, y + h / 2 + 4, text, 'bg' if state else 'ink', 'middle', 14, b=bool(state))

    task(TRACE, 32, 30, 'emit row 0', 'A')
    task(TRACE, 62, 44, 'hits of row 0')
    for row in (1, 2, 3):
        y, state = 106 + (row - 1) * 108, 'AB'[row % 2]
        # the sizes of the groups let the host go on
        f.line(TRACE[0], y - 8, HOST[0] + HOST[1] + 2, y - 8, 'a', 1.6, arrow=True)
        f.text((HOST[0] + HOST[1] + TRACE[0]) / 2, y - 14, 'sizes', 'a', 'middle', 13)
        box(f, HOST[0], y - 12, HOST[1], 74, 'mut')
        for i, line in enumerate(('enqueue', f'shade row {row}', f'hits of row {row}', f'copy row {row - 1}')):
            f.text(HOST[0] + 10, y + 5 + i * 17, line, 'mut' if i == 0 else 'ink', sz=13)
        if row < 3: f.line(HOST[0] + HOST[1] / 2, y + 64, HOST[0] + HOST[1] / 2, y + 92, 'mut', 1.4, '3 4')

        start = y + 14
        task(TRACE, start, 34, f'shade row {row}', state)
        task(TRACE, start + 34, 60, f'hits of row {row}')
        task(COPY, start, 72, f'copy row {row - 1}', 'BA'[row % 2])
        if row < 3:  # its buffer is free for the row after the next
            f.line(COPY[0], start + 68, TRACE[0] + TRACE[1] + 2, start + 110, 'b', 1.6, arrow=True)
            f.text(COPY[0] - 6, start + 96, 'copied', 'b', sz=13)
    for x, color, text in ((14, 'ink', 'in state A'), (100, 'mut', 'in state B')):
        box(f, x, 429, 13, 13, color, f'{{{color}}}')
        f.text(x + 19, 440, text, 'mut', sz=13)
    f.save()


rays()
rows_of_slots()
grouping()
sequential()
threads()
queues()
